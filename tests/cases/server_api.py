#!/usr/bin/env python3
"""std.server facade conformance across fiber / threads / processes models."""

import json
import os
import socket
import subprocess
import sys
import tempfile

from harness import *  # noqa: F401,F403

from .http_api import request, start_server, start_server_file, stop_server


REUSE_PLATFORMS = (
    "linux",
    "freebsd",
    "dragonfly",
    "sunos",
    "aix",
)

EXAMPLES_SERVER_DIR = os.path.abspath(os.path.join(
    os.path.dirname(__file__), "..", "..", "examples", "server"))


def reuse_supported():
    return sys.platform.startswith(REUSE_PLATFORMS) or sys.platform == "sunos"


def finish_server(proc, label):
    try:
        out, err = proc.communicate(timeout=20)
    except subprocess.TimeoutExpired:
        proc.kill()
        out, err = proc.communicate()
        raise AssertionError(f"{label} did not exit\nstdout:\n{out}\nstderr:\n{err}")
    assert proc.returncode == 0, (label, out, err)
    return out, err


def serve_source(model, strategy, worker_literal):
    entry = (
        '"entry": {"script": ' + worker_literal + ', "func": "handle"},\n'
    )
    handler = (
        '"handler": func(req) { return std.http.json_response(200, {"path": req["path"]}); },\n'
    )
    return (
        "import std;\n"
        "import std.server;\n"
        "let srv = std.server.new({\n"
        f'  "model": "{model}",\n'
        f'  "strategy": "{strategy}",\n'
        '  "protocol": "http1",\n'
        '  "listen": {"host": "127.0.0.1", "port": 0},\n'
        + (handler if model == "fiber" else entry)
        + ('  "workers": 2,\n' if model != "fiber" else "")
        + '  "limits": {"max_requests": 1}\n'
        "});\n"
        'std.console.write_line(str(srv.listener["port"]));\n'
        "std.io.flush(std.io.stdout);\n"
        + ("let served = srv.serve();\n" if model == "fiber"
           else "srv.start();\nlet served = srv.join(20000);\n")
        + "let stopped = srv.shutdown(1000);\n"
        + "let stats = srv.stats();\n"
        'std.console.write_line("served=" + str(served));\n'
        'std.console.write_line("shutdown=" + str(stopped));\n'
        'std.console.write_line("stats=" + stats["model"] + ","'
        ' + stats["strategy"] + "," + stats["protocol"]);\n'
    )


def run_cases():
    has_reuse = reuse_supported()
    strategies = "dispatch,reuse_port" if has_reuse else "dispatch"

    with tempfile.TemporaryDirectory(prefix="skein-server-api-") as tmp:
        worker = os.path.join(tmp, "worker.skein")
        with open(worker, "w", encoding="utf-8") as handle:
            handle.write(
                "import std;\n"
                "func handle(req) {\n"
                '  return std.http.json_response(200, {"path": req["path"]});\n'
                "}\n"
            )
        worker_literal = json.dumps(worker)

        source = (
            "import std;\n"
            "import std.server;\n"
            "func caps(srv) {\n"
            '  let c = srv.capabilities();\n'
            '  return srv.model + "|" + c["strategy"] + "|"\n'
            '    + std.string.join(c["strategies"], ",") + "|"\n'
            '    + str(c["http1"]) + "|" + str(c["http2"]) + "|"\n'
            '    + str(c["dispatch"]) + "|" + str(c["reuse_port"]) + "|"\n'
            '    + str(c["stream_response"]) + "|" + str(c["websocket"]) + "|"\n'
            '    + str(c["sse"]);\n'
            "}\n"
            "let fiber = std.server.new({\n"
            '  "model": "fiber",\n'
            '  "strategy": "dispatch",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n"
            "let threads = std.server.new({\n"
            '  "model": "threads",\n'
            '  "strategy": "dispatch",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            f'  "entry": {{"script": {worker_literal}, "func": "handle"}},\n'
            '  "workers": 1\n'
            "});\n"
            "let processes = std.server.new({\n"
            '  "model": "processes",\n'
            '  "strategy": "dispatch",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            f'  "entry": {{"script": {worker_literal}, "func": "handle"}},\n'
            '  "workers": 1\n'
            "});\n"
            "std.console.write_line(caps(fiber));\n"
            "std.console.write_line(caps(threads));\n"
            "std.console.write_line(caps(processes));\n"
        )
        proc = run(source, timeout=20)
        assert proc.returncode == 0, (proc.stdout, proc.stderr)
        lines = proc.stdout.splitlines()
        common = f"dispatch|{strategies}|true|false|true|false"
        expected = [
            f"fiber|dispatch|{strategies}|true|false|true|false|true|true|true",
            f"threads|{common}|false|false|false",
            f"processes|{common}|false|false|false",
        ]
        assert lines == expected, (lines, expected)

        check(
            "std.server fiber strategy stays dispatch",
            "import std;\n"
            "import std.server;\n"
            "let srv = std.server.new({\n"
            '  "model": "fiber",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n"
            'std.console.write_line(srv.model + " " + srv.strategy + " "'
            ' + srv.protocol);\n',
            stdout="fiber dispatch http1",
        )

        check(
            "std.server fiber rejects reuse_port",
            "import std;\n"
            "import std.server;\n"
            "let srv = std.server.new({\n"
            '  "model": "fiber",\n'
            '  "strategy": "reuse_port",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n",
            stderr="model fiber uses strategy dispatch",
        )

        check(
            "std.server fiber join honors timeout",
            "import std;\n"
            "import std.server;\n"
            "let srv = std.server.new({\n"
            '  "model": "fiber",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n"
            "srv.start();\n"
            "srv.join(50);\n",
            stderr="HttpServer.join timed out",
        )

        cases = [
            ("fiber", "dispatch", "/fiber"),
            ("threads", "dispatch", "/threads-dispatch"),
            ("processes", "dispatch", "/processes-dispatch"),
        ]
        if has_reuse:
            cases.extend([
                ("threads", "reuse_port", "/threads-reuse"),
                ("processes", "reuse_port", "/processes-reuse"),
            ])

        for model, strategy, path in cases:
            label = f"std.server {model} {strategy}"
            source = serve_source(model, strategy, worker_literal)
            proc, port = start_server(source, label)
            try:
                status, headers, body = request(port, path)
                assert status == 200, (label, status)
                assert json.loads(body)["path"] == path, (label, body)
                out, err = finish_server(proc, label)
                assert "served=1" in out, (label, out, err)
                assert "shutdown=1" in out, (label, out, err)
                assert f"stats={model},{strategy},http1" in out, (label, out, err)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait(timeout=5)

    proc, port = start_server_file(
        os.path.join(EXAMPLES_SERVER_DIR, "custom_http1.skein"),
        "custom http1 example")
    try:
        status, headers, body = request(port, "/example")
        assert status == 200, status
        assert body == "hello /example", body
    finally:
        stop_server(proc)

    proc, port = start_server_file(
        os.path.join(EXAMPLES_SERVER_DIR, "custom_tcp_echo.skein"),
        "custom tcp echo example")
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=5) as client:
            client.sendall(b"ping")
            echo = client.recv(8)
        assert echo == b"ping", echo
    finally:
        stop_server(proc)

    proc, port = start_server_file(
        os.path.join(EXAMPLES_SERVER_DIR, "custom_line_protocol.skein"),
        "custom line protocol example")
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=5) as client:
            client.sendall(b"hello\n")
            reply = b""
            while not reply.endswith(b"\n"):
                chunk = client.recv(64)
                if not chunk:
                    break
                reply += chunk
        assert reply == b"reply:hello\n", reply
    finally:
        stop_server(proc)

    if has_reuse:
        probe = socket.socket()
        probe.bind(("127.0.0.1", 0))
        thread_port = probe.getsockname()[1]
        probe.close()
        env = dict(os.environ, SKEIN_SERVER_PORT=str(thread_port))
        proc, port = start_server_file(
            os.path.join(EXAMPLES_SERVER_DIR,
                         "custom_line_protocol_threads.skein"),
            "custom line protocol threads example", env=env)
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=5) as client:
                client.sendall(b"thread\n")
                reply = b""
                while not reply.endswith(b"\n"):
                    chunk = client.recv(64)
                    if not chunk:
                        break
                    reply += chunk
            assert reply == b"reply:thread\n", reply
        finally:
            stop_server(proc)

        probe = socket.socket()
        probe.bind(("127.0.0.1", 0))
        process_port = probe.getsockname()[1]
        probe.close()
        env = dict(os.environ, SKEIN_SERVER_PORT=str(process_port))
        proc, port = start_server_file(
            os.path.join(EXAMPLES_SERVER_DIR,
                         "custom_line_protocol_processes.skein"),
            "custom line protocol processes example", env=env)
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=10) as client:
                client.sendall(b"process\n")
                reply = b""
                while not reply.endswith(b"\n"):
                    chunk = client.recv(64)
                    if not chunk:
                        break
                    reply += chunk
            assert reply == b"reply:process\n", reply
        finally:
            stop_server(proc)

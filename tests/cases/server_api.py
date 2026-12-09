#!/usr/bin/env python3
"""std.server facade conformance across fiber / threads / processes models."""

import json
import os
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import time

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


def connect_with_retry(port, timeout=10.0):
    deadline = time.monotonic() + timeout
    delay = 0.02
    while True:
        try:
            return socket.create_connection(
                ("127.0.0.1", port), timeout=timeout)
        except ConnectionRefusedError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(delay)
            delay = min(delay * 2, 0.2)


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
    model_literal = {
        "fiber": "std.server.Model.Fiber",
        "threads": "std.server.Model.Threads",
        "processes": "std.server.Model.Processes",
    }[model]
    strategy_literal = {
        "auto": "std.server.Strategy.Auto",
        "dispatch": "std.server.Strategy.Dispatch",
        "reuse_port": "std.server.Strategy.ReusePort",
    }[strategy]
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
        f'  "model": {model_literal},\n'
        f'  "strategy": {strategy_literal},\n'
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
        'std.console.write_line("stats=" + std.server.model_name(stats["model"]) + ","'
        ' + std.server.strategy_name(stats["strategy"]) + "," + stats["protocol"]);\n'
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

        check(
            "std.server enum parsers",
            "import std;\n"
            "import std.server;\n"
            'std.console.write_line(std.enum.tag(server.model("threads")));\n'
            'std.console.write_line(std.enum.tag(server.strategy("reuse_port")));\n'
            'std.console.write_line(std.enum.tag(server.unsupported_policy("501")));\n'
            'std.console.write_line(server.model_name(std.server.Model.Processes));\n'
            'std.console.write_line(server.strategy_name(std.server.Strategy.Dispatch));\n'
            'std.console.write_line(server.unsupported_policy_name(\n'
            '  std.server.UnsupportedPolicy.Warn));\n',
            stdout_all=[
                "std.server.Model.Threads",
                "std.server.Strategy.ReusePort",
                "std.server.UnsupportedPolicy.Status501",
                "processes",
                "dispatch",
                "warn",
            ],
        )
        check(
            "std.server rejects string model",
            "import std;\n"
            "import std.server;\n"
            "server.new({\n"
            '  "model": "threads",\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200}; }\n'
            "});\n",
            stderr="std.server model must be std.server.Model",
        )

        source = (
            "import std;\n"
            "import std.server;\n"
            "func caps(srv) {\n"
            '  let c = srv.capabilities();\n'
            '  let names = [];\n'
            '  for s in c["strategies"] {\n'
            '    names = std.list.append(names, std.server.strategy_name(s));\n'
            '  }\n'
            '  return std.server.model_name(srv.model) + "|"'
            ' + std.server.strategy_name(c["strategy"]) + "|"\n'
            '    + std.string.join(names, ",") + "|"\n'
            '    + str(c["http1"]) + "|" + str(c["http2"]) + "|"\n'
            '    + str(c["dispatch"]) + "|" + str(c["reuse_port"]) + "|"\n'
            '    + str(c["stream_response"]) + "|" + str(c["websocket"]) + "|"\n'
            '    + str(c["sse"]);\n'
            "}\n"
            "let fiber = std.server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "strategy": std.server.Strategy.Dispatch,\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n"
            "let threads = std.server.new({\n"
            '  "model": std.server.Model.Threads,\n'
            '  "strategy": std.server.Strategy.Dispatch,\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            f'  "entry": {{"script": {worker_literal}, "func": "handle"}},\n'
            '  "workers": 1\n'
            "});\n"
            "let processes = std.server.new({\n"
            '  "model": std.server.Model.Processes,\n'
            '  "strategy": std.server.Strategy.Dispatch,\n'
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
            '  "model": std.server.Model.Fiber,\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n"
            'std.console.write_line(std.server.model_name(srv.model) + " "'
            ' + std.server.strategy_name(srv.strategy) + " "'
            ' + srv.protocol);\n',
            stdout="fiber dispatch http1",
        )

        check(
            "std.server fiber rejects reuse_port",
            "import std;\n"
            "import std.server;\n"
            "let srv = std.server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "strategy": std.server.Strategy.ReusePort,\n'
            '  "protocol": "http1",\n'
            '  "listen": {"host": "127.0.0.1", "port": 0},\n'
            '  "handler": func(req) { return {"status": 200, "body": "ok"}; }\n'
            "});\n",
            stderr="model fiber uses strategy dispatch",
        )

        check(
            "std.server custom require rejects missing capability",
            "import std;\n"
            "import std.server;\n"
            "let adapter = {\n"
            '  "name": func() { return "line"; },\n'
            '  "capabilities": func() { return {"line": true}; },\n'
            '  "open": func(connection) { return {\n'
            '    "next": func() { return null; },\n'
            '    "respond": func(response) {},\n'
            '    "close": func() {}\n'
            "  }; }\n"
            "};\n"
            "server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "protocol": "line",\n'
            '  "protocol_factory": func(config) { return adapter; },\n'
            '  "handler": func(req) { return req; },\n'
            '  "require": ["tls"],\n'
            '  "listen": {"host": "127.0.0.1", "port": 0}\n'
            "});\n",
            stderr="server does not support required capability: tls",
        )

        check(
            "std.server custom protocol unknown",
            "import std;\n"
            "import std.server;\n"
            "server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "protocol": "missing",\n'
            '  "handler": func(req) { return req; },\n'
            '  "listen": {"host": "127.0.0.1", "port": 0}\n'
            "});\n",
            stderr="unknown server protocol missing",
        )

        check(
            "std.server custom protocol requires handler",
            "import std;\n"
            "import std.server;\n"
            "let adapter = {\n"
            '  "name": func() { return "line"; },\n'
            '  "capabilities": func() { return {}; },\n'
            '  "open": func(connection) { return {}; }\n'
            "};\n"
            "server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "protocol": "line",\n'
            '  "protocol_factory": func(config) { return adapter; },\n'
            '  "listen": {"host": "127.0.0.1", "port": 0}\n'
            "});\n",
            stderr="custom protocol requires a handler",
        )

        check(
            "std.server custom protocol validates adapter",
            "import std;\n"
            "import std.server;\n"
            "server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
            '  "protocol": "line",\n'
            '  "protocol_factory": func(config) { return {}; },\n'
            '  "handler": func(req) { return req; },\n'
            '  "listen": {"host": "127.0.0.1", "port": 0}\n'
            "});\n",
            stderr="ServerProtocol.name must be callable",
        )

        check(
            "std.thread.spawn_function transfers default parameters",
            "import std;\n"
            "let make = func() {\n"
            "  let add = func(x: int, y: int = 5) { return x + y; };\n"
            "  let worker = func(ctx) { return add(1); };\n"
            "  let t = std.thread.spawn_function(\n"
            "    worker, std.thread.Message.from({}));\n"
            "  let joined = t.join();\n"
            "  return joined[\"value\"];\n"
            "};\n"
            "std.console.write_line(str(make()));\n",
            stdout="6",
        )

        check(
            "std.thread transfers std container adapters",
            "import std;\n"
            "let make = func() {\n"
            "  let worker = func(ctx) {\n"
            "    let values = [1, 2, 3, 4];\n"
            "    return values.slice(1, 3).length();\n"
            "  };\n"
            "  let t = std.thread.spawn_function(\n"
            "    worker, std.thread.Message.from({}));\n"
            "  return t.join()[\"value\"];\n"
            "};\n"
            "std.console.write_line(str(make()));\n",
            stdout="3",
        )

        if has_reuse:
            check(
                "std.server threads custom protocol requires port",
                "import std;\n"
                "import std.server;\n"
                "let adapter = {\n"
                '  "name": func() { return "line"; },\n'
                '  "capabilities": func() { return {}; },\n'
                '  "open": func(connection) { return {}; }\n'
                "};\n"
                "server.new({\n"
                '  "model": std.server.Model.Threads,\n'
                '  "protocol": "line",\n'
                '  "protocol_factory": func(config) { return adapter; },\n'
                '  "handler": func(req) { return req; },\n'
                '  "listen": {"host": "127.0.0.1", "port": 0}\n'
                "});\n",
                stderr="threads custom protocols require an explicit listen port",
            )

            check(
                "std.server processes custom protocol requires entry.script",
                "import std;\n"
                "import std.server;\n"
                "server.new({\n"
                '  "model": std.server.Model.Processes,\n'
                '  "protocol": "line",\n'
                '  "listen": {"host": "127.0.0.1", "port": 8080}\n'
                "});\n",
                stderr="processes custom protocols require entry.script",
            )

        check(
            "std.server fiber join honors timeout",
            "import std;\n"
            "import std.server;\n"
            "let srv = std.server.new({\n"
            '  "model": std.server.Model.Fiber,\n'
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
        with connect_with_retry(port) as client:
            client.sendall(b"ping")
            echo = client.recv(8)
        assert echo == b"ping", echo
    finally:
        stop_server(proc)

    proc, port = start_server_file(
        os.path.join(EXAMPLES_SERVER_DIR, "custom_line_protocol.skein"),
        "custom line protocol example")
    try:
        with connect_with_retry(port) as client:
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

    proc, port = start_server_file(
        os.path.join(EXAMPLES_SERVER_DIR,
                     "custom_line_protocol_multiplexed.skein"),
        "custom line protocol multiplexed example")
    try:
        with connect_with_retry(port) as client:
            client.sendall(b"hello\n")
            reply = b""
            while not reply.endswith(b"\n"):
                chunk = client.recv(64)
                if not chunk:
                    break
                reply += chunk
        assert reply == b"mux:hello\n", reply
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
            ready_line = proc.stdout.readline().strip()
            if ready_line != "ready=true 2":
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait(timeout=5)
                stderr = proc.stderr.read()
                raise AssertionError(
                    f"ready line {ready_line!r} "
                    f"rc={proc.returncode} stderr={stderr!r}")
            with connect_with_retry(port) as client:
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
            with connect_with_retry(port) as client:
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

    tls_example = os.path.join(EXAMPLES_SERVER_DIR,
                               "custom_line_protocol_tls.skein")
    if shutil.which("openssl") and os.path.exists(tls_example):
        with tempfile.TemporaryDirectory(prefix="skein-server-tls-") as tls_tmp:
            cert = os.path.join(tls_tmp, "cert.pem")
            key = os.path.join(tls_tmp, "key.pem")
            subprocess.run(
                ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                 "-keyout", key, "-out", cert, "-days", "1",
                 "-subj", "/CN=localhost"],
                check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            tls_cases = [(tls_example, "fiber", "line-v2", b"v2:")]
            if has_reuse:
                tls_cases.append(
                    (tls_example, "threads", "line", b"line:"))
                tls_cases.append(
                    (os.path.join(EXAMPLES_SERVER_DIR,
                                  "custom_line_protocol_processes_tls.skein"),
                     "processes", "line-v2", b"v2:"))
            for example_path, model, alpn, prefix in tls_cases:
                probe = socket.socket()
                probe.bind(("127.0.0.1", 0))
                tls_port = probe.getsockname()[1]
                probe.close()
                env = dict(
                    os.environ,
                    SKEIN_SERVER_PORT=str(tls_port),
                    SKEIN_SERVER_MODEL=model,
                    SKEIN_TLS_CERT=cert,
                    SKEIN_TLS_KEY=key,
                )
                proc, port = start_server_file(
                    example_path,
                    f"custom line protocol tls {model}", env=env)
                try:
                    time.sleep(0.3)
                    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
                    ctx.check_hostname = False
                    ctx.verify_mode = ssl.CERT_NONE
                    ctx.set_alpn_protocols([alpn])
                    with connect_with_retry(port) as raw:
                        with ctx.wrap_socket(
                                raw, server_hostname="localhost") as secure:
                            assert secure.selected_alpn_protocol() == alpn
                            secure.sendall(b"hello\n")
                            reply = b""
                            while not reply.endswith(b"\n"):
                                chunk = secure.recv(128)
                                if not chunk:
                                    break
                                reply += chunk
                    expected = (
                        prefix + b"hello tls=true alpn=" +
                        alpn.encode() + b"\n")
                    assert reply == expected, reply
                finally:
                    stop_server(proc)

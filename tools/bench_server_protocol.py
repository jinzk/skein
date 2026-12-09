#!/usr/bin/env python3
"""Benchmark std.server custom line protocols.

Starts a generated custom-protocol server for fiber / threads / processes,
sends a fixed number of newline-framed requests over keep-alive connections,
and reports throughput plus latency percentiles.

Usage:
    python tools/bench_server_protocol.py --bin ./build/skein --mode fiber
    python tools/bench_server_protocol.py --bin ./build/skein --mode both
"""

import argparse
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_BASELINE = os.path.join(
    ROOT, "benchmarks", "bench_server_protocol_baseline.json")

ADAPTER = """\
let line_protocol = {
  "name": func() { return "line"; },
  "capabilities": func() { return {"line": true}; },
  "open": func(connection) {
    return {
      "next": func() {
        let line = connection.read_line(5000);
        if (line == null) { return null; }
        let text = std.string.trim(std.bytes.to_string(line));
        if (text == "") { return null; }
        return {"protocol": "line", "body": std.bytes.from_string(text)};
      },
      "respond": func(response) {
        connection.write(
          std.bytes.from_string(
            "ok:" + std.bytes.to_string(response["body"]) + "\\n"),
          5000);
      },
      "close": func() { connection.close(); }
    };
  }
};
"""

HANDLER = '  "handler": func(request) { return {"body": request["body"]}; }'


def escape(path):
    return path.replace("\\", "\\\\")


def free_port():
    probe = socket.socket()
    probe.bind(("127.0.0.1", 0))
    port = probe.getsockname()[1]
    probe.close()
    return port


def write_worker(path):
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(
            "import std;\n"
            "import std.server;\n"
            + ADAPTER +
            "server.process_worker({\n"
            '  "protocol": line_protocol,\n'
            + HANDLER + "\n"
            "});\n"
        )


def write_server(path, mode, workers, requests, port, worker_path):
    model_literal = {
        "fiber": "std.server.Model.Fiber",
        "threads": "std.server.Model.Threads",
        "processes": "std.server.Model.Processes",
    }[mode]
    lines = [
        "import std;\n",
        "import std.server;\n",
        ADAPTER,
        'server.register_protocol("line", func(config) {\n',
        "  return line_protocol;\n",
        "});\n",
        "let srv = server.new({\n",
        f'  "model": {model_literal},\n',
    ]
    if mode != "fiber":
        lines.append('  "strategy": std.server.Strategy.ReusePort,\n')
    lines.extend([
        '  "protocol": "line",\n',
        '  "listen": {"host": "127.0.0.1", "port": '
        f"{port}}},\n",
        f'  "workers": {workers},\n',
    ])
    if mode == "processes":
        lines.append(
            f'  "entry": {{"script": "{escape(worker_path)}"}},\n')
    lines.extend([
        HANDLER + ",\n",
        '  "limits": {"max_requests": 0}\n',
        "});\n",
    ])
    if mode == "fiber":
        lines.extend([
            'std.console.write_line(str(srv.listener["port"]));\n',
            "std.io.flush(std.io.stdout);\n",
            "srv.serve();\n",
        ])
    else:
        lines.extend([
            "srv.start();\n",
            'std.console.write_line(str(srv.listener["port"]));\n',
            "std.io.flush(std.io.stdout);\n",
            "srv.join();\n",
        ])
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("".join(lines))


def run_clients(port, requests, concurrency, timeout):
    per_thread = requests // concurrency
    remainder = requests % concurrency
    start_event = threading.Event()
    latencies = []
    errors = []
    lock = threading.Lock()

    def client(count):
        connection = None
        try:
            connection = socket.create_connection(
                ("127.0.0.1", port), timeout=timeout)
            connection.settimeout(timeout)
            start_event.wait()
            for _ in range(count):
                began = time.perf_counter()
                connection.sendall(b"hello\n")
                reply = b""
                while not reply.endswith(b"\n"):
                    chunk = connection.recv(64)
                    if not chunk:
                        break
                    reply += chunk
                elapsed = time.perf_counter() - began
                with lock:
                    latencies.append(elapsed)
                if reply != b"ok:hello\n":
                    with lock:
                        errors.append(repr(reply))
                    break
        except Exception as exc:  # noqa: BLE001 - report client failures
            with lock:
                errors.append(repr(exc))
        finally:
            if connection is not None:
                connection.close()

    threads = []
    for index in range(concurrency):
        count = per_thread + (1 if index < remainder else 0)
        thread = threading.Thread(target=client, args=(count,))
        thread.start()
        threads.append(thread)

    started = time.perf_counter()
    start_event.set()
    for thread in threads:
        thread.join()
    elapsed = time.perf_counter() - started
    return elapsed, latencies, errors


def percentile(values, fraction):
    if not values:
        return 0.0
    ordered = sorted(values)
    index = int(round((len(ordered) - 1) * fraction))
    return ordered[index]


def stop_server(proc):
    if proc.poll() is not None:
        return
    if os.name != "nt":
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGTERM)
        except ProcessLookupError:
            pass
    else:
        proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        if os.name != "nt":
            try:
                os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            except ProcessLookupError:
                pass
        else:
            proc.kill()
        proc.wait(timeout=5)


def run_case(binary, mode, workers, requests, concurrency, timeout):
    with tempfile.TemporaryDirectory() as tmp:
        worker_path = os.path.join(tmp, "bench_worker.skein")
        write_worker(worker_path)
        server_path = os.path.join(tmp, "bench_server.skein")
        port = free_port()
        write_server(server_path, mode, workers, requests, port, worker_path)
        proc = subprocess.Popen(
            [binary, server_path],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            start_new_session=(os.name != "nt"),
        )
        try:
            line = proc.stdout.readline().strip()
            if not line.isdigit():
                stderr = proc.stderr.read()
                raise SystemExit(
                    f"{mode}: server did not listen: {line!r} {stderr}")
            actual_port = int(line)
            time.sleep(0.2)
            elapsed, latencies, errors = run_clients(
                actual_port, requests, concurrency, timeout)
            stop_server(proc)
            if errors:
                stderr = proc.stderr.read() if proc.stderr else ""
                raise SystemExit(
                    f"{mode}: client errors: {errors[:3]} stderr={stderr}")
            rate = requests / elapsed if elapsed > 0 else 0.0
            return {
                "mode": mode,
                "workers": workers,
                "requests": requests,
                "concurrency": concurrency,
                "elapsed": elapsed,
                "rate": rate,
                "p50_ms": percentile(latencies, 0.50) * 1000.0,
                "p95_ms": percentile(latencies, 0.95) * 1000.0,
                "p99_ms": percentile(latencies, 0.99) * 1000.0,
            }
        finally:
            stop_server(proc)


def baseline_key(result):
    mode = result["mode"]
    if mode == "fiber":
        return "fiber"
    return f"{mode}_reuse_port"


def load_baseline(path):
    if not path or not os.path.exists(path):
        return {}
    with open(path, "r", encoding="utf-8") as handle:
        data = json.load(handle)
    return data.get(sys.platform, data.get("linux", {}))


def print_result(result):
    print(
        f"{result['mode']}: {result['rate']:.0f} req/s "
        f"p50={result['p50_ms']:.2f}ms p95={result['p95_ms']:.2f}ms "
        f"p99={result['p99_ms']:.2f}ms "
        f"({result['requests']} requests, {result['concurrency']} clients)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", default="./skein",
                        help="path to the skein interpreter")
    parser.add_argument("--mode", choices=["fiber", "threads", "processes",
                                           "both", "all"],
                        default="fiber", help="server model to benchmark")
    parser.add_argument("--workers", type=int, default=4,
                        help="worker count for threads / processes")
    parser.add_argument("--requests", type=int, default=1000,
                        help="total requests per case")
    parser.add_argument("--concurrency", type=int, default=8,
                        help="client connections")
    parser.add_argument("--timeout", type=float, default=60.0,
                        help="server/client timeout in seconds")
    parser.add_argument("--check-rate", type=float, default=0.0,
                        help="fail when throughput is below this req/s")
    parser.add_argument("--baseline", default=DEFAULT_BASELINE,
                        help="throughput baseline JSON")
    parser.add_argument("--max-regression", type=float, default=0.5,
                        help="allowed fractional drop below the baseline")
    args = parser.parse_args()

    if args.workers <= 0:
        parser.error("--workers must be positive")
    if args.requests <= 0 or args.concurrency <= 0:
        parser.error("--requests and --concurrency must be positive")
    if args.requests < args.concurrency:
        parser.error("--requests must be at least --concurrency")

    if args.mode == "all":
        modes = ["fiber", "threads", "processes"]
    elif args.mode == "both":
        modes = ["fiber", "threads"]
    else:
        modes = [args.mode]

    baseline = load_baseline(args.baseline)
    failures = 0
    for mode in modes:
        try:
            result = run_case(
                args.bin, mode, args.workers, args.requests,
                args.concurrency, args.timeout)
        except SystemExit as exc:
            failures += 1
            print(f"{mode}: {exc}", file=sys.stderr)
            continue
        print_result(result)
        if args.check_rate > 0 and result["rate"] < args.check_rate:
            failures += 1
            print(
                f"{mode}: throughput {result['rate']:.0f} req/s is below "
                f"{args.check_rate:.0f} req/s",
                file=sys.stderr,
            )
        if baseline:
            key = baseline_key(result)
            reference = baseline.get(key)
            if isinstance(reference, (int, float)) and reference > 0:
                limit = reference * (1.0 - args.max_regression)
                if result["rate"] < limit:
                    failures += 1
                    print(
                        f"{key}: throughput {result['rate']:.0f} req/s is "
                        f"below {limit:.0f} req/s (baseline {reference:.0f}, "
                        f"max regression {args.max_regression:.0%})",
                        file=sys.stderr,
                    )
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""REPL block-expression statements finish at the end of the input line.

A trailing macro block, an `expr {}` expression and an `on error` handler must
not wait for a following token before the REPL reports their result.
"""
import subprocess
import sys
import threading
import time

BIN = sys.argv[1]

proc = subprocess.Popen(
    [BIN, "-i"],
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=subprocess.PIPE,
)
buffer = bytearray()
lock = threading.Lock()
stop = False


def reader():
    while not stop:
        chunk = proc.stdout.read(1)
        if not chunk:
            break
        with lock:
            buffer.extend(chunk)


thread = threading.Thread(target=reader, daemon=True)
thread.start()


def step(label, line, needle, timeout=5.0):
    with lock:
        start = len(buffer)
    proc.stdin.write(line.encode("utf-8") + b"\n")
    proc.stdin.flush()
    deadline = time.time() + timeout
    while time.time() < deadline:
        with lock:
            out = bytes(buffer[start:])
        if needle.encode("utf-8") in out:
            print(f"{label}: ok")
            return True
        time.sleep(0.05)
    with lock:
        out = bytes(buffer[start:])
    print(f"{label}: missing {needle!r}; got {out!r}", file=sys.stderr)
    return False


ok = True
try:
    time.sleep(0.3)
    proc.stdin.write(
        b'macro m(v: expr, body: block) { #body }\n'
        b'import std;\n'
    )
    proc.stdin.flush()
    time.sleep(0.3)

    ok &= step("macro trailing block",
               'm!(1) { println("REPL_MACRO_BODY"); }',
               "REPL_MACRO_BODY")
    ok &= step("expr block expression", "expr { 7; }", "= 7")
    ok &= step("on error handler",
               "1 on error(e) { std.error.recover!(7); }", "= 1")
    ok &= step("expr block with on error",
               "expr { 1 / 0; } on error(e) { std.error.recover!(9); }",
               "= 9")

    proc.stdin.write(b":q\n")
    proc.stdin.flush()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
finally:
    stop = True
    if proc.poll() is None:
        proc.kill()
        proc.wait()
    err = proc.stderr.read().decode("utf-8", "replace")
    if err:
        print(err, file=sys.stderr)
        ok = False

sys.exit(0 if ok else 1)

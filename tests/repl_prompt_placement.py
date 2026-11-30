#!/usr/bin/env python3
"""REPL prompts must start on a fresh line after no-newline output."""
import subprocess
import sys

BIN = sys.argv[1]

CASES = [
    (b'import std; std.console.write("abc");\n:quit\n', b'> abc\n> '),
    (b'import std; std.console.write_line("abc");\n:quit\n', b'> abc\n> '),
    (b'import std; std.console.write("a"); std.console.write("b");\n:quit\n',
     b'> ab\n> '),
]


def run(source, allow_stderr=False):
    proc = subprocess.run(
        [BIN, "-i"],
        input=source,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=10,
    )
    stdout = proc.stdout.replace(b"\r\n", b"\n")
    if proc.returncode != 0:
        raise AssertionError(
            f"interpreter exited with {proc.returncode}: "
            f"stdout={stdout!r}, stderr={proc.stderr!r}")
    if proc.stderr and not allow_stderr:
        raise AssertionError(f"unexpected stderr: {proc.stderr!r}")
    return stdout, proc.stderr


for source, expected in CASES:
    actual, _ = run(source)
    if actual != expected:
        raise AssertionError(
            f"input={source!r}: expected {expected!r}, got {actual!r}")

# A syntax error in a macro header must not leave the lexer waiting for the
# body: the next line is evaluated and the ordinary prompt returns.
source = b"macro x(x, y:block) {\n1 + 2\n:quit\n"
stdout, stderr = run(source, allow_stderr=True)
if b"syntax error" not in stderr:
    raise AssertionError(f"missing syntax error: {stderr!r}")
if stdout != b"> \n> = 3\n> ":
    raise AssertionError(f"input={source!r}: unexpected stdout {stdout!r}")

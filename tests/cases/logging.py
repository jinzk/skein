#!/usr/bin/env python3
"""Tests for std.log."""

import json
import os
import re
import subprocess
import tempfile

from harness import *  # noqa: F401,F403


def run_cases():
    proc = run(
        "import std;\n"
        'let lg = std.log.new({"name": "app", "level": "info", '
        '"time": std.log.TimeZone.Utc});\n'
        'lg.emit("debug", "hidden");\n'
        'lg.emit("info", "hello", {"count": 3, "ok": true});\n'
    )
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout == "", proc.stdout
    lines = proc.stderr.strip().splitlines()
    assert len(lines) == 1, proc.stderr
    assert re.match(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z ", lines[0]), \
        lines[0]
    assert " INFO  app: hello count=3 ok=true" in lines[0], lines[0]
    assert "hidden" not in proc.stderr, proc.stderr

    check(
        "std.log enum parsers",
        "import std;\n"
        'std.console.write_line(std.enum.tag(std.log.format("json")));\n'
        'std.console.write_line(std.enum.tag(std.log.output("file")));\n'
        'std.console.write_line(std.enum.tag(std.log.timezone("utc")));\n'
        'std.console.write_line(std.enum.tag(std.log.on_error("warn")));\n',
        stdout_all=[
            "std.log.Format.Json",
            "std.log.Output.File",
            "std.log.TimeZone.Utc",
            "std.log.OnError.Warn",
        ],
    )
    check(
        "std.log rejects string format",
        "import std;\n"
        'std.log.new({"format": "json"});\n',
        stderr="format must be std.log.Format",
    )
    check(
        "std.log rejects string output",
        "import std;\n"
        'std.log.new({"output": "file", "path": "unused.log"});\n',
        stderr="output must be std.log.Output",
    )
    check(
        "std.log rejects string on_error",
        "import std;\n"
        'std.log.new({"on_error": "warn"});\n',
        stderr="on_error must be std.log.OnError",
    )

    proc = run(
        "import std;\n"
        'let lg = std.log.new({"name": "app", "fields": {"service": "demo"}});\n'
        'lg.with({"request_id": "r1"}).emit("warn", "scoped");\n'
        'lg.emit("info", "plain");\n'
    )
    lines = proc.stderr.strip().splitlines()
    assert len(lines) == 2, proc.stderr
    assert "WARN  app: scoped service=demo request_id=r1" in lines[0], lines[0]
    assert "INFO  app: plain service=demo" in lines[1], lines[1]
    assert "request_id" not in lines[1], lines[1]

    proc = run(
        "import std;\n"
        'let lg = std.log.new({"format": std.log.Format.Json, "name": "j", "time": std.log.TimeZone.Utc});\n'
        'lg.emit("info", "msg", {"s": "x\\"y", "n": null, "l": [1, 2], '
        '"b": true, "f": 1.5});\n'
    )
    payload = json.loads(proc.stderr.strip())
    assert payload["level"] == "info", payload
    assert payload["logger"] == "j", payload
    assert payload["message"] == "msg", payload
    assert payload["time"].endswith("Z"), payload
    assert payload["fields"] == {
        "s": 'x"y', "n": None, "l": [1, 2], "b": True, "f": 1.5,
    }, payload

    proc = run(
        "import std;\n"
        'let lg = std.log.new({"writer": func(record) { std.console.write(record); }, '
        '"name": "w"});\n'
        'lg.emit("info", "captured", {"x": 1});\n'
        'lg.emit("debug", "hidden");\n'
    )
    assert proc.returncode == 0, proc.stderr
    assert "INFO  w: captured x=1" in proc.stdout, proc.stdout
    assert "hidden" not in proc.stdout, proc.stdout

    proc = run(
        "import std;\n"
        'let lg = std.log.new({});\n'
        'lg.emit("warn", "warned");\n'
        'lg.emit("trace", "filtered");\n'
        'lg.set_level("trace");\n'
        'lg.emit("trace", "visible");\n'
    )
    assert "WARN" in proc.stderr and "warned" in proc.stderr, proc.stderr
    assert "visible" in proc.stderr, proc.stderr
    assert "filtered" not in proc.stderr, proc.stderr

    proc = run(
        "import std;\n"
        'std.log.emit("info", "default line");\n'
        'std.log.set_level("debug");\n'
        'std.log.emit("debug", "debug line");\n'
        "std.log.flush();\n"
    )
    assert "INFO  default line" in proc.stderr, proc.stderr
    assert "DEBUG debug line" in proc.stderr, proc.stderr

    proc = run(
        "import std;\n"
        "std.console.write_line(str(std.log.levels()));\n"
        "std.console.write_line(str(std.type.kind_of(std.log.levels())));\n"
    )
    assert "[trace, debug, info, warn, error]" in proc.stdout, proc.stdout
    assert "list" in proc.stdout, proc.stdout

    proc = run("import std;\nstd.log.levels(1);\n")
    assert "std.log.levels expects 0 arguments" in proc.stderr, proc.stderr

    proc = run(
        "import std;\n"
        'let lg = std.log.new({"name": "app"});\n'
        "std.console.write_line(std.type.kind_of(lg));\n"
        "std.console.write_line(str(lg));\n"
    )
    assert "userdata" in proc.stdout, proc.stdout
    assert "logger(app)" in proc.stdout, proc.stdout

    with tempfile.TemporaryDirectory() as temporary:
        path = os.path.join(temporary, "app.log")
        proc = run(
            "import std;\n"
            f'let lg = std.log.new({{"output": std.log.Output.File, '
            f'"path": {skein_string(path)}, "format": std.log.Format.Json, '
            '"name": "file"});\n'
            'lg.emit("info", "one", {"x": 1});\n'
            'lg.emit("warn", "two");\n'
            "lg.flush();\n"
        )
        assert proc.returncode == 0, proc.stderr
        with open(path, encoding="utf-8") as handle:
            lines = [json.loads(line) for line in handle if line.strip()]
        assert [item["message"] for item in lines] == ["one", "two"], lines
        assert lines[0]["fields"]["x"] == 1, lines

        proc = run(
            "import std;\n"
            f'let lg = std.log.new({{"output": std.log.Output.File, '
            f'"path": {skein_string(path)}, "format": std.log.Format.Json, '
            '"append": false});\n'
            'lg.emit("info", "truncated");\n'
            "lg.flush();\n"
        )
        assert proc.returncode == 0, proc.stderr
        with open(path, encoding="utf-8") as handle:
            lines = [json.loads(line) for line in handle if line.strip()]
        assert len(lines) == 1, lines
        assert lines[0]["message"] == "truncated", lines

    check(
        "std log unknown option",
        'import std;\nstd.log.new({"levle": "debug"});\n',
        stderr='unknown option "levle"',
    )
    check(
        "std log unknown level",
        'import std;\nstd.log.new({"level": "nope"});\n',
        stderr='unknown level "nope"',
    )
    check(
        "std log file needs path",
        'import std;\nstd.log.new({"output": std.log.Output.File});\n',
        stderr='requires a path',
    )
    check(
        "std log file path type",
        "import std;\n"
        "let r = std.result.capture(func() { return "
        'std.log.new({"output": std.log.Output.File, "path": 123}); });\n'
        "std.error.kind(std.result.error(r));\n",
        stdout="= fs.invalid_path",
    )
    with tempfile.TemporaryDirectory() as temporary:
        missing = os.path.join(temporary, "missing", "app.log")
        check(
            "std log file path missing",
            "import std;\n"
            "let r = std.result.capture(func() { return "
            'std.log.new({"output": std.log.Output.File, "path": ' +
            skein_string(missing) + '}); });\n'
            "std.error.kind(std.result.error(r));\n",
            stdout="= fs.not_found",
        )
    check(
        "std log writer conflict",
        'import std;\n'
        'std.log.new({"writer": func(r) { }, "output": std.log.Output.Stderr});\n',
        stderr="cannot be combined",
    )
    check(
        "std log message type",
        "import std;\nstd.log.new({}).emit(\"info\", 1);\n",
        stderr="message must be a string",
    )
    check(
        "std log level methods removed",
        "import std;\nstd.log.new({}).info(1);\n",
        stderr="logger has no field info",
    )
    check(
        "std log level macros removed",
        "std.log.info!(\"x\");\n",
        stderr="macro std.log.info is not a known",
    )
    check(
        "std log module level functions removed",
        "std.log.info(\"x\");\n",
        stderr="key not found",
    )

    proc = run(
        "import std;\n"
        'std.log.set_level("warn");\n'
        'std.console.write_line(str(std.log.enabled("debug")));\n'
        'std.console.write_line(str(std.log.enabled("error")));\n'
        'let lg = std.log.new({"level": "trace"});\n'
        'std.console.write_line(str(lg.enabled("trace")));\n'
        'std.console.write_line(str(lg.enabled("info")));\n'
    )
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == [
        "false",
        "true",
        "true",
        "true",
    ], proc.stdout

    cli_source = (
        "import std;\n"
        'std.log.log!(debug, "cli debug", {"n": 1});\n'
        'std.log.log!(trace, "cli trace");\n'
        "std.log.flush();\n"
    )

    def run_cli(*flags):
        return subprocess.run(
            [BIN, *flags, "-"],
            input=cli_source,
            text=True,
            encoding="utf-8",
            capture_output=True,
            timeout=5,
        )

    proc = run_cli("--debug")
    assert proc.returncode == 0, proc.stderr
    assert "DEBUG cli debug n=1" in proc.stderr, proc.stderr
    assert "cli trace" not in proc.stderr, proc.stderr

    proc = run_cli("--log-level=trace")
    assert proc.returncode == 0, proc.stderr
    assert "DEBUG cli debug n=1" in proc.stderr, proc.stderr
    assert "TRACE cli trace" in proc.stderr, proc.stderr

    proc = run_cli("--log-level=warn", "--debug")
    assert proc.returncode == 0, proc.stderr
    assert "cli debug" not in proc.stderr, proc.stderr
    assert "cli trace" not in proc.stderr, proc.stderr

    proc = run_cli("--log-level=bogus")
    assert proc.returncode == 2, proc.stderr
    assert "invalid --log-level value 'bogus'" in proc.stderr, proc.stderr

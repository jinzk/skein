#!/usr/bin/env python3
"""Internal script_eval (E0) semantics."""

from harness import check


def run_cases():
    check(
        "script eval returns last expression",
        "import std;\n"
        'std.console.write_line(str(std._script.eval("1 + 2")));\n',
        stdout="3",
    )

    check(
        "script eval trailing newline",
        "import std;\n"
        'std.console.write_line(str(std._script.eval("1 + 2\\n")));\n',
        stdout="3",
    )

    check(
        "script eval multi-statement result",
        "import std;\n"
        'std.console.write_line(str(std._script.eval("let x = 4; x * 3")));\n',
        stdout="12",
    )

    check(
        "script eval default isolated scope",
        "import std;\n"
        'std._script.eval("let hidden = 42;");\n'
        "let r = std._script.eval(\"hidden\") on error(e) {\n"
        '  std.error.recover!("isolated");\n'
        "};\n"
        "std.console.write_line(str(r));\n",
        stdout="isolated",
    )

    check(
        "script eval supports import",
        "import std;\n"
        'let r = std._script.eval('
        '"import std; std.string.trim(\\"  hi  \\")");\n'
        "std.console.write_line(str(r));\n",
        stdout="hi",
    )

    check(
        "script eval nested call",
        "import std;\n"
        'let r = std._script.eval("std._script.eval(\\"1 + 1\\")");\n'
        "std.console.write_line(str(r));\n",
        stdout="2",
    )

    check(
        "script eval recovers from parse error",
        "import std;\n"
        'let r = std._script.eval("let x = ;") on error(e) {\n'
        '  std.error.recover!("caught");\n'
        "};\n"
        "std.console.write_line(str(r));\n",
        stdout="caught",
    )

    check(
        "script eval accepts options",
        "import std;\n"
        'let r = std._script.eval("1 + 1", {\n'
        '  "path": "inline",\n'
        '  "package": "probe",\n'
        '  "module": "probe",\n'
        '  "isolated": true,\n'
        '  "typecheck": true\n'
        "});\n"
        "std.console.write_line(str(r));\n",
        stdout="2",
    )

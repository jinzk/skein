#!/usr/bin/env python3
"""Diagnostic parity: exact line and column for AST and VM backends."""

import os
import tempfile

from harness import *  # noqa: F401,F403


def run_cases():
    check(
        "diagnostic type error location",
        "1 + true;\n",
        stderr="1:1: runtime error: cannot add int and bool",
    )
    check(
        "diagnostic undefined symbol location",
        "missing;\n",
        stderr="1:8: runtime error: symbol not found missing",
    )
    check(
        "diagnostic missing argument location",
        "func f(a) { return a; }\nf();\n",
        stderr="2:2: runtime error: function expects 1 argument(s), got 0",
    )
    check(
        "diagnostic extra argument location",
        "func f(a) { return a; }\nf(1, 2);\n",
        stderr="2:6: type error: function expects 1 argument(s), got 2",
    )
    check(
        "diagnostic match failure location",
        "match (1) { case 2 => 1; }\n",
        stderr="1:8: runtime error: match: no arm matched",
    )
    check(
        "diagnostic uncaught pass location",
        "import std;\n"
        "let v = (1 / 0) on error(e) { std.error.pass!(e); };\n",
        stderr="2:10: runtime error: uncaught fail: division by zero",
    )
    check(
        "diagnostic defer failure location",
        "import std;\n"
        'func boom() { std.error.fail!("defer boom"); }\n'
        "func f() { defer boom(); return 1; }\n"
        "f();\n",
        stderr="2:29: runtime error: uncaught fail: defer boom",
    )
    check(
        "diagnostic parameter pattern location",
        "func f([a, b]) { return a; }\nf([1]);\n",
        stderr="2:2: runtime error: function parameter does not match its pattern",
    )
    check(
        "diagnostic const assignment location",
        "const x = 1; x = 2;\n",
        stderr="1:16: runtime error: cannot assign to constant x",
    )
    check(
        "diagnostic break location",
        "break;\n",
        stderr="1:1: runtime error: break outside loop",
    )
    check(
        "diagnostic recover location",
        "import std;\n"
        "std.error.recover!(1);\n",
        stderr="2:18: runtime error: recover outside error handler",
    )
    check(
        "diagnostic complex lvalue location",
        'func f() { return {"x": 1}; } f().x = 2;\n',
        stderr="1:32: runtime error: cannot assign through this expression",
    )
    check(
        "diagnostic label on non-loop",
        "x: if (1) { std.console.write(1); }\n",
        stdout="1",
    )
    check(
        "diagnostic fail trace",
        "import std;\n"
        'func inner() { std.error.fail!("boom"); }\n'
        "func middle() { inner(); }\n"
        "func outer() { middle(); }\n"
        "let value = outer() on error(e) {\n"
        "  std.console.write_line(str((std.error.trace(e)).length()));\n"
        '  std.console.write_line(std.error.trace(e)[0]["function"]);\n'
        '  std.console.write_line(str(std.error.location(e)["line"]));\n'
        "  std.console.write_line(std.error.format_trace(e));\n"
        "  std.error.recover!(null);\n"
        "};\n",
        stdout_all=[
            "3", "inner", "2",
            "in inner() called from line 3",
            "in middle() called from line 4",
            "in outer() called from line 5",
        ],
    )
    check(
        "diagnostic runtime error trace",
        "import std;\n"
        'func inner() { std.string.replace("a", "", "b"); }\n'
        "func middle() { inner(); }\n"
        "middle() on error(e) {\n"
        "  std.console.write_line(std.error.kind(e));\n"
        "  std.console.write_line(str((std.error.trace(e)).length()));\n"
        '  std.console.write_line(str(std.error.location(e)["line"]));\n'
        "  std.console.write_line(std.error.format_trace(e));\n"
        "  std.error.recover!(null);\n"
        "};\n",
        stdout_all=[
            "runtime", "2", "2",
            "runtime: std.string.replace search must not be empty",
            "in inner() called from line 3",
        ],
    )
    check(
        "diagnostic user error has no trace",
        "import std;\n"
        'let e = std.error.new("custom", "boom");\n'
        "std.console.write_line(str(std.error.location(e)));\n"
        "std.console.write_line(str((std.error.trace(e)).length()));\n"
        "std.console.write_line(std.error.format_trace(e));\n",
        stdout_all=["null", "0", "custom: boom"],
    )
    check(
        "diagnostic private field",
        "struct Box { _value: int; }\n"
        "let box = Box { _value: 1 };\n"
        "std.console.write_line(box._value);\n",
        stderr="runtime error: private member _value",
    )
    check(
        "diagnostic private method",
        "struct Box { func _secret(self) { return 1; } }\n"
        "let box = Box {};\n"
        "std.console.write_line(box._secret());\n",
        stderr="runtime error: private member _secret",
    )

    # `_` members are private to their defining package, not to the whole
    # process: package functions and methods may use them, callers may not.
    with tempfile.TemporaryDirectory() as tmp:
        def write(rel, text):
            path = os.path.join(tmp, rel)
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(text)
            return path

        write("privpkg.skein",
              "package privpkg {\n"
              "  export struct Box {\n"
              "    _value: int;\n"
              "    func _secret(self): int { return self._value; }\n"
              "    func reveal(self): int { return self._secret(); }\n"
              "  }\n"
              "  export func make(value: int): Box {\n"
              "    return Box { _value: value };\n"
              "  }\n"
              "  export func hidden_value(box: Box): int {\n"
              "    return box._value;\n"
              "  }\n"
              "  export struct Inner { x: int; }\n"
              "  export struct Outer { _inner: Inner; }\n"
              "  export func make_outer(): Outer {\n"
              "    return Outer { _inner: Inner { x: 1 } };\n"
              "  }\n"
              "  export func poke_outer(outer: Outer): Outer {\n"
              "    outer._inner.x = 9;\n"
              "    return outer;\n"
              "  }\n"
              "  export func describe_outer(outer: Outer): int {\n"
              "    return match (outer) {\n"
              "      case Outer { _inner } => _inner.x;\n"
              "    };\n"
              "  }\n"
              "}\n")
        ok = write("ok.skein",
                   "import std;\n"
                   "import privpkg;\n"
                   "let box = privpkg.make(3);\n"
                   "std.console.write_line(privpkg.hidden_value(box));\n"
                   "std.console.write_line(box.reveal());\n"
                   "let outer = privpkg.make_outer();\n"
                   "let poked = privpkg.poke_outer(outer);\n"
                   "std.console.write_line(privpkg.describe_outer(poked));\n")
        proc = run_file(ok)
        assert proc.returncode == 0, proc.stderr
        assert proc.stdout.splitlines() == ["3", "3", "9"], proc.stdout

        for member, source in (
            ("_value", "std.console.write_line(box._value);\n"),
            ("_secret", "std.console.write_line(box._secret());\n"),
        ):
            bad = write("bad_" + member.lstrip("_") + ".skein",
                        "import std;\n"
                        "import privpkg;\n"
                        "let box = privpkg.make(3);\n" + source)
            proc = run_file(bad)
            assert proc.returncode == 1, proc.stdout
            assert "private member " + member in proc.stderr, proc.stderr

        bad = write("bad_intermediate.skein",
                    "import privpkg;\n"
                    "let outer = privpkg.make_outer();\n"
                    "outer._inner.x = 3;\n")
        proc = run_file(bad)
        assert proc.returncode == 1, proc.stdout
        assert "private member _inner" in proc.stderr, proc.stderr

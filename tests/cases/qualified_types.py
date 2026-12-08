#!/usr/bin/env python3
"""Qualified package paths in type positions, literals and constructors."""
import os
import tempfile

from harness import *  # noqa: F401,F403


def write(tmp, rel, text):
    path = os.path.join(tmp, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    return path


def run_ok(tmp, source, expected):
    main = write(tmp, "main.skein", source)
    proc = run_file(main)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == expected, proc.stdout


def run_error(tmp, source, expected):
    main = write(tmp, "main.skein", source)
    proc = run_file(main)
    assert proc.returncode != 0, proc.stdout
    assert expected in proc.stderr, proc.stderr


def run_cases():
    with tempfile.TemporaryDirectory() as tmp:
        open(os.path.join(tmp, ".skeinroot"), "w", encoding="utf-8").close()
        write(tmp, "aa.skein", "package aa { export let root = \"aa\"; }\n")
        write(
            tmp,
            "aa/bb.skein",
            "package bb {\n"
            "  export struct T { x: int; }\n"
            "  impl T {\n"
            "    func new(x: int) { return T { x: x }; }\n"
            "  }\n"
            "  export enum E { A { n: int; }; B; }\n"
            "}\n",
        )
        write(
            tmp,
            "aa/bb/cc.skein",
            "package cc { export struct U { n: int; } }\n",
        )

        run_ok(
            tmp,
            "import std;\n"
            "import aa;\n"
            "let p: aa.bb.T = aa.bb.T { x: 3 };\n"
            "std.console.write_line(str(p.x));\n"
            "let e: aa.bb.E = aa.bb.E.A { n: 5 };\n"
            "std.console.write_line(str(e));\n"
            "std.console.write_line(str(aa.bb.E.B));\n"
            "let q = aa.bb.T.new(7);\n"
            "std.console.write_line(str(q.x));\n"
            "let u: aa.bb.cc.U = aa.bb.cc.U { n: 11 };\n"
            "std.console.write_line(str(u.n));\n"
            "std.console.write_line(str(p is aa.bb.T));\n",
            ["3", "E.A { n: 5 }", "E.B", "7", "11", "true"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "import aa;\n"
            "let p = aa.bb.T { x: 3 };\n"
            "std.console.write_line(match (p) {\n"
            "  case aa.bb.T { x } => str(x);\n"
            "});\n"
            "std.console.write_line(match (p) {\n"
            "  case aa.bb.T => \"type\";\n"
            "});\n"
            "let e = aa.bb.E.A { n: 5 };\n"
            "std.console.write_line(match (e) {\n"
            "  case aa.bb.E.A { n } => str(n);\n"
            "  case aa.bb.E.B => \"b\";\n"
            "});\n"
            "let aa.bb.T { x } = aa.bb.T { x: 9 };\n"
            "std.console.write_line(str(x));\n"
            "let aa.bb.E.A { n } = aa.bb.E.A { n: 7 };\n"
            "std.console.write_line(str(n));\n"
            "func show(aa.bb.T { x }) { return x; }\n"
            "std.console.write_line(str(show(aa.bb.T { x: 4 })));\n",
            ["3", "type", "5", "9", "7", "4"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "import aa;\n"
            "func worker(ctx) {\n"
            "  return match (aa.bb.T { x: 3 }) {\n"
            "    case aa.bb.T { x } => x;\n"
            "  };\n"
            "}\n"
            "let blob = std.entry.encode(worker);\n"
            "let t = std.thread.spawn_entry(blob, std.thread.Message.from({}));\n"
            "std.console.write_line(str(t.join()[\"value\"]));\n",
            ["3"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "import aa.bb;\n"
            "let u: aa.bb.cc.U = aa.bb.cc.U { n: 12 };\n"
            "std.console.write_line(str(u.n));\n"
            "let v: bb.cc.U = bb.cc.U { n: 13 };\n"
            "std.console.write_line(str(v.n));\n",
            ["12", "13"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "import aa as a;\n"
            "let p: a.bb.T = a.bb.T { x: 4 };\n"
            "std.console.write_line(str(p.x));\n",
            ["4"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "func make() {\n"
            "  enum Kind { A { n: int = 5; }; B; }\n"
            "  let k = Kind.A {};\n"
            "  return k.n;\n"
            "}\n"
            "std.console.write_line(str(make()));\n",
            ["5"],
        )

        run_ok(
            tmp,
            "import std;\n"
            "import std.linalg;\n"
            "let v: std.linalg.Vector = std.linalg.Vector.new(std.tensor.zeros([3], std.tensor.DType.F64));\n"
            "std.console.write_line(str(v.len()));\n"
            "let m: std.linalg.Matrix = std.linalg.Matrix.new(std.tensor.zeros([2, 3], std.tensor.DType.F64));\n"
            "std.console.write_line(str(m.rows()));\n",
            ["3", "2"],
        )

        run_ok(
            tmp,
            "import std as s;\n"
            "import std.linalg;\n"
            "let v: s.linalg.Vector = s.linalg.Vector.new(std.tensor.zeros([3], std.tensor.DType.F64));\n"
            "std.console.write_line(str(v.len()));\n",
            ["3"],
        )

        run_error(
            tmp,
            "import std;\n"
            "import aa;\n"
            "let p = aa.bb.Missing { x: 1 };\n",
            "aa.bb.Missing",
        )

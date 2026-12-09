#!/usr/bin/env python3
"""Filesystem helpers: mkdtemp, remove, copy, which and glob."""

import os
import subprocess
import sys
import tempfile

BIN = os.path.abspath(sys.argv[1])


def main():
    bin_dir = os.path.dirname(BIN)
    name = os.path.splitext(os.path.basename(BIN))[0]
    env = dict(os.environ)
    env["PATH"] = bin_dir + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory(prefix="skein-fs-helpers-") as tmp:
        root = os.path.join(tmp, "root").replace("\\", "/")
        source = (
            "import std;\n"
            "import std.path;\n"
            f'let root = "{root}";\n'
            'std.fs.mkdir(root, {"recursive": true});\n'
            'let base = std.fs.mkdtemp({"prefix": "skein-fs-"});\n'
            'std.console.write_line("mkdtemp=" + str(std.fs.stat(base, {})["kind"] == std.fs.FileKind.Dir));\n'
            'std.fs.mkdir(path.join([base, "a/b/c"], {"style": path.HOST}), '
            '{"recursive": true});\n'
            'std.fs.write_text(path.join([base, "a/b/c/one.txt"], '
            '{"style": path.HOST}), "one", {"encoding": "utf-8"});\n'
            'std.fs.write_text(path.join([base, "root.txt"], '
            '{"style": path.HOST}), "root", {"encoding": "utf-8"});\n'
            'let files = std.fs.glob('
            'path.join([base, "*.txt"], {"style": path.HOST}), {});\n'
            'std.console.write_line("glob=" + str((files).length()));\n'
            'std.fs.copy(path.join([base, "root.txt"], {"style": path.HOST}), '
            'path.join([base, "copy.txt"], {"style": path.HOST}), {});\n'
            'std.console.write_line("copy=" + str(std.fs.exists('
            'path.join([base, "copy.txt"], {"style": path.HOST}))));\n'
            'std.fs.copy(base, path.join([root, "tree"], '
            '{"style": path.HOST}), {"recursive": true});\n'
            'std.console.write_line("tree=" + str(std.fs.exists('
            'path.join([root, "tree/root.txt"], {"style": path.HOST}))));\n'
            'std.console.write_line("which_abs=" + str(std.fs.which(std.sys.executable()) '
            '!= null));\n'
            f'std.console.write_line("which_name=" + str(std.fs.which("{name}") != null));\n'
            'std.console.write_line("which_missing=" + str(std.fs.which('
            '"definitely-not-a-real-tool-xyz") == null));\n'
            'std.fs.remove(base, {"recursive": true, "missing_ok": true});\n'
            'std.console.write_line("removed=" + str(std.fs.remove(base, '
            '{"recursive": true, "missing_ok": true}) == false));\n'
            'std.fs.remove(root, {"recursive": true, "missing_ok": true});\n'
        )
        proc = subprocess.run(
            [BIN],
            input=source,
            text=True,
            encoding="utf-8",
            capture_output=True,
            timeout=60,
            env=env,
        )
        if proc.returncode != 0:
            sys.stderr.write(proc.stdout + proc.stderr)
            return 1
        expected = ["mkdtemp=true", "glob=1", "copy=true", "tree=true",
                    "which_abs=true", "which_name=true",
                    "which_missing=true", "removed=true"]
        missing = [line for line in expected if line not in proc.stdout]
        if missing:
            sys.stderr.write(proc.stdout + proc.stderr)
            print(f"missing: {missing}", file=sys.stderr)
            return 1
        print("fs helpers test passed")
        return 0


if __name__ == "__main__":
    sys.exit(main())

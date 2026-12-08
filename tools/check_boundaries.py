#!/usr/bin/env python3
"""Check the runtime/interpreter/builtins dependency boundaries.

Two checks:

1. Source-level: runtime sources must not include evaluator/parser/CLI headers.
2. Link-level (when `nm` is available): symbols undefined in libskein_runtime
   must not be provided by libskein_interpreter or libskein_builtins.
"""

import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

RUNTIME_HEADERS = [
    "valuetype.h", "value_ops.h", "dict.h", "structtype.h", "symbol.h",
    "cycle.h", "serialization.h", "json.h", "format.h", "encoding.h",
    "unicode.h", "unicode_ident.h", "runtime_context.h", "runtime_state.h",
]

FORBIDDEN_RUNTIME_INCLUDES = {
    "eval.h", "eval_context.h", "eval_helpers.h", "ast.h", "parser.hpp",
    "package.h", "repl.h", "builtins.h", "diagnostics.h", "main.cpp",
}

RUNTIME_TARGETS = ("skein_runtime", "skein_platform", "skein_utf8proc")

# Module-layer policy: C++ native modules are foundation/runtime/protocol
# primitives; application and composition modules stay in Skein scripts.
BASE_SCRIPT_MODULES = {
    "arena", "array", "path", "lru", "dict_key", "ops", "traits", "graph",
    "fsm", "complex", "linalg", "config", "ipc",
}

APP_SCRIPT_MODULES = {
    "server", "route", "web", "auth", "metrics", "cache", "kv", "rpc",
    "nn", "llm",
}

SCRIPT_MODULES = BASE_SCRIPT_MODULES | APP_SCRIPT_MODULES

BASE_NATIVE_MODULES = {
    "utils", "type", "json", "crypto", "password", "encoding", "time",
    "unicode", "compress", "env", "sys", "process", "worker", "result",
    "generator", "console", "meta", "entry", "ref", "native", "module",
    "math", "task", "string", "fs", "io", "list", "dict", "bytes", "tuple",
    "pair", "fn", "iter", "thread", "tensor", "net", "http", "websocket",
    "error", "assert", "log", "struct", "enum", "regex", "random", "set",
    "deque", "heap", "ffi", "db", "tls",
}


def cmake_sources(cmake_text, target):
    match = re.search(
        rf"add_library\({re.escape(target)} STATIC(.*?)\n\)", cmake_text, re.S)
    if not match:
        return []
    sources = []
    for line in match.group(1).splitlines():
        line = line.strip()
        if line.endswith(".cpp"):
            sources.append(line)
    return sources


def scan_includes(path, errors):
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as exc:
        errors.append(f"cannot read {path}: {exc}")
        return
    for match in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', text, re.M):
        include = match.group(1)
        if include in FORBIDDEN_RUNTIME_INCLUDES:
            errors.append(f"{path}: runtime file includes {include}")


def nm_symbols(archive, defined, errors):
    if not archive.exists():
        return set()
    command = ["nm", "-C", "--defined-only" if defined else "-u", str(archive)]
    try:
        proc = subprocess.run(command, capture_output=True, text=True)
    except OSError as exc:
        errors.append(f"cannot run nm: {exc}")
        return set()
    if proc.returncode != 0:
        errors.append(f"nm failed for {archive}: {proc.stderr.strip()}")
        return set()
    symbols = set()
    for line in proc.stdout.splitlines():
        line = line.strip()
        if not line:
            continue
        parts = line.split(None, 2)
        if defined:
            if len(parts) == 3:
                symbols.add(parts[2])
        else:
            # "                 U symbol"
            if len(parts) >= 2 and parts[0] == "U":
                symbols.add(parts[1])
    return set(symbols)


def check_module_layers(source_dir, errors):
    manifest = source_dir / "lib" / "std" / "modules.skein"
    try:
        text = manifest.read_text(encoding="utf-8")
    except OSError as exc:
        errors.append(f"cannot read {manifest}: {exc}")
        return
    declared = {}
    pattern = re.compile(
        r"^\s*module\s+([A-Za-z0-9_]+)\s*=\s*(native|script)"
        r"(?:\s+if\s+[^;]+)?;",
        re.M,
    )
    for match in pattern.finditer(text):
        declared[match.group(1)] = match.group(2)
    if BASE_SCRIPT_MODULES & APP_SCRIPT_MODULES:
        errors.append("module layers: base and application script sets overlap")
    for name in sorted(SCRIPT_MODULES):
        kind = declared.get(name)
        if kind is None:
            errors.append(f"module layers: missing script module std.{name}")
        elif kind != "script":
            errors.append(
                f"module layers: std.{name} must be script, got {kind}")
    for name, kind in sorted(declared.items()):
        if kind == "native" and name not in BASE_NATIVE_MODULES:
            errors.append(
                f"module layers: unexpected native module std.{name}; "
                "application modules must stay in Skein script")
        elif kind == "script" and name not in SCRIPT_MODULES:
            errors.append(
                f"module layers: script module std.{name} is not classified; "
                "add it to BASE_SCRIPT_MODULES or APP_SCRIPT_MODULES")


def check_script_dependencies(source_dir, errors):
    for name in sorted(BASE_SCRIPT_MODULES):
        path = source_dir / "lib" / "std" / f"{name}.skein"
        try:
            text = path.read_text(encoding="utf-8")
        except OSError as exc:
            errors.append(f"cannot read {path}: {exc}")
            continue
        text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
        text = re.sub(r"//[^\n]*", "", text)
        imports = set(re.findall(
            r"^\s*import\s+std\.([A-Za-z0-9_]+)", text, re.M))
        imports |= set(re.findall(
            r"^\s*import\s+\{[^}]*\}\s+from\s+std\.([A-Za-z0-9_]+)",
            text, re.M))
        refs = set(re.findall(r"\bstd\.([a-z_][a-z0-9_]*)\b", text))
        for target in sorted((imports | refs) & APP_SCRIPT_MODULES):
            errors.append(
                f"{path}: base script must not depend on application "
                f"module std.{target}")


def check_link_boundary(build_dir, errors, warnings):
    if shutil.which("nm") is None:
        warnings.append("nm not found; skipping link-level boundary check")
        return
    runtime_archive = build_dir / "libskein_runtime.a"
    if not runtime_archive.exists():
        warnings.append("libskein_runtime.a not built; skipping link check")
        return

    runtime_defined = set()
    for target in RUNTIME_TARGETS:
        runtime_defined |= nm_symbols(build_dir / f"lib{target}.a", True, errors)
    runtime_undefined = nm_symbols(runtime_archive, False, errors)
    interp_defined = nm_symbols(
        build_dir / "libskein_interpreter.a", True, errors)
    builtins_defined = nm_symbols(
        build_dir / "libskein_builtins.a", True, errors)

    leaked = (runtime_undefined & (interp_defined | builtins_defined))
    leaked -= runtime_defined
    for symbol in sorted(leaked):
        errors.append(
            f"runtime depends on upper-layer symbol: {symbol}")

    interpreter_undefined = nm_symbols(
        build_dir / "libskein_interpreter.a", False, errors)
    if "call_builtin" in interpreter_undefined or any(
            name.startswith("call_builtin(") for name in interpreter_undefined):
        errors.append(
            "interpreter must call builtins through skein_context, not call_builtin")

    bytecode_archive = build_dir / "libskein_bytecode.a"
    if bytecode_archive.exists():
        bytecode_undefined = nm_symbols(bytecode_archive, False, errors)
        leaked = (bytecode_undefined & (interp_defined | builtins_defined))
        leaked -= runtime_defined
        for symbol in sorted(leaked):
            errors.append(
                f"skein_bytecode depends on upper-layer symbol: {symbol}")

    value_archive = build_dir / "libskein_value_runtime.a"
    value_defined = set()
    if value_archive.exists():
        value_defined = nm_symbols(value_archive, True, errors)
        value_undefined = nm_symbols(value_archive, False, errors)
        leaked = (value_undefined & (interp_defined | builtins_defined))
        leaked -= runtime_defined
        for symbol in sorted(leaked):
            errors.append(
                f"skein_value_runtime depends on upper-layer symbol: {symbol}")

    bytecode_defined = nm_symbols(
        build_dir / "libskein_bytecode.a", True, errors)
    vm_archive = build_dir / "libskein_vm.a"
    if vm_archive.exists():
        vm_undefined = nm_symbols(vm_archive, False, errors)
        leaked = (vm_undefined & (interp_defined | builtins_defined))
        leaked -= runtime_defined | value_defined | bytecode_defined
        for symbol in sorted(leaked):
            errors.append(
                f"skein_vm depends on upper-layer symbol: {symbol}")

    jit_archive = build_dir / "libskein_jit.a"
    if jit_archive.exists():
        jit_undefined = nm_symbols(jit_archive, False, errors)
        leaked = (jit_undefined & (interp_defined | builtins_defined))
        leaked -= runtime_defined | value_defined | bytecode_defined
        for symbol in sorted(leaked):
            errors.append(
                f"skein_jit depends on upper-layer symbol: {symbol}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", default=".")
    parser.add_argument("--build-dir", default="build")
    args = parser.parse_args()

    source_dir = Path(args.source_dir).resolve()
    build_dir = Path(args.build_dir).resolve()
    cmake = source_dir / "CMakeLists.txt"
    errors = []
    warnings = []

    try:
        cmake_text = cmake.read_text(encoding="utf-8")
    except OSError as exc:
        print(f"boundary check: cannot read {cmake}: {exc}", file=sys.stderr)
        return 1

    runtime_sources = cmake_sources(cmake_text, "skein_runtime")
    if not runtime_sources:
        errors.append("cannot find skein_runtime sources in CMakeLists.txt")
    for name in runtime_sources:
        scan_includes(source_dir / name, errors)
    runtime_dirs = (source_dir / "src/runtime", source_dir / "src/platform")
    for name in RUNTIME_HEADERS:
        path = next(
            (d / name for d in runtime_dirs if (d / name).exists()),
            runtime_dirs[0] / name,
        )
        if not path.exists():
            errors.append(f"missing runtime header: {name}")
            continue
        scan_includes(path, errors)

    vm_executor_files = [
        source_dir / "src" / "interpreter" / "vm.cpp",
        source_dir / "src" / "interpreter" / "vm_host.cpp",
    ]
    for vm_executor in vm_executor_files:
        if not vm_executor.exists():
            continue
        text = vm_executor.read_text(encoding="utf-8")
        for forbidden in ('#include "ast.h"', '#include "compiler.h"',
                          '#include "eval.h"', '#include "eval_internal.h"'):
            if forbidden in text:
                errors.append(
                    f"{vm_executor}: VM executor includes {forbidden}")

    value_runtime_files = [
        source_dir / "src" / "interpreter" / "value_runtime.cpp",
        source_dir / "src" / "interpreter" / "eval_context.cpp",
        source_dir / "src" / "interpreter" / "control_runtime.cpp",
        source_dir / "src" / "interpreter" / "vm_eval_runtime.cpp",
        source_dir / "src" / "interpreter" / "gc.cpp",
        source_dir / "src" / "interpreter" / "gc_roots.cpp",
        source_dir / "src" / "interpreter" / "diagnostics.cpp",
    ]
    for value_runtime in value_runtime_files:
        if not value_runtime.exists():
            continue
        text = value_runtime.read_text(encoding="utf-8")
        for forbidden in ('#include "ast.h"', '#include "compiler.h"',
                          '#include "eval.h"', '#include "eval_internal.h"'):
            if forbidden in text:
                errors.append(
                    f"{value_runtime}: value runtime includes {forbidden}")

    jit_files = list((source_dir / "src" / "jit").glob("*"))
    for jit_file in jit_files:
        if not jit_file.is_file():
            continue
        text = jit_file.read_text(encoding="utf-8")
        for forbidden in ('#include "ast.h"', '#include "compiler.h"',
                          '#include "eval.h"', '#include "eval_internal.h"'):
            if forbidden in text:
                errors.append(f"{jit_file}: JIT includes {forbidden}")

    # asmjit is an implementation detail of the optional JIT target.
    for source in (source_dir / "src").rglob("*"):
        if not source.is_file() or source.suffix not in (".h", ".hpp", ".cpp"):
            continue
        try:
            text = source.read_text(encoding="utf-8")
        except OSError:
            continue
        if "#include <asmjit" in text or '#include "asmjit' in text:
            if "src/jit" not in source.as_posix():
                errors.append(
                    f"{source}: asmjit include outside src/jit")

    check_module_layers(source_dir, errors)
    check_script_dependencies(source_dir, errors)
    check_link_boundary(build_dir, errors, warnings)

    for message in warnings:
        print(f"boundary check: warning: {message}", file=sys.stderr)
    if errors:
        for message in errors:
            print(f"boundary check: {message}", file=sys.stderr)
        return 1
    print("boundary check: runtime/interpreter/builtins boundaries and "
          "module layers OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())

from harness import check


def run_cases():
    check("power integer", "2 ** 10\n", stdout="= 1024")
    check("power float base", "2.0 ** 10\n", stdout="= 1024.0")
    check("power float exponent", "2 ** 10.0\n", stdout="= 1024.0")
    check("power negative exponent", "2 ** -1\n", stdout="= 0.5")
    check("power unary minus binding", "-2 ** 2\n", stdout="= -4")
    check("power right associative", "2 ** 3 ** 2\n", stdout="= 512")
    check("power precedence", "2 * 3 ** 2\n", stdout="= 18")
    check("power zero exponent", "0 ** 0\n", stdout="= 1")
    check("power zero negative exponent", "0 ** -1\n",
          stderr="division by zero")
    check("power negative base fractional exponent",
          "std.math.is_nan((-1) ** 0.5)\n", stdout="= true")

    check("ipow exact", "std.math.ipow(2, 10)\n", stdout="= 1024")
    check("ipow zero exponent", "std.math.ipow(0, 0)\n", stdout="= 1")
    check("ipow negative base", "std.math.ipow(-2, 3)\n", stdout="= -8")
    check("ipow negative exponent", "std.math.ipow(2, -1)\n",
          stderr="non-negative")
    check("ipow overflow", "std.math.ipow(2, 64)\n",
          stderr="integer overflow")
    check("ipow rejects float", "std.math.ipow(2.0, 3)\n", stderr="int")

    check("power assign int",
          "let a: int = 2;\n"
          "a **= 3;\n"
          "std.console.write_line(str(a));\n",
          stdout="8")
    check("power assign inferred becomes float",
          "let a = 2;\n"
          "a **= -1;\n"
          "std.console.write_line(str(a));\n",
          stdout="0.5")
    check("power assign float target",
          "let a = 2.0;\n"
          "a **= -1;\n"
          "std.console.write_line(str(a));\n",
          stdout="0.5")
    check("power assign int rejects negative exponent",
          "let a: int = 2;\n"
          "a **= -1;\n",
          stderr="non-negative")
    check("power assign int rejects float exponent",
          "let a: int = 2;\n"
          "a **= 0.5;\n",
          stderr="expected int, got float")
    check("power assign int overflow",
          "let a: int = 2;\n"
          "a **= 64;\n",
          stderr="integer overflow")
    check("power assign struct field",
          "struct P { x: int; }\n"
          "let p = P { x: 2 };\n"
          "p.x **= 3;\n"
          "std.console.write_line(str(p.x));\n",
          stdout="8")
    check("power assign int field rejects negative exponent",
          "struct P { x: int; }\n"
          "let p = P { x: 2 };\n"
          "p.x **= -1;\n",
          stderr="non-negative")
    check("power assign function slot",
          "func f() {\n"
          "  let a: int = 2;\n"
          "  a **= 3;\n"
          "  std.console.write_line(str(a));\n"
          "}\n"
          "f();\n",
          stdout="8")
    check("power assign function param",
          "func f(a: int) {\n"
          "  a **= 3;\n"
          "  std.console.write_line(str(a));\n"
          "}\n"
          "f(2);\n",
          stdout="8")
    check("power assign upvalue",
          "func outer() {\n"
          "  let a: int = 2;\n"
          "  func inner() {\n"
          "    a **= 3;\n"
          "    std.console.write_line(str(a));\n"
          "  }\n"
          "  inner();\n"
          "}\n"
          "outer();\n",
          stdout="8")
    check("power assign function slot rejects negative exponent",
          "func f() {\n"
          "  let a: int = 2;\n"
          "  a **= -1;\n"
          "}\n"
          "f();\n",
          stderr="non-negative")
    check("power assign function param rejects negative exponent",
          "func f(a: int) {\n"
          "  a **= -1;\n"
          "}\n"
          "f(2);\n",
          stderr="non-negative")
    check("power assign upvalue rejects negative exponent",
          "func outer() {\n"
          "  let a: int = 2;\n"
          "  func inner() { a **= -1; }\n"
          "  inner();\n"
          "}\n"
          "outer();\n",
          stderr="non-negative")

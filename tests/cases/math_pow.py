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

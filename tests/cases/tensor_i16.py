from harness import check


PREAMBLE = "import std;\nimport std.tensor;\n"


def run_cases():
    check(
        "tensor i16 dtype and values",
        PREAMBLE +
        'let t = std.tensor.from_list([1, -2, 32767, -32768], "i16");\n'
        "std.console.write_line(std.tensor.dtype(t));\n"
        "std.console.write_line(str(std.tensor.to_list(t)));\n"
        "std.console.write_line(str(std.tensor.get(t, 2)));\n",
        stdout_all=["i16", "[1, -2, 32767, -32768]", "32767"],
    )
    check(
        "tensor i16 alias",
        PREAMBLE +
        'let t = std.tensor.from_list([1, 2], "int16");\n'
        "std.console.write_line(std.tensor.dtype(t));\n",
        stdout="i16",
    )
    check(
        "tensor i16 arithmetic",
        PREAMBLE +
        'let a = std.tensor.from_list([[1, 2], [3, 4]], "i16");\n'
        'let b = std.tensor.from_list([[5, 6], [7, 8]], "i16");\n'
        "std.console.write_line(str(std.tensor.to_list(std.tensor.add(a, b))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.mul(a, b))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.matmul(a, b))));\n"
        "std.console.write_line(str(std.tensor.sum(a)));\n",
        stdout_all=["[6, 8, 10, 12]", "[5, 12, 21, 32]",
                    "[19, 22, 43, 50]", "10"],
    )
    check(
        "tensor i16 reductions and transforms",
        PREAMBLE +
        'let a = std.tensor.from_list([[1, -2], [3, -4]], "i16");\n'
        "std.console.write_line(str(std.tensor.to_list(std.tensor.abs(a))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.clamp(a, -2, 2))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.sort(a))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.sum_axis(a, 1))));\n"
        "std.console.write_line(str(std.tensor.to_list(std.tensor.pow(a, std.tensor.full([2, 2], 2, \"i16\")))));\n",
        stdout_all=["[1, 2, 3, 4]", "[1, -2, 2, -2]", "[-4, -2, 1, 3]",
                    "[-1, -1]", "[1, 4, 9, 16]"],
    )
    check(
        "tensor i16 astype and serialization",
        PREAMBLE +
        'let t = std.tensor.from_list([1, -2, 32767, -32768], "i16");\n'
        'let c = std.tensor.astype(t, "i32");\n'
        "std.console.write_line(std.tensor.dtype(c));\n"
        "std.console.write_line(str(std.tensor.to_list(c)));\n"
        "let restored = std.tensor.from_bytes(std.tensor.to_bytes(t));\n"
        "std.console.write_line(std.tensor.dtype(restored));\n"
        "std.console.write_line(str(std.tensor.to_list(restored)));\n",
        stdout_all=["i32", "[1, -2, 32767, -32768]",
                    "i16", "[1, -2, 32767, -32768]"],
    )
    check(
        "tensor i16 randint and take",
        PREAMBLE +
        'let r = std.tensor.randint([4], -5, 5, "i16");\n'
        "std.console.write_line(std.tensor.dtype(r));\n"
        'let idx = std.tensor.from_list([2, 0], "i16");\n'
        "std.console.write_line(str(std.tensor.to_list(std.tensor.take(r, idx))));\n",
        stdout_all=["i16"],
    )
    check(
        "tensor i16 value overflow",
        PREAMBLE + 'std.tensor.from_list([32768], "i16");\n',
        stderr="does not fit i16",
    )
    check(
        "tensor i16 set overflow",
        PREAMBLE +
        'let t = std.tensor.zeros([1], "i16");\n'
        "std.tensor.set(t, 0, 32768);\n",
        stderr="does not fit i16",
    )
    check(
        "tensor i16 arithmetic overflow",
        PREAMBLE +
        'let a = std.tensor.full([1], 32767, "i16");\n'
        'let b = std.tensor.full([1], 1, "i16");\n'
        "std.tensor.add(a, b);\n",
        stderr="does not fit i16",
    )

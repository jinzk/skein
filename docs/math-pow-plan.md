# `**` 运算符与 `std.math.ipow` 设计

状态：**已实现（v1）**。

## 目标

新增两个能力：

```text
std.math.ipow(base: int, exp: int) -> int
**  数值幂运算符
```

并保持 `std.math.pow` 现有浮点语义不变。

## 非目标

```text
不修改 std.math.pow 的返回类型
不新增 **=
不增加 tensor / complex / 自定义类型的 ** 重载
不把 NaN / Inf 全局改成 error
不引入 bigint
```

## 分层错误策略

Skein 采用“运算符严格、数学库 IEEE”的分层策略。

| 场景 | 行为 |
| --- | --- |
| `/` 零除 | runtime error |
| `%` 零模 | runtime error |
| `**` 的 `0 ** -1` | runtime error: division by zero |
| `std.math.ipow` 负指数 | runtime error |
| `std.math.ipow` 溢出 | runtime error: integer overflow |
| `std.math.sqrt(-1)` | nan |
| `std.math.log(0)` | nan |
| `std.math.fmod(x, 0)` | nan |
| `std.math.pow(0, -1)` | inf |
| 浮点溢出 | inf |
| 整数溢出 | error |
| `std.json.stringify(NaN / Inf)` | error |

原则：

```text
运算符对明确的零除、负指数、整数溢出报错
标量数学库保持 C / IEEE 浮点语义
序列化层拒绝不可表示值
```

## `std.math.ipow`

签名：

```text
std.math.ipow(base: int, exp: int) -> int
```

语义：

```text
exp >= 0  -> 精确整数幂
exp < 0   -> error
溢出       -> error
0 ** 0    -> 1
```

实现使用二进制快速幂和 `__int128` 中间结果；每次乘法和平方都检查是否落在
`long long` 范围内。

## `**` 运算符

### 优先级

```text
高于 * / %
高于一元负号
低于前缀 ++ / --
右结合
```

因此：

```text
2 * 3 ** 2   -> 2 * (3 ** 2) = 18
2 ** 3 ** 2  -> 2 ** (3 ** 2) = 512
-2 ** 2      -> -(2 ** 2) = -4
2 ** -1      -> 2 ** (-1) = 0.5
```

### 结果类型

```text
int, int 且 exp >= 0   -> int（ipow 路径）
其它                    -> float（IEEE pow 路径）
```

示例：

| 表达式 | 结果 | 类型 |
| --- | --- | --- |
| `2 ** 10` | `1024` | int |
| `2.0 ** 10` | `1024.0` | float |
| `2 ** 10.0` | `1024.0` | float |
| `2 ** -1` | `0.5` | float |
| `-2 ** 2` | `-4` | int |
| `0 ** -1` | error | - |
| `(-1) ** 0.5` | `nan` | float |

静态类型：

```text
**   -> num
ipow -> int
```

`**` 的静态类型是 `num`，因为指数是否非负在静态上不总是已知。

## 实现方式

### 词法

```text
tokens.l
  "**" -> SKEIN_TOK_POW
```

不新增 `**=`。

### 语法

```text
parser.y
  %token POW "**"
  %right POW
  exp: ... | exp POW exp
```

`POW` 的 precedence 放在 `UMINUS` 之后、`INC/DEC` 之前：

```text
%precedence UMINUS NOT BITNOT
%right POW
%right INC DEC
```

这样 `**` 高于一元负号，但低于前缀自增/自减、成员访问和调用。

### AST

`**` 在 parser 中降级为内部 builtin 调用：

```text
**  ->  B_pow_numeric
```

这样不需要新增 VM opcode、JIT 规则或序列化格式。

### Builtin

新增：

```text
B_math_ipow      公开 std.math.ipow
B_pow_numeric    内部 ** 实现
```

`B_pow_numeric`：

```text
两个 int 且 exp >= 0  -> ipow
其它                   -> std::pow
base == 0 && exp < 0  -> division by zero
```

`B_math_ipow`：

```text
只接受两个 int
exp < 0 -> error
溢出    -> error
```

### 类型检查

```text
B_math_ipow    -> int, int -> int
B_pow_numeric  -> num, num -> num
```

`**` 的静态结果类型是 `num`，不会承诺一定是 int。

## 涉及文件

```text
src/interpreter/tokens.l
src/interpreter/parser.y
src/runtime/builtin_ids.h
src/builtins/builtins.cpp
src/builtins/builtins_math.cpp
src/interpreter/std_namespace.cpp
src/interpreter/typecheck_builtins.cpp
docs/stdlib.md
SYNTAX.md
tests/cases/math_pow.py
tests/test_skein.py
README.md
docs/math-pow-plan.md
```

## 测试

覆盖：

```text
2 ** 10          -> 1024 int
2 ** 10.0        -> 1024.0 float
2 ** -1          -> 0.5
-2 ** 2          -> -4
2 ** 3 ** 2      -> 512
2 * 3 ** 2       -> 18
0 ** -1          -> division by zero
(-1) ** 0.5      -> nan
std.math.ipow    -> int 精确结果
ipow 负指数      -> error
ipow 溢出        -> error
ipow 非整数参数  -> error
```

测试同时跑 AST 和 VM；Windows 与 WSL 各跑一次。

## 兼容性

```text
** 之前是语法错误，因此新增不会破坏已有合法脚本
std.math.pow 不变
std.math.ipow 是新增 API
不增加 **=
NaN / Inf 策略不变
```

## 后续可选扩展

```text
**=         复合赋值
tensor **   逐元素幂
complex **  复数幂
** 重载     protocol / op_pow
```

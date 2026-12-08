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

## `**=` 复合赋值

```text
显式 int 目标 + 非负整数指数  -> 精确整数幂
显式 int 目标 + 负整数指数    -> runtime error
显式 int 目标 + float 指数    -> type error
float 目标                    -> IEEE float
推断绑定 / any                -> 按表达式规则，可变为 float
```

示例：

```skein
let a: int = 2;
a **= 3;        // 8

let b: int = 2;
b **= -1;       // error: exponent must be non-negative

let c = 2;
c **= -1;       // 0.5，c 变成 float

let d = 2.0;
d **= -1;       // 0.5
```

该规则与现有 `+=` 一致：

```text
显式类型标注锁定目标类型
未标注绑定可以由赋值表达式改变类型
```

实现上，`**=` 复用 compound assignment 的 lvalue 路径，并对 name / param /
slot / upvalue / struct field 的显式 int 目标检查负指数。

## 实现方式

### 词法

```text
tokens.l
  "**"  -> SKEIN_TOK_POW
  "**=" -> SKEIN_TOK_POW_ASSIGN
```

### 语法

```text
parser.y
  %token POW "**" POW_ASSIGN "**="
  %right POW
  exp: ... | exp POW exp
             | exp POW_ASSIGN exp  -> newcompound(..., 'P', ...)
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

`**=` 复用 compound assignment：

```text
target **= value  ->  compound_asgn(op='P')
```

`apply_binary_value('P')` 与 `B_pow_numeric` 共用同一套数值幂语义。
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
src/interpreter/ast.cpp
src/interpreter/compiler.cpp
src/interpreter/compiler_analysis.cpp
src/interpreter/typecheck.cpp
src/interpreter/typecheck_builtins.cpp
src/interpreter/eval_assign.cpp
src/interpreter/formatter.cpp
src/interpreter/value_runtime.cpp
src/interpreter/value_runtime.h
src/interpreter/vm_slots.cpp
src/runtime/builtin_ids.h
src/builtins/builtins.cpp
src/builtins/builtins_math.cpp
src/interpreter/std_namespace.cpp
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
显式 int **=    -> 整数幂
显式 int **= 负指数 -> error
显式 int **= float 指数 -> type error
推断绑定 **= 负指数 -> float
float **= 负指数 -> float
**= 溢出          -> integer overflow
struct field **=  -> 支持并检查显式 int 类型
```

测试同时跑 AST 和 VM；Windows 与 WSL 各跑一次。

## 兼容性

```text
** / **= 之前是语法错误，因此新增不会破坏已有合法脚本
std.math.pow 不变
std.math.ipow 是新增 API
NaN / Inf 策略不变
```

## 后续可选扩展

```text
tensor **   逐元素幂
complex **  复数幂
** 重载     protocol / op_pow
```

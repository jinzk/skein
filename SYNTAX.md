# Skein 语法参考

本文只描述当前实现支持的语言语法和基本语义。包查找、文件 API 等细节可结合 [教程](docs/tutorial.md) 和 [标准库指南](docs/stdlib.md) 阅读。

## 1. 词法

### 1.1 标识符

标识符首字符必须是 Unicode `XID_Start` 字符或下划线 `_`；后续字符必须是 Unicode `XID_Continue` 字符、下划线 `_` 或 ASCII 数字 `0-9`。

```text
let 变量 = 1;
let café = 2;
let λ = 3;
let foo变量 = 4;
```

- 标识符区分大小写；
- 当前使用 Unicode 16.0.0 的 `XID_Start` / `XID_Continue` 数据；
- 关键字和内置函数名仍只识别 ASCII；
- 源码默认按 UTF-8 读取；UTF-16/UTF-32 BOM 会自动转码，无 BOM 时可用 `--encoding NAME` 指定；转码后必须是合法 UTF-8；
- 标识符只使用源码中的字面 UTF-8 字符，不支持 `\u` / `\u{...}` 转义；
- 非 ASCII 标识符按 NFC 归一化（不做 NFKC），规范等价写法视为同一标识符；字符串可通过 `std.unicode.normalize` 显式归一化；
- 函数形参、变长参数名以及类型标注中的用户类型名使用与普通变量相同的标识符规则。

例如，`if` 是关键字，但 `if变量` 和全角的 `ｉｆ` 都是合法标识符；`😀`、`。` 等非 `XID` 字符不能出现在标识符开头。

### 1.2 关键字

```text
let const func yield defer
if else while do for
switch case default
struct impl proto
return break continue goto
null true false
```

`on` / `error` 不是全局保留字：它们只在 `do { ... } on error(e) { ... }` handler
位置作为 contextual keyword（保留 `%prec ON` 的绑定规则）；其他位置仍是普通
标识符，可声明为变量、字段名或类型名。日志宏使用规范路径
`std.log.log!(error, ...)`；`error!` 只有用户自定义宏时才会解析。

`as` 也不是全局保留字：它只在表达式之后（cast）、import 别名与模式绑定
（`case P as p`）位置作为 contextual keyword；其他位置可作为变量、字段或宏名。

`ref` 只在 `ref(x)` 转换、`ref Point { ... }` 字面量和 `ref T` 类型前缀位置作为
contextual keyword；其他位置可作为变量、字段或宏名。

`weak` 只在 `weak T` 类型前缀位置作为 contextual keyword；其他位置可作为变量、
字段或宏名。

`is` 只在 `expr is T` 与 `case is T` 类型测试位置作为 contextual keyword；其他
位置可作为变量、字段、类型名或宏名。函数类型签名仍不允许出现在 `is` 右侧。

`def` 已不再使用，匿名/命名函数统一使用 `func`。

等待 task 使用内置宏 `std.task.wait!`（`std.task.wait!(t)` 或 `std.task.wait! t`，
展开为 `t.wait()`）；裸 `wait` 只是普通标识符。`launch`、`await` 仍是表达式起始
contextual keyword，不是全局保留字：`launch f()` 启动 task，`await f()` 等价
`std.task.wait!(launch f())`。详见任务章节。

`do` 既用于 `do { ... }` 块表达式，也用于 `do { ... } while (...)` 循环；`@` 后跟标识符仍是装饰器。

协议类型声明关键字为 `proto`，属于全局保留字（`proto Drawable`）；`protocol`
不再是关键字。泛型约束列表里的 `proto` 与 `type` 一样是 contextual 标记，只在
`[V proto Drawable]` 这类位置生效。`std.meta.type_info` 等反射结果的 kind 字符串
为 `"proto"`。

`std` 是语言级默认根绑定，无需 `import std;` 即可使用；显式 `import std;` 仍然
合法且幂等。默认只提供 `std` 这个根名字，不等于 `import std.*`：不会把
`std.list` / `std.math` / `std.type` 等模块或其中的函数展开到全局，具体功能一律
通过 `std.*` 访问。这样新增标准库 API 不会隐式改变已有脚本的全局空间。
默认裸值是语言级固定白名单，目前只有 `list` / `dict` / `tuple` / `pair` /
`input` / `print` / `println`；新增 std 函数不扩大这份白名单。`len` / `iter!`
已完全移除，`range` 与类型内省使用规范路径 `std.utils.range`、
`std.type.kind_of` / `std.type.name` / `std.type.package_name` /
`std.type.module_name` / `std.type.source`。
容器长度用 `x.length()` 或 `std.list.length(x)` 等规范路径，迭代器用
`x.iter()` 或 `std.iter.*`；`deque` / `heap` / `set` 保留 `size()` 与
`std.*.size` 兼容别名。tuple / pair 也支持 `(t).length()` / `std.*.length(t)`
与 `(t).iter()` / `std.*.iter(t)`。
裸 `list(x)` / `dict(x)` / `tuple(x)` 等价于 `std.list.new(x)` /
`std.dict.new(x)` / `std.tuple.new(x)`；`pair(a, b)` / `pair([a, b])` 等价于
`std.pair.new(...)`，要求恰好两个元素；
类型注解里的 `list[T]` / `dict[K, V]` 始终按独立的类型命名空间解析。
`int` / `float` / `bool` / `str` / `char` / `byte`
目前仍由类型命名空间处理。`str` 在类型位置是 `string` 的短别名，两者是同一个
类型；规范类型名与诊断、反射输出统一为 `string`。值位置只有转换函数 `str(x)`，
`string` 不是值。

抛出、恢复与传播错误使用内置宏 `std.error.fail!` / `std.error.recover!` /
`std.error.pass!`；裸 `fail` / `recover` / `pass` 只是普通标识符。
`on` / `error` 已按 handler-scoped contextual 处理：
`std.log.log!(error, ...)` 是日志宏的规范路径，`: error` 走类型命名空间，`.error` 是普通字段。
`postfix` 只在紧接 `macro` 时作为宏声明修饰符；其他位置仍是普通标识符，
例如 `let postfix = 1;`。相关规则见本文“宏”章节。


### 1.3 注释

```text
// 单行注释
/* 块注释，可以跨行 */
```

`//` 注释到行尾结束；`/* ... */` 注释可以跨行、不嵌套，内部换行不作为语句分隔。`skein fmt` 会把 `//` 固定在行尾，让 `/*` 另起一行，并让 `*/` 后若有内容也另起一行。

### 1.4 空白和换行

- 空格、Tab、CR 会被忽略；
- 在 `()`、`[]`、`{}` 内部，换行会被忽略，因此可以多行书写表达式和字面量；
- 提倡紧凑 K&R 风格：`{` 跟头部同行。唯一强制要求是省略括号的控制头（`if cond`、`while cond`、`for x in xs`）的 `{` 必须与头部在同一行（见 5.3）；进入 `{}` 之后可以自由换行；
- 在括号外的换行通常表示语句结束；
- 有 `> ` 提示符的交互模式（终端或 `skein -i`）中，头部之后遇到换行就结束当前语句，**不会**等待下一行的 `{`；例如 `if (true)` 单独一行会报错，下一行才写 `{ ... }` 会被当成新的作用域块。没有提示符时（脚本文件、管道输入）会吞掉这个换行，允许 `{` 写在下一行；
- 同级语句可以用分号分隔；
- 脚本第一行的 `#!` shebang 会被跳过；
- 文件开头会按 BOM 识别 UTF-8 / UTF-16 / UTF-32 并转成 UTF-8；
- 没有 BOM 时默认 UTF-8，也可以用 `--encoding NAME` 显式指定其它编码。

## 2. 字面量

### 2.1 整数

```text
123
0
-42
0xff
0XFF
0b1010
0o17
1_000_000
0xFF_FF
```

整数是 64 位有符号整数。十进制整数字面量超出 `int64` 范围时会按浮点数解析；`0x` / `0b` / `0o` 字面量超出 `int64` 范围会报词法错误。

进制前缀大小写均可：`0x` / `0X`（十六进制）、`0b` / `0B`（二进制）、`0o` / `0O`（八进制）。十六进制数字也支持大小写。

数字之间可以用 `_` 分隔，例如 `1_000_000`、`0b1010_0101`。下划线只能出现在两个数字之间，不能连续、不能出现在末尾，也不能紧跟在进制前缀、小数点或指数符号之后。

### 2.2 浮点数

```text
1.0
1.
.5
1e3
1E+3
1.5e-2
1_000.5_5
1.5e1_0
```

浮点字面量支持小数和科学计数法；指数部分可带 `+` / `-` 符号。小数部分和指数部分同样可以用 `_` 分隔数字，规则与整数一致。

### 2.3 字符串

```text
"hello"
"line\nnext"
"tab\there"
```

支持的转义：

```text
\n
\t
\r
\\
\"
\'
```

字符串按 UTF-8 解释，内部不能包含 NUL 字节。二进制数据请使用 `bytes`。

### 2.4 字符

```text
'a'
'你'
'\n'
'\u0041'
'\u{1F600}'
```

`char` 表示一个 Unicode 标量值。

规则：

- 字符字面量使用**单引号**；
- 支持 `\n`、`\t`、`\r`、`\\`、`\'`、`\"`、`\0`、`\uXXXX`、`\u{...}`；
- 必须恰好包含一个字符；
- 空字符、多个字符、代理区 `D800..DFFF`、超过 `0x10FFFF` 都会报错；
- `(char).length()` 为 `1`；
- 字符串下标和 `for ... in` 字符串返回 `char`；
- `char` 可以与 `string` 拼接，例如 `'a' + "bc"`；
- `int(char)` 得到码点，`str(char)` 得到单字符字符串，`char(int)` / `char(string)` 构造字符；
- `std.bytes.from_char(c)` 得到 UTF-8 字节，`std.bytes.to_char(b)` / `char(b)` 从恰好一个 UTF-8 字符还原；
- JSON 编码为单字符字符串。

### 2.5 字节值 byte

```text
byte(0)
byte(65)
byte(255)
```

`byte` 表示一个 `0..255` 的字节值，没有字面量，使用 `byte(int)` 构造。

规则：

- `int(byte)` 取回 `0..255`；
- `byte(int)` 超出范围报错；
- `byte` 可以作 dict key、`switch` 值；
- JSON 编码为整数；
- `bytes[i]` / `std.bytes.get` 仍返回 `int`，需要时用 `byte(int)` 转换。

### 2.6 null

```text
null
```

`null` 是正常值，不等于“错误”。没有 `return` 的函数和 `print` / `println` 返回 `null`。

### 2.7 列表

```text
[]
[1, 2, 3]
[1, [2, 3], "x"]
```

列表字面量允许尾随逗号。函数参数和调用参数也允许尾随逗号；字典字面量不允许。
`std.list.new()` 返回空列表，`std.list.new(x)` 从任意可迭代对象复制元素；
裸 `list()` / `list(x)` 是默认绑定，等价于 `std.list.new()` / `std.list.new(x)`。

### 2.8 字典

```text
{"x": 1, "y": 2}
{1: "one", 2: "two"}
```

空字典可以直接使用 `{}`，也可以使用 `dict()` / `std.dict.new()`；单参数形式
`dict(x)` / `std.dict.new(x)` 从 dict 或 pair 序列构造：

```text
{}
dict()
std.dict.new()
dict({"a": 1})
std.dict.new([["a", 1]])
```

`{}` 在表达式/值位置表示空字典；在控制流、函数体或 `->` 后的块体位置表示空代码块：

```text
let d = {};      // 空字典
if (x) {}        // 空代码块
func f() {}      // 空函数体
while (x) {}     // 空循环体
let g = () -> {}; // 空 lambda 块体，返回 null
```

需要显式的空代码块时也可以写 `{ ; }`。空字典可以跨行书写，也可以包含注释：

```text
let d = {
  // empty dict
};
```

字典 key 只允许：

```text
int / float / bool / string / char / byte / bytes / null
```

`NaN`、`list`、`dict`、`struct`、`enum`、`function` 等不能作为 key，会报错；整数值 float 与同值 int 视为同一个 key，`-0.0` 规范化为 `0.0`。

- key 按值相等比较；
- 字典保持插入顺序；
- 删除后重新插入同一个 key 会排到末尾；
- 大字典内部使用哈希索引，但遍历、`keys`、`values`、`items`、`print`、JSON 始终按插入顺序。

### 2.9 bytes

`bytes` 没有字面量，通过内置函数创建：

```text
import std;
std.bytes.from_string("abc")
std.bytes.from_hex("00ff10")
std.fs.read_bytes("data.bin")
```

`bytes` 可以包含任意字节，包括 `0x00`。

### 2.10 函数值

命名函数和匿名函数都是一等值：

```text
func add(a, b) { return a + b; }
let double = func(x) { return x * 2; };
```

## 3. 类型和真值

当前类型：

```text
int
float
bool
string
bytes
list
dict
struct
method
function
builtin
userdata
result
null
```

布尔字面量：

```text
true
false
```

真值规则：

- 假：`null`、`false`、`0`、`0.0`、空字符串、空 bytes、空列表、空字典；
- 真：其他值，包括 `true`、struct、方法值、函数、内置函数和 userdata（例如文件句柄）。

`bool(x)` 按真值规则转换为 `true` / `false`。`str(true)` 得到 `"true"`，`int(true)` 得到 `1`，`float(false)` 得到 `0.0`。类型标注中 `str` 与 `string` 等价（`let a: str = "x"` 和 `let b: string = a` 可以互相赋值），但只有 `str(x)` 是转换函数。

## 4. 表达式

### 4.1 算术

```text
1 + 2
3 - 4
5 * 6
7 / 2
7 % 2
```

规则：

- `int` 与 `float` 混合运算提升为 `float`；
- 整数除法向零截断；
- 整数取模结果符号随被除数；
- 浮点取模使用 `fmod` 语义；
- 除零和模零会报运行时错误；
- `+` 支持字符串拼接和列表拼接；
- 静态已知的用户 struct/enum 可以通过 `op_add` / `op_sub` / `op_mul` /
  `op_div` / `op_mod` 重载对应运算符；表达式在类型检查期改写为普通方法调用，
  内置类型不受影响。

```text
struct Counter {
  value: int;
  func op_add(self, rhs: Counter): Counter {
    return Counter { value: self.value + rhs.value };
  }
}

let c = Counter { value: 1 } + Counter { value: 2 };
```

### 4.2 比较

```text
a == b
a != b
a <> b
a < b
a <= b
a > b
a >= b
```

- `==` / `!=` 支持所有类型；
- 大小比较只支持数值之间或字符串之间；
- 所有比较运算返回 `bool`；
- `<>` 是 `!=` 的别名；
- 静态已知的用户 struct/enum 可以通过 `op_eq` 重载 `==` / `!=`，通过
  `op_cmp` 的符号重载 `<` / `<=` / `>` / `>=`；表达式在类型检查期改写为
  普通方法调用或与其返回值的比较，内置类型不受影响；
- 比较运算符不能连续使用，例如 `a < b < c` 是语法错误。

```text
struct Counter {
  value: int;

  func op_eq(self, rhs: Counter): bool {
    return self.value == rhs.value;
  }
  func op_cmp(self, rhs: Counter): int {
    return self.value - rhs.value;
  }
}

let a = Counter { value: 1 };
let b = Counter { value: 2 };
a == b    // false
a < b     // true
```

`op_eq` 必须返回 `bool`，`op_cmp` 必须返回 `int`（负数 / 0 / 正数）。
`std.list.sort` / `std.list.sort_desc` 和 `std.math.min` / `std.math.max` 在全部
参数为 Comparable 用户值时也会调用 `op_cmp`。自定义相等不改变 dict/set key 判定、
`list.contains` 或模式匹配；这些路径仍使用各自的既有相等逻辑。

### 4.3 逻辑运算

```text
a && b
a || b
!a
```

- `&&` / `||` / `!` 返回 `bool`，并短路求值；
- 真值规则见上一节。

### 4.4 位运算

```text
a & b
a | b
a ^ b
~a
a << b
a >> b
```

- 只支持整数；
- 移位次数必须在 `0..63`；
- 按 64 位整数处理。

### 4.5 三元表达式

```text
condition ? when_true : when_false
```

示例：

```text
x > 0 ? "positive" : "non-positive"

1 ? 2 : 3                 // 2
0 ? 2 : 3                 // 3
0 ? 1/0 : 5               // 5，未选中的分支不会求值
```

- 条件按真值规则判断；
- 只求值被选中的分支；
- `? :` 是右结合，可以嵌套：

```text
a ? b : c ? d : e
// 等价于 a ? b : (c ? d : e)
```

- 优先级低于 `||`，高于赋值。

### 4.6 索引和字段

```text
a[0]
d["key"]
obj.field
a[0][1]
d["x"].field
obj?.field
```

- list 下标必须是整数；
- string 下标按 UTF-8 码点计数，返回 `char`，字符串索引不能赋值；
- dict 键按值相等判断；
- bytes 下标是字节下标，返回 `0..255`，索引赋值接受 `0..255`；
- 字段访问用于 struct 字段、enum 变体和 `std`/包命名空间；普通 dict 的键必须用下标；
- `?.` 是可选字段访问，左侧为 `null` 时整个表达式为 `null`，详见 5.12.3。

切片使用 Python 风格的 `start:stop:step`：

```text
a[1:4]        // 从下标 1 到 3，不含 4
a[:3]         // 从开头到下标 2
a[2:]         // 从下标 2 到末尾
a[:]          // 完整副本
a[-2:]        // 最后两个元素
a[::2]        // 每隔一个取一个
a[::-1]       // 反向
a[4:0:-2]     // 反向且步长为 -2
```

- 支持 list、string 和 bytes，结果类型与输入相同；
- list 按元素、string 按 UTF-8 码点、bytes 按字节切片；
- `stop` 不包含在结果中；`step` 省略时为 `1`，不能为 `0`；
- 边界和 step 必须是整数；边界可以省略，负数下标从末尾计数；
- 越界下标会被截断到合法范围，不会报错；
- 切片表达式返回新值，不修改原值；暂不支持切片赋值；
- 省略 `stop` 时可直接写 `a[start::step]`，例如 `a[i::j]`、`a[2::2]`。

```text
import std;
let xs = [0, 1, 2, 3, 4];
xs[1:4]       // [1, 2, 3]
xs[::-1]      // [4, 3, 2, 1, 0]
"你好世界"[1:3] // "好世"
std.bytes.from_string("abcd")[1:3] // 两个字节 "bc"
```

### 4.7 函数调用

```text
f()
f(1, 2)
f(1, 2,)
obj["fn"](3)
```

函数调用参数从左到右求值。

管道 `|>` 把左侧值插入右侧调用的第一个参数：

```text
xs |> f          // f(xs)
xs |> f(a)       // f(xs, a)
```

- 右侧不是调用：等价于 `f(xs)`；
- 右侧是调用：等价于 `f(xs, ...)`；
- 左结合，适合 `std.list` / `std.iter` 等主体在第一个参数的 API；
- 需要把左值应用到右侧调用的返回值时，直接写 `(f(a))(xs)`；`|>` 只负责插入第一个参数。

调用参数中的 `$` 是占位符，`$1`–`$9` 是显式编号占位符：

```text
add($, 2)       // x -> add(x, 2)
f($, $, 3)      // (a, b) -> f(a, b, 3)
add($1, $1)     // x -> add(x, x)
f($2, $1)       // (a, b) -> f(b, a)
```

- `$` 只在调用参数位置生效；每个裸 `$` 生成一个参数，按从左到右的顺序填充；
- `$1`–`$9` 引用生成函数的第 n 个参数，可重复（`add($1, $1)`）或换序（`f($2, $1)`）；
- 同一调用里的编号必须连续覆盖 `1..N`，不允许跳号：`f($3)`、`f($1, $3)` 都是语法错误；
- 裸 `$` 和 `$n` 不能混用；`$0`、`$10`、`${n}` 均不支持；
- 多占位符返回多参数函数，不是自动柯里化；
- 非占位参数在被调用时求值；
- 嵌套调用的占位符绑定到最近的调用；
- `_` 仍然是 REPL 的上一次结果别名。

参数表达式中出现的 `return` / `break` / `continue` 会向外传播，当前函数调用不会执行：

```text
func f(x) { return x; }
func g() {
  let r = f(match (1) { case 1 => { return 10; } default => 0; });
  return 99;
}
g()    // 10
```

### 4.8 匿名函数

```text
let add = func(a, b) { return a + b; };
let inc = func(x) -> x + 1;

(func(x) { return x + 1; })(41)
(func(x) -> x + 1)(41)
```

也可以使用 `->` 简写，函数体可以是单个表达式，也可以是 `{ ... }` 块：

```text
let inc = x -> x + 1;
let inc2 = (x) -> x + 1;
let add = (a, b) -> a + b;
let zero = () -> 7;

let multiply_add = (a, b) -> do {
  let product = a * b;
  product + 1;
};

let brace_add = (a, b) -> {
  let sum = a + b;
  sum;
};
```

- `-> { ... }` 是 lambda 的函数体（裸 `{ ... }`），值为最后一个表达式的值；运行时等价于 `-> do { ... }`，但 lambda 体推荐直接写 `-> { ... }`，因为 `-> do { ... }` 仍触发 `return` 警告；
- 在 `-> { ... }` 块内写 `return` 会从该 lambda 返回，这是正常写法，与 `func` 一致；块的最后一个表达式也可以作为返回值；
- `->` 后也可以跟普通表达式；要返回 dict 作为 lambda 表达式体时用 `({...})`，因为 `->` 后第一个 `{` 固定按块处理；
- 单参数可以写 `x -> ...` 或 `(x) -> ...`，多参数使用 `(a, b) -> ...`，零参数使用 `() -> ...`；
- `(x)` 在普通表达式里仍然是分组，不是单元素 tuple；只有后随 `->` 时才按单参数 lambda 处理；
- `->` 的优先级最低，函数体延伸到表达式末尾。

命名函数和 `func` 匿名函数的参数可以直接解构：

```text
func sum([a, b]) { return a + b; }
func pair({x, y}) { return x * y; }
func tuple_pair((a, b)) { return a + b; }
struct P { x: int; y: int; }
func point(P {x, y}) { return x + y; }
func first([head, ...tail]) { return head; }
```

解构参数占一个参数位置；支持 list、dict、struct、enum 变体和 tuple 模式。解构失败会报
`function parameter does not match its pattern`。

- `[a, b]` 是序列模式，接受 list、pair 和 tuple；
- `(a, b)` 是 tuple 模式，只接受 pair/tuple；
- 无类型标注的 tuple 参数会推导为 `pair[any, any]` / `tuple[any, ...]`，
  调用时传 list 会被拒绝。

匿名函数体使用 `{ ... }` 语句列表，支持多语句和显式 `return`。

单表达式可以使用 `->` 简写，表达式结果就是返回值；多语句也可以写成 `-> { ... }`，块的最后一个表达式是返回值：

```text
import std;
std.list.map([1, 2, 3], func(x) -> x * 2)
std.list.filter([1, 2, 3], func(x) -> x % 2 == 1)

let normalize = (x) -> {
  let y = x * 2;
  y + 1;
};
```

- `->` 的优先级最低，`func(x) -> x * 2 + 1` 的函数体是 `x * 2 + 1`；
- 匿名表达式函数不需要分号；
- `-> { ... }` 内的 `return` 退出该 lambda；普通多语句函数仍可使用 `{ ... }` 和显式 `return`。

### 4.9 赋值

```text
x = 1
a[0] = 2
d["key"] = 3
obj.field = 4
```

赋值是右结合表达式：

```text
a = b = 1
```

复合赋值：

```text
x += 1
x -= 1
x *= 2
x /= 2
x %= 2
x &= mask
x |= mask
x ^= mask
x <<= 1
x >>= 1
```

规则：

- 目标和普通赋值一样必须是可赋值位置；
- `a[i] += 1` 的下标表达式只求值一次；
- 字符串和 list 支持 `+=`；
- 复合赋值也遵守变量和字段的类型约束；
- 静态检查按运算符推导结果类型；例如 `int += float` 的结果是 float，会因目标类型为 int 而报错；
- `const` 变量不能复合赋值。

不能给字面量或表达式结果赋值。

`const` 绑定不能重新赋值：

```text
const x = 1;
x = 2;              // cannot assign to constant x
```

`const` 只约束绑定，容器内容仍可修改：

```text
const a = [1, 2];
a[0] = 9;           // 允许
```

### 4.10 自增和自减

```text
x++
++x
x--
--x
```

示例：

```text
let i = 0;
i++               // 返回 0，i 变为 1
++i               // 返回 2，i 变为 2
i--               // 返回 2，i 变为 1
--i               // 返回 0，i 变为 0
```

规则：

- 后缀 `x++` / `x--` 返回修改前的值；前缀 `++x` / `--x` 返回修改后的值；
- 只支持 `int` 和 `float`；
- 目标必须是可赋值的位置：变量、list/dict/bytes 下标或字段；
- 下标表达式只求值一次，例如 `a[i++]++` 中的 `i++` 只执行一次；
- `const` 变量不能自增/自减；`const` 容器中的元素可以；
- 整数溢出、bytes 超出 `0..255`、dict 键不存在会报运行时错误。

```text
import std;
let a = [1, 2];
a[0]++;

let d = {"n": 1};
d["n"]++;

let b = std.bytes.from_hex("00ff");
b[1]--;
```

### 4.11 运行时类型

```text
import std;
std.type.kind_of(x)
std.type.name(x)
std.type.package_name(x)
std.type.module_name(x)
std.type.source(x)
x is Type
```

- `std.type.kind_of(x)` 返回粗略运行时类别；
- `std.type.name(x)` 返回具体类型名；
- `std.type.package_name(x)` 返回逻辑包名：入口为 `main`，包内类型为包名；
- `std.type.module_name(x)` 返回 Module 容器名；普通包和入口为空字符串；
- `std.type.source(x)` 返回调试用源文件路径；普通值返回空字符串；
- `is` 用类型名判断运行时值是否匹配。

`kind_of` 返回值：

```text
int float bool string bytes list dict deque heap set
function builtin userdata struct null
```

示例：

```text
import std;
for (let value in values) {
  switch (std.type.kind_of(value)) {
    case "int" => std.console.write("int");
    case "string" => std.console.write("string");
    case "struct" => std.console.write("struct: " + std.type.name(value));
    default => std.console.write(std.type.kind_of(value));
  }
}
```

结构体：

```text
import std;
struct Point { x: int; }

let p = Point { x: 1 };

std.type.kind_of(p)        // "struct"
std.type.name(p)      // "Point"
std.type.package_name(p)   // "main" 或包名，例如 "aa.bb"
std.type.module_name(p) // Module 容器名；普通包为空
std.type.source(p)    // 调试用源文件路径

p is Point        // true
p is int          // false
```

proto：

```text
import std;
proto Drawable {
  func draw(self);
}

struct Point {
  x: int;
  func draw(self) {
    std.console.write("point");
  }
}

p is Drawable     // true，Point 有签名匹配的 draw
```

proto 默认方法：

```text
import std;
proto Drawable {
  func draw(self) { std.console.write("default"); }
  func area(self);
}

struct Point {
  x: int;
  func area(self) { return 1; }
  // draw 使用 proto 默认实现
}
```

- proto 方法可以写签名或默认方法体；类型自带的同名 inline 方法或 `impl Type`
  追加的同名方法覆盖默认实现；
- 没有默认体的纯签名方法必须由 inline 方法或 `impl Type` 方法匹配，否则不满足
  proto；
- 多个 proto 提供同名默认方法而类型没有自己的实现时报冲突，需要在 `struct`
  中直接实现，或在 `impl Type` 中显式实现。

proto 是结构式契约：方法名、参数个数、参数类型、`self` 接收者和返回类型都匹配即满足，不需要 `impl Proto for Type` 声明。`trait`、`impl Proto for Type`、`export proto`、`struct Name with Proto` / `enum Name with Proto` 简写均已移除，没有兼容别名；`with` 仍是普通标识符。

未标注类型的方法调用按值的运行时能力查找：值上有同名方法即可调用，不要求事先写 proto 标注。proto 标注和 `is Proto` 则按上述签名规则做结构式检查。

`is` 只接受类型名或 proto 名作为右操作数，并做结构式运行时检查；不接受任意表达式。类型名按包解析，因此同名结构体不会混淆。

### 4.12 运算优先级

从低到高：

```text
->
= += -= *= /= %= &= |= ^= <<= >>=
? :
||
&&
|
^
&
比较运算
is
<< >>
+ -
* / %
|>
一元 - ! ~
前缀 ++ --
索引/字段/调用
后缀 ++ --
```

### 4.13 内置宏调用

第一批宏是内置 AST 语法糖，调用形式：

```text
name!(expr, ...)
name! { statements }
name!(expr, ...) { statements }
```

`!` 紧跟宏名；括号内只能是表达式参数，`{}` 中最多一个尾部 block。
宏名本身不是一等值，不能赋值或传入函数；宏调用在展开后是普通表达式，
可用于赋值等表达式位置。用户自定义 `macro` 声明已支持：同文件声明先于使用，
跨包用 `export macro` / `import {name!} from pkg;`，规则见本文“宏”章节。

用户宏可以声明为前缀调用或后缀调用：

```text
macro name(params) { ... }
export macro name(params) { ... }

postfix macro name(params) { ... }
export postfix macro name(params) { ... }

name!(args) { ... }              // 前缀调用
expr name!(args) { ... }         // 后缀调用，expr 是隐式接收者
```

后缀宏按 `PRIMARY` 优先级绑定，可以连续书写 `expr a!() b!()`。后缀调用的接收者
在模板中用 `#recv` 引用；它是 `expr` 片段，不参与 `#1` / `#2` 的编号，且显式
参数 `recv` 被保留。前缀宏不能写成后缀调用，后缀宏也不能省略接收者，两种情况
都会在展开时报错。内置宏中只有 `catch!` 是后缀宏。

用户宏定义模板用 `#name` 引用片段；调用点的尾部 block 用 `#N` 按位置引用实参。
`#N` 从 1 开始，只计括号内实参，没有 1–9 上限；尾部 block 自身不占编号。
后缀接收者 `#recv` 也不占用编号。
它只在用户宏的尾部 block 内合法，不是普通名字绑定，因此不会遮蔽同名变量。
`expr...` 的每个展开值各占一个位置；嵌套宏的 block 中 `#N` 绑定最近的宏调用。
`ident` 片段可用 `#n ## suffix` 或 `#n ## #m` 拼接标识符，结果按调用点名字处理；
`#(n)` 把 `ident` 片段转为普通字符串。`ident[a, b]` 给标识符片段声明调用点白名单，
在实参绑定时检查；受约束片段仍可拼接和字符串化。`expr[lvalue]`、`expr[const]`、
`expr[literal]` 分别要求实参是左值、常量表达式或字面量；`type[A, B]` 把类型实参限制在
列出的类型名内。这些约束都在宏展开前检查，不属于 `union` 类型。

首批宏：

```text
import std;
std.assert.that!(condition[, message])
std.assert.schema!(value, spec)

std.log.log!(level, message[, fields])
std.log.log_to!(logger, level, message[, fields])

capture! { statements }

try! { statements } catch!(e) { statements }
```

日志宏的 `level` 是 `ident[trace, debug, info, warn, error]` 片段，写裸标识符并在
实参绑定时校验白名单；用户宏可用同样的 `ident[a, b]` 写法。宏先检查
`enabled(level)`，级别关闭时 `message` / `fields` 不求值。
`capture! { ... }` 展开成 `std.result.capture(func() { ... })`，是 result-valued
捕获路径。`try! { ... } catch!(e) { ... }` 是默认宏别名加内置后缀展开：`try!` 提供
受保护的块表达式，`catch!` 展开成 `(#recv) on error(e) { ... }`。`try!` 不把错误
包装成 `result`，成功值直接就是块表达式的值。两者也有规范路径
`std.error.try!` / `std.error.catch!`，可显式写出。

宏在 typecheck 前展开成普通 AST，不提供类型内省、编译期执行、递归展开或专用
opcode。用户宏另有受限 `type` 片段，把调用点的类型放进类型位置；简单类型名可裸写，
复合类型（如 `list[int]`、`(int) -> int`）用 `type(...)` 包装，`type[A, B]`
可以在实参绑定阶段限制允许的类型名；
详细规则见本文“宏”章节。

调用简写 `name!`（零参数）和 `name! x`（单个 `NAME` 参数）已实现；列表、字典、
表达式、嵌套宏和成员链仍写括号。控制流宏 `fail!` / `recover!` / `pass!` 与任务宏
`wait!`（规范路径 `std.task.wait!`，展开为 `#expr.wait()`）已实现，见本文“宏”章节。

保留的默认宏绑定有 `capture!` / `fail!` / `recover!` / `pass!` / `wait!` /
`try!` / `catch!`；它们是解析期便利别名，规范路径为 `std.result.capture!`、
`std.error.*!`、`std.task.wait!`。`iter!` 已移除，迭代使用 `x.iter()` 或
`std.iter.*`；日志宏没有裸名别名，必须写 `std.log.*!`。规范路径始终可以显式调用，
包括后缀形式 `expr std.error.catch!(e) { ... }`；用户宏只遮蔽裸名。
用户宏可用 `export macro name(params) { ... }` 或
`export postfix macro name(params) { ... }` 导出，再用
`import {name! [as alias]} from pkg;` 跨包导入；宏导入在解析期绑定，只读取导出
模板、不执行包代码，且与值/类型选择项互不冲突。

## 5. 语句

### 5.1 表达式语句

是否强制分号取决于**是否指定了脚本文件**，而不是是否显示 `> ` 提示符：

```text
1 + 2;   // skein script.skein
1 + 2    // 管道输入或 REPL（无脚本文件）
```

- 运行脚本文件（`skein script.skein`）是非交互模式，顶层普通表达式必须写结尾 `;`。
- 没有脚本文件时按交互顶层处理，包括无提示符的管道输入和 `skein -i` 的提示符 REPL：普通表达式、赋值和自增可以省略结尾分号；`let` / `const`（含解构）、`import` / `include`、`defer`、`return` / `break` / `continue` / `goto` 必须写分号；`if` / `while` / `for` / `switch` / `func` / `struct` / `enum` / `proto` / `macro` 等块语句不需要。
- `do { ... }` 块表达式语句和 `expr on error(e) { ... }` 表达式语句在脚本文件中必须写结尾 `;`；交互顶层按普通表达式规则可省略。
- 带尾块的宏调用作为语句时，在脚本和交互顶层都可省略结尾分号：词法器在 `}` 后 peek，若下一个 token 不能延续表达式（换行就是这种情况）就自动补上分隔符。因此交互模式按回车即求值，不会为了等待下一行而阻塞。

代码块中的表达式语句需要分号：

```text
import std;
{
  1 + 2;
  std.console.write("ok");
}
```

`if` / `while` / `for` / `func` / `package` 的块结束处不需要分号。

### 5.2 变量声明

```text
let x = 1;
let name: string = "alice";
let count: int;
const y = 2;
const limit: int = 10;
```

- 无类型标注时必须提供初始值；
- 带类型标注时可以省略初始值，使用该类型的默认值；
- 初始化和重新赋值都会进行运行时类型检查，不做隐式转换；
- 同一作用域不能重复声明同名变量；
- 嵌套作用域允许遮蔽外层变量；
- `const` 绑定不可重新赋值；
- `let` / `const` 都是块级作用域；
- 不可变标量 `const` 在同一个编译单元内可参与常量折叠，不改变运行时语义；
- 初始化失败或类型不匹配时不会创建绑定。

支持的类型：

```text
any int float number bool string char byte bytes
list dict deque heap set function builtin null userdata result error task generator socket listener websocket stream file pair tuple union
```

`std.traits.Callable` 是独立的 proto，不是内置类型名。

任意类型可以加 `?` 变成可空类型，例如 `int?`、`char?`、`Node?`。`T?` 是
`union[T, null]` 的简写，两者在类型检查、赋值、函数类型和默认值上完全等价：

```text
let a: int? = null;
let b: union[int, null] = a;   // 等价，允许
let c: int? = b;               // 反向赋值也允许
let d: char?;                  // 默认 null
```

可空类型（包括包含 `null` 的 `union`）接受 `null` 或对应成员的值，其它值仍会报错。
二元 nullable union 在诊断中仍显示为 `T?`。

默认值：

| 类型 | 默认值 |
|---|---|
| `int` / `number` | `0` |
| `float` | `0.0` |
| `bool` | `false` |
| `string` | `""` |
| `char` | `'\0'` |
| `byte` | `byte(0)` |
| `bytes` | 空 bytes |
| `list` | `[]` |
| `dict` | `{}` |
| `deque` | 空 deque |
| `set` | 空 set |
| `any` / `null` | `null` |
| `T?` / 包含 `null` 的 `union` | `null` |

`function`、`builtin`、`userdata`、`heap`、`task`、`generator`、`socket`、`listener`、`websocket`、`stream`、`file`、`pair`、`tuple`，以及不包含 `null` 的 `union` 没有默认值，必须提供初始值。proto 类型（包括 `Callable`）也没有默认值。

已声明的 `struct` / `proto` 类型也可以用于类型标注，但没有默认值，必须提供初始值：

```text
let x: int = 1;
x = 2;              // 允许
x = "two";          // 错误：variable x expects int, got string

let s: string;
s == ""             // true
```

普通类型标注只约束绑定，不约束容器内部元素：

```text
let a: list = [0];
a[0] = "x";         // 允许
```

#### 容器泛型约束

内建容器可以写类型参数，泛型参数只用于静态检查，运行时会擦除：

```text
import std;
let xs: list[int] = [1, 2];
let d: dict[string, list[int]] = {"a": [1]};
let s: set[int] = std.set.from_list([1, 2]);
let q: deque[int] = std.deque.from_list([1, 2]);
let h: heap[int] = std.heap.from_list([1, 2], less);
```

- 支持 `list[T]`、`dict[K,V]`、`set[T]`、`deque[T]`、`heap[T]`、`task[T]`、`generator[T]`、`generator[T, S]`、`pair[A, B]`、`tuple[A, B, ...]`、`union[A, B, ...]`（`A | B` 是语法糖），以及嵌套和可空形式，例如 `list[int?]`、`dict[int, list[int]]`、`list[int]?`、`union[int, string]?`、`(int | string)?`；
- 支持内建容器类型参数，也支持用户自定义泛型 `struct` / `enum` / `proto` / 函数，见下文“用户自定义泛型”；
- 用户类型可以作为参数，例如 `list[Point]`、`dict[string, Point]`；
- 不带参数的 `list` / `dict` / `set` / `deque` / `heap` 仍然表示无元素约束。

静态检查覆盖初始化与插入操作：

```text
import std;
let xs: list[int] = [1, "a"];          // 错误：元素类型不匹配
xs[0] = "a";                           // 错误
xs = std.list.append(xs, "a");         // 错误
xs += ["a"];                           // 错误

let d: dict[int, int] = {1: "a"};      // 错误
d["a"] = 1;                            // 错误：key 类型不匹配
d[1] = "a";                            // 错误：value 类型不匹配

let s: set[int] = std.set.from_list([1, "a"]);  // 错误
s = std.set.add(s, "a");                         // 错误
let q: deque[int] = std.deque.from_list([1, "a"]); // 错误
q = std.deque.push_back(q, "a");                   // 错误
let h: heap[int] = std.heap.from_list([1, "a"], less); // 错误
h = std.heap.push(h, "a");                            // 错误
```

运行时只检查外层容器类型，不扫描元素：`list[int]` 在运行时就是 `list`。
因此通过未注解代码、`any`、FFI 或 JSON 解码进入的元素不会被运行时检查。

#### 用户自定义泛型

`struct`、`enum`、`proto` 和自由函数都可以声明类型参数：

```text
struct Box[T any] { value: T; }
enum Option[T any] { None; Some { value: T; } }

proto Keyed[K any] {
  func key(self): K;
}

func identity[T any](x: T): T {
  return x;
}
```

类型参数写法：

```text
[T any]
[T = any]                 // 默认类型实参
[K type int | string]     // 具体类型集合
[V proto Drawable]        // proto 组
[T Hashable]
[T Iterable]
[T Hashable & Drawable]
[T Iterable & Drawable]
```

`type` / `proto` 在类型参数约束列表中都是 contextual 标记，只在该位置生效；
`proto` 另外作为协议声明关键字全局保留。

- `[T]`、`[T type]` 不合法；
- 一个参数的约束不能混用 `&` 和 `|`；
- `Hashable` / `Iterable` / `Callable` 是默认导入的 prelude proto，可参与 `&`，不能作为 `|` 成员；
- proto 不是类型实参：`Box[Keyed]` 非法。

实例化和推断：

```text
let a: Box[int] = Box { value: 1 };
let b = Box[int] { value: 2 };
let c = Option[int].Some { value: 3 };
let d = Option[int].None;

identity(1);
identity[int](1);

let g = identity[int];
g(1);
```

- 泛型实例是 invariant：`Box[int]` 不能赋给 `Box[any]` 或 `Box[int|string]`；
- 运行时擦除类型实参，`Box[int]` 和 `Box[string]` 共享同一运行时形状；
- `is Box` 合法，`is Box[int]` 报错；
- 不支持泛型方法、`impl Box[int]` 特化或泛型继承；
- 泛型 struct 支持递归字段，例如 `next: Node[T]?`。

`impl Box` 中的方法使用 struct 的类型参数：

```text
impl Box {
  func get(self): T {
    return self.value;
  }
}
```

泛型 proto 按结构式方法签名匹配，`[T Keyed]`、`[T Keyed[int]]` 和引用当前类型
参数的 `[T Keyed[T]]` 都可用于约束；约束里的类型参数在调用或实例化时按实际类型
实参替换。`x is Keyed` 只检查结构，`x is Keyed[int]` 非法。

元数据和序列化：

```text
import std;
std.meta.generic_info("Box[int]")
std.meta.type_args("Box[int]")       // ["int"]
std.meta.type_params("Box[int]")     // ["T"]

std.struct.decode({"value": 1}, "Box[int]")
std.struct.encode(box, "Box[int]")   // {"$version": 1, "$type": "Box[int]", ...}
```

类型实参只在类型描述符或 envelope 中出现；普通 payload 不保存类型实参。

静态检查模式：

```text
SKEIN_TYPECHECK=off|loose|warn|strict
--typecheck=off|loose|warn|strict
```

- `off`：关闭静态检查，只保留运行时外层检查；
- `loose`：确定冲突报错，不产生 `any` 警告；
- `warn`（默认）：确定冲突报错，隐式 `any -> 容器[T]` 发 warning；
- `strict`：隐式 `any -> 容器[T]` 也报错。

日志级别（只影响默认 logger 的初始级别，脚本内 `std.log.set_level` 可覆盖）：

```text
--log-level trace|debug|info|warn|error
--debug                         // 等价于 --log-level debug
```

`--log-level` 优先于 `--debug`；级别是包含式的，`debug` 不会打开 `trace`。

对动态边界使用 `as` 显式断言：

```text
import std;
let raw = std.json.parse(text);
let xs = raw as list[int];            // 显式信任边界
let ys: list[int] = raw as list[int];
```

- `as` 只影响静态类型，运行时是恒等操作，不做类型转换；
- `as` 不会掩盖确定冲突：`[1, "a"] as list[int]` 仍然报错；
- 对 `as` 结果取下标或字段需要加括号：`(raw as list[int])[0]`、`(raw as Point).x`；
- `as` 不能作为赋值目标。

静态检查还覆盖：

- 函数和方法调用：检查显式参数类型；方法还要求接收者有静态类型；
- 跨包：导入包的导出函数使用其签名，导出结构体的字段/方法和导出变量的类型标注可解析；
- 解构声明、`match` 模式和 `for` 绑定：从值的静态类型推断元素/字段类型；
- `std.list.map` 推断简单表达式 lambda 或单 return lambda 的返回类型；`std.list.zip` 检查第二个参数是 list；
- 未注解的 `let` 会从初始化表达式推断类型；它不是固定标注，重新赋值为其他类型时会更新推断。

```text
struct Box { xs: list[int]; }
impl Box {
  func add(self, x: int): list[int] {
    return self.xs + [x];
  }
}

let b: Box = Box { xs: [1] };
b.add("a");                         // 错误：expected int, got string
let ys: list[int] = b.add(2);       // 返回类型传播
ys[0] = "a";                        // 错误
```

#### 内置容器方法

内置容器支持与 `std.list` / `std.tuple` / `std.dict` / `std.set` / `std.deque` / `std.heap` 对应的值方法调用：

```text
import std;
let xs: list[int] = [1, 2, 3];
xs.length();
xs.contains(2);
xs.map(func(x) { return x * 2; });
for x in xs.iter() { ... }

let d: dict[string, int] = {"a": 1};
d.length();
d.has("a");
d.keys();
d.values();
d.items();
for k in d.iter_keys() { ... }
for (k, v) in d.iter() { ... }

let q: deque[int] = std.deque.from_list([1, 2]);
q.length();          // 与 q.size() 等价
q = q.push_back(3);
q.to_list();

let t = tuple([1, 2, 3]);
t.length();
for x in t.iter() { ... }

let p = pair(1, 2);
p.length();
for x in p.iter() { ... }

("ab").length();
std.bytes.from_hex("00ff").length();
for c in "ab".iter() { ... }
for b in std.bytes.from_hex("00ff").iter() { ... }
for x in gen().iter() { ... }
for x in (1, 2).iter() { ... }
```

方法名与对应命名空间函数一致；方法调用等价于把接收者作为第一个参数：

```text
import std;
xs.length()     == std.list.length(xs)
t.length()      == std.tuple.length(t)
p.length()      == std.pair.length(p)
d.iter_keys()   == std.dict.iter_keys(d)
q.push_back(3)  == std.deque.push_back(q, 3)
```

方法调度基于接收者的静态容器类型。接收者静态类型是 `any` 时不会做内置方法解析，
需要先标注为具体容器类型，或直接使用命名空间函数。


函数值可以写函数类型：

```text
let f: (int) -> int;
let g: () -> bool;
let h: (int, string) -> result;
let nested: ((int) -> int) -> int;
let callbacks: list[(int) -> int];

struct Handler {
  callback: (Event) -> result;
}
```

- 参数列表可以为空：`() -> int`；
- 支持嵌套函数类型：`((int) -> int) -> int`；
- 函数类型可以作为容器参数，例如 `list[(int) -> int]`；
- 运行时只检查值是否可调用（`function` / `builtin` / `method` / `native`），不检查参数和返回值；
- 静态检查会校验函数值赋值、参数/返回类型和通过函数类型发起的调用：

  ```text
  let f: (int) -> int = func(x: int): int -> x * 2;
  f(3);              // OK
  f("a");            // 错误
  ```

- 参数按逆变、返回值按协变比较；`any` 仍然作为渐进边界；
- 常见 math / string / bytes / 转换 / 文件 builtin 已有函数签名，例如 `import std; let f: (number) -> number = std.math.sqrt;` 可以直接通过；
- 可变参数 builtin 仍退化为 `callable`，部分带可选参数的容器 builtin 保留末尾可选参数信息；
- 静态检查会拒绝多传参数：

  ```text
  let f: (int) -> int = func(x: int): int -> x;
  f(1, 2);           // 错误：function expects 1 argument(s), got 2
  ```

  少传参数仍交给默认值或运行时处理；
- 不为函数类型提供显式默认参数或 rest 参数语法，`(int, int = 1) -> int`、`(...int) -> int` 均不可写；
- 默认参数函数和变参函数仍然可以作为参数传递：

  ```text
import std;
  func add(a: int, b: int = 1): int { return a + b; }
  func apply(f: (int) -> int): int { return f(3); }
  apply(add);       // OK

  func count(...xs: int): int { return xs.length(); }
  func pair(f: (int, int) -> int): int { return f(1, 2); }
  pair(count);      // OK，rest 类型是 int
  ```

  - 默认参数函数可以赋给更短的兼容函数类型；
  - 变参函数值显示为 `(...int) -> int`，rest 类型会在通过函数值调用时检查；
  - 不匹配的 rest 类型仍会报错，例如 `(...int) -> int` 不能赋给 `(string) -> int`；
- `obj.method` 会生成去掉 `self` 的函数类型；
- `list.map/filter/reduce/sort_by/group_by/unique/unique_by` 会检查回调签名，并从 `map` / `group_by` 的回调结果推断返回类型；
- `std.iter.map/filter` 会检查回调签名；`std.fn.compose/pipe` 只接受两个函数并推导完整组合类型，更多函数请嵌套组合；
- `task[T]` 可用于变量、参数和返回类型；task 方法有静态类型：
  `t.wait() -> T`、`t.try_wait() -> result[T, error]`、`t.detach() -> task[T]`；
- `std.task.wait` / `std.task.wait_all` 会保留任务结果类型；
- `task[T]` 采用 invariant：`task[Dog]` 不能赋给 `task[Animal]`；
- `func f(): void` 的 `launch f()` 推导为 `task[void]`，表示只有完成状态、没有成功值；
- 未知结果类型为 `task[any]`；
- `launch` 在当前 runtime 内启动新 fiber，返回 task：

  ```text
import std;
  func work(n) { return n + 1; }
  let t = launch work(41);
  t.wait()        // 42
  t.try_wait()    // result[int]
  t.cancel()
  t.done()
  t.detach()      // 不再由父作用域等待/取消
  t.detached()
  std.task.detach(t)  // 函数形式，便于 |>
  ```

  `launch` 默认 structured：当前 task/fiber 退出时等待未 detach 的子任务；
  子任务失败会取消同作用域其他子任务并向上传播。顶层 `launch` 默认 detached。
  `launch` 推导为 `task[T]`；静态已知 callee 返回 `task[...]` 时直接报错，
  应改为直接调用并 `.wait()`；只有 `any`/未知 callee 才允许运行时 adopt/proxy。
  `launch` 是表达式起始 contextual keyword，不是全局保留字。
- `std.task.wait! e` 是 `e.wait()` 的内置宏糖，要求
  `e: task[T]`，结果为 `T`；`await f()` 是 `std.task.wait!(launch f())` 的
  contextual 简写，启动调用并立即等待，结果同样是 `T`：

  ```text
  let t = launch work(41);
  let v = std.task.wait!(t);   // 42，也可写 std.task.wait! t
  let w = await work(1);       // 2，启动后立即等待
  ```

  `await` 要求后面是调用表达式；`await t`（`t` 已是 task）报错，应写
  `std.task.wait!(t)`。`std.task.wait!` 不接受超时参数；需要超时请写
  `t.wait(ms)` 或 `std.task.wait(t, ms)`。`launch await f()` 会被拒绝。

  `*_async` 接口是普通函数，返回同步版本的值类型；`await std.net.tcp_recv_async(tcp, 4096)`
  等价于 `std.task.wait!(launch std.net.tcp_recv_async(tcp, 4096))`：新 fiber 内挂起，
  结果直接是值而不是 task。fiber 外直接调用会抛 `async.requires_fiber`。

  `launch` / `await` 在表达式起始位置识别：语句开头，`=`、`return`、
  `yield`、`(`、`[`、`{`、`,`、`:` 和二元运算符之后。`wait` 只是普通标识符；
  `.` 之后仍可按普通名字解析，也可以声明同名变量（调用时用 `(await)(...)`
  消除歧义）。示例：

  ```text
  d = await f();
  int(await f());
  (await f()).xxx;
  ```

  `await(f())` 是前缀形式，不是调用名为 `await` 的函数；要调用同名变量写
  `(await)(f())`。postfix 优先级高于前缀：`await f().xxx` 等价于
  `await (f().xxx)`；先 await 再取字段写 `(await f()).xxx`。
  `await f() on error(e) { ... }` 与 `std.task.wait!(launch f()) on error(...)` 等价，
  handler 覆盖 task 内失败；`launch f() on error(...)` 仍只覆盖启动调用并告警。
- `std.net` / `std.io` / `std.fs` / `std.http` / `std.websocket` / `std.ffi` 的部分接口提供 `*_async` 版本；它们是普通函数，直接返回同步版本的值类型（例如 `std.http.get_async` 返回 `dict[string, any]`），必须通过 `launch` / `await` 调用并在 fiber 内挂起当前 fiber，在 fiber 外调用抛 `async.requires_fiber`；旧 `*_task` 名称已删除；其余未覆盖的异步 builtin 仍可能退化为 `any`；
- 提供不可构造的静态 userdata 类型 `socket`、`listener`、`websocket`、`stream`；网络、I/O 和文件接口会返回这些类型，`socket` 可传给接受 `stream` 的接口；
- `file` 是 `std.fs.open` 返回的具体文件句柄类型，可赋给 `stream`，但 `stream` 不可赋给 `file`；
- `std.task.catch` 返回 `task[result[T, error]]`；`std.task.try_wait` / `std.task.try_wait_all` / `std.task.timeout` 返回 `result[...]`；`std.task.retry` 返回 task，回调结果类型暂不精化；
- generator 函数的类型为 `(参数) -> generator[T]`，`T` 由函数体中的 `yield` 表达式合并得到：

  ```text
import std;
  func parts() {
    yield "hello";
    yield "world";
  }
  // parts: () -> generator[string]

  let g: generator[string] = parts();
  let xs: list[string] = std.iter.collect(g);
  ```

  `for ... in generator[T]` 的元素类型为 `T`；`std.generator.next(generator[T])` 的 `"value"` 字段类型为 `T`；
  发送值类型可以写成 `generator[T, S]`，也可以由函数返回注解或 `let x: S = yield ...` 推断：

  ```text
import std;
  func echo() {
    let x: string = yield "a";
    yield x + "!";
  }
  // echo: () -> generator[string, string]

  std.generator.next(echo(), "hi");
  std.generator.next(echo(), 1);   // 错误：期望 string
  ```

- `pair[A, B]` 表示二元异构结构，值语法为 `(a, b)`：

  ```text
  let p = (1, "a");              // pair[int, string]
  let n: int = p[0];
  let s: string = p[1];
  let [n2, s2] = p;
  ```

  `zip`、`dict.items`、`iter.enumerate` 会返回 pair：

  ```text
import std;
  let pairs: list[pair[int, string]] = std.list.zip([1], ["a"]);
  let items: list[pair[string, int]] = std.dict.items({"a": 1});
  let e: generator[pair[int, int]] = std.iter.enumerate([10]);
  ```

- `union[A, B]` 表示成员之一，支持两个以上平铺成员：

  ```text
  let x: union[int, string, bool] = 1;
  x = "a";
  x = true;

  let xs = [1, "a", true];   // list[union[int, string, bool]]
  let ys: list[union[int, string, bool]] = xs;
  ```

  `A | B` 是 `union[A, B]` 的语法糖，内部归一化为同一个类型；支持三个及以上
  成员平铺（`A | B | C`），也支持括号分组：

  ```text
  let x: int | string = 1;
  let y: (int | string)? = null;   // 等价于 int | string | null
  let z: list[int | string] = [1, "a"];
  ```

  `?` 的优先级高于 `|`，所以 `A | B?` 表示 `A | (B?)`；顶层展开后仍是
  `A | B | null`。容器里的区别仍然明显：`list[A | B]?` 是整个 list 可空，
  `list[A | B?]` 是元素可空。括号只包含一个类型时可以作为分组；多类型括号
  只有后接 `->` 才是函数类型参数列表。反射/序列化使用的类型描述字符串仍写
  规范形式 `union[A, B]`。

  union 按成员进行赋值/参数检查，并支持常见控制流收窄。`union[A, B, null]`
  与 `union[A, B]?` 等价，默认为 `null`；`union[T, null]` 与 `T?` 完全等价，
  包括运行时参数检查：

  ```text
import std;
  func f(x: union[int, string]) {
    if (x is int) {
      x + 1;          // x: int
    } else {
      x.length();               // x: string
    }
  }
  ```

  支持 `if (x is T)`、`!`、`&&`、`match` 的 `case is T` 和后续 `default` 分支；也支持稳定字段路径：

  ```text
  struct Box { value: union[int, string]; }

  if (b.value is int) {
    b.value + 1;   // b.value: int
  }
  ```

  对字段/变量写入、接收者方法调用会撤销相关路径收窄；`||` 只做安全的负向收窄。赋值后收窄会回退到声明类型。
- `tuple[A, B, C, ...]` 表示三元及以上异构结构，值语法为 `(a, b, c, ...)`；索引和解构按位置得到类型；
- `pair[A, B]` / `tuple[...]` 的初始化只接受 tuple 字面量 `(a, b, ...)`；`[a, b]` 是 list 字面量，不是 pair/tuple：
  - `let p: pair[int, int] = (1, 2);` 合法；
  - `let p: pair[int, int] = [1, 2];` 报 `pair expects a tuple literal; use (a, b)`；
  - 函数参数同理：`f((1, 2))` 合法，`f([1, 2])` 在参数类型为 pair/tuple 时被拒绝；
- tuple 解构模式 `(a, b, ...)` 要求 subject 的静态类型是 `pair` / `tuple`，元素个数必须一致；
  `[a, b]` 仍是宽松序列模式，可以匹配 list、pair 和 tuple；
- `pair` / `tuple` / `union` 是静态类型：pair/tuple 在运行时仍是 frozen list，union 的成员兼容性主要由静态检查器保证；`union[T, null]` 归一化为 `T?` 后同时保留运行时检查。
- `match (a, b)` 统一按 tuple/pair subject 处理，tuple 模式 `(x, y)` 只匹配 tuple，序列模式 `[x, y]` 匹配任意二元素序列；传单个 tuple 参数使用 `f((a, b))`。
- `std.list.append` / `std.dict.keys` / `std.set.from_list` 等容器 builtin 作为一等值时保留类型变量模板：

  ```text
import std;
  let f = std.list.append;
  f([1], 2);        // list[int]
  f([1], "a");      // 错误
  ```

  该模板行为仅限已知容器 builtin；用户自定义泛型函数使用独立的推断和显式实参规则，见“用户自定义泛型”；
- `is` 和模式类型不接受函数类型签名：`f is (int) -> int` 会报错。

`is` 和模式类型只接受不带类型参数的类型：

```text
x is list              // 允许
x is list[int]         // 错误：generic type arguments are not allowed in 'is'
```

`for` 初始化部分也支持类型标注：

```text
import std;
for (let i: int = 0; i < 3; i++) {
  std.console.write(i);
}
```

解构声明：

```text
let {a, b} = {"a": 1, "b": 2};
let {a: x} = {"a": 9};              // key "a" 绑定到 x
let {"a-b": z} = {"a-b": 7};        // 非标识符 key 用字符串
let [h, ...t] = [1, 2, 3];
let (a, b) = (1, 2);                // tuple 模式
let (c, [d, e]) = (1, (2, 3));      // tuple 外层 + list 内层
let {user: {name}} = {"user": {"name": "alice"}};

struct P { x: int; y: int; }
let P {x, y} = P { x: 1, y: 2 };
```

规则：

- `:` 左边是**字面量 key**，右边是绑定名；省略 `:` 时绑定名等于 key；
- dict 开放匹配：只要求列出的 key 存在，多余的忽略；
- `...rest` 收集未列出的键或剩余元素；
- list 没有 `...rest` 时要求长度完全相等；
- `(a, b, ...)` 是 tuple 模式：至少 2 个元素，禁止 `...rest`，要求 subject 是 pair/tuple，元素个数一致；
- `(a)` 是分组表达式，不是单元素 tuple 模式；
- `[a, b]` 是宽松序列模式，仍可解构 pair/tuple；
- 缺 key、长度不匹配、struct 字段不匹配 → 运行时错误；
- 绑定进入当前作用域：`let` 可写，`const` 只读；
- 不支持默认值、解构赋值、多变量声明、`as` 整体绑定；
- 未绑定的 key 可以通过 `...rest` 或先保留原值访问。

### 5.3 条件语句

```text
if (condition) {
  ...
}

if (condition) {
  ...
} else {
  ...
}

if (a) {
  ...
} else if (b) {
  ...
} else {
  ...
}
```

条件可以放在圆括号中，也可以省略（Go 风格）：

```text
if x { ... }
if x { ... } else { ... }
```

`if` / `while` / `for` / `do` 的带括号主体可以是代码块，也可以是单条语句；单条表达式语句需要分号。省略条件括号时，`if` / `while` / `for` 的 body 必须使用 `{ ... }`；`do` 仍可写单条语句，例如 `do i = i + 1; while i < 2;`。

如果条件本身以 `(` 开头，会按带括号形式解析；想让整个条件被括号包围时写成 `if (x + y) { ... }`。条件中的 dict、struct、函数或 `match` 等复合字面量必须用括号包起来：

```text
if (d == {"a": 1}) { ... }
if ((Point { x: 1 }) is Point) { ... }
```

Skein 提倡紧凑 K&R 风格：`{` 贴头部行，`}` 与后续 `else` / `while` 同行，末尾 `}` 单独一行；`skein fmt` 统一输出该风格。唯一强制要求是省略括号的控制头必须严格紧凑：`if cond` / `else if cond` / `while cond` / `for x in xs` 的 `{` 不允许换行。进入 `{}` 后可以自由换行，表达式和字面量内部的换行仍然会被忽略。

`skein fmt --max-width N`（默认 `100`，`0` 表示关闭）控制自动折行。行宽超出时，只在 `()` 参数/实参、`[]` 列表/类型参数、`{}` 字典字面量以及 `do {}` 块的分隔符后折行：参数按逗号一项一行，`do {}` 内按分号一条语句一行，闭合符号和尾随 `;` 留在最后一项所在行。带 `//` 行尾注释的行不参与自动折行，注释位置保持不变。折行只插入换行和缩进，不增删 token。

### 5.4 while / do while

```text
while (condition) {
  ...
}

while condition {
  ...
}

do {
  ...
} while (condition);

do {
  ...
} while condition;
```

`do ... while` 至少执行一次循环体。`}` 后直接跟 `while` 时按循环解析；独立的取值块在 `}` 后要写 `;`，再跟 `while` 就是另一条语句。推荐把循环的 `while` 紧接在 `}` 后面，`skein fmt` 会输出成 `} while (...);` 的紧凑形式。带括号形式的结尾分号可以省略，也可以保留（会当作空语句）；省略条件括号的形式必须以 `;` 结尾。

### 5.5 for

```text
import std;
for (let i = 0; i < 10; i = i + 1) {
  std.console.write(i);
}

for (;;) {
  break;
}

// 省略头部圆括号
for let i = 0; i < 10; i = i + 1 {
  std.console.write(i);
}
```

- 三个部分都可以为空；
- 初始化部分支持空、表达式或 `let` 声明；
- 条件和步进部分支持空或表达式；
- 省略头部括号时，body 必须是 `{ ... }`；
- 省略括号时，`for i = 0; ...` 是赋值，`i` 必须已经声明；要新建变量请写 `for let i = 0; ...`。

`for ... in`：

```text
import std;
for (let x in [1, 2, 3]) {
  std.console.write(x);
}

for (let entry in {"a": 1, "b": 2}) {
  std.console.write(entry[0] + "=" + str(entry[1]));
}

for (let key in ({"a": 1, "b": 2}).keys()) {
  std.console.write(key);
}

for (let key, value in {"a": 1, "b": 2}) {
  std.console.write(key + "=" + str(value));
}
```

可以省略 `let` 和圆括号：

```text
import std;
for x in [1, 2, 3] {
  std.console.write(x);
}

for key, value in {"a": 1, "b": 2} {
  std.console.write(key + "=" + str(value));
}

for a, b in [(1, "x"), (2, "y")] {
  std.console.write(str(a) + ":" + b);
}

for a, b, c in [(1, "x", true)] {
  std.console.write(str(a) + ":" + b + ":" + str(c));
}
```

`(a, b, c, ...)` 形式按 tuple 解构每个元素；在没有歧义时括号也可以省略：

```text
import std;
for (a, b) in [(1, "x"), (2, "y")] {
  std.console.write(str(a) + ":" + b);
}

for (a, b, c) in [(1, "x", true), (2, "y", false)] {
  std.console.write(str(a) + ":" + b + ":" + str(c));
}

func triples(): list[tuple[int, string, bool]] {
  return [(1, "x", true)];
}

for (a, b, c) in triples() {
  std.console.write(str(a) + ":" + b + ":" + str(c));
}

for a, b, c in triples() {
  std.console.write(str(a) + ":" + b + ":" + str(c));
}
```

这种形式与双变量 dict 形式不同：

- `for k, v in dict` 绑定 dict 的 key / value；
- `for a, b in pair_iterable` 在 iterable 不是 dict 时做 tuple 解构；
- `for (a, b, ...) in iterable` 始终按显式 tuple 解构处理；
- 元素静态类型必须是 pair 或 tuple，元素个数必须一致；
- 可用于 list、generator 等单值迭代；生成器每个 `yield` 的值会被解构；
- 循环体必须使用 `{ ... }` 形式。

这种写法等价于对应的 `for (let ... in ...)`。规则：

- 单变量形式：`for (let NAME in exp)` 或 `for NAME in exp`；
- 双变量形式：`for (let NAME1, NAME2 in exp)` 或 `for NAME1, NAME2 in exp`；iterable 是 dict 时绑定 key/value，非 dict 时按 tuple 解构；静态类型是 `any` 时保留运行时 dict key/value 行为；
- tuple 解构形式：`for (NAME1, NAME2, ...) in exp { ... }` 或省略括号的 `for NAME1, NAME2, ... in exp { ... }`，对每个元素做 pair/tuple 解构；元素静态类型必须是 pair 或 tuple，元素个数必须一致；
- 显式惰性迭代使用 `std.list.iter(xs)`、`std.dict.iter_keys(d)`、`std.dict.iter_values(d)`、`std.dict.iter_items(d)` 或 `std.dict.iter(d)`；这些返回 generator，可直接用于 `for` 或 `std.iter.*`；
- 省略形式中的循环变量是块级新变量，会遮蔽外层同名变量，循环结束后外层变量不变；
- 省略形式的循环体必须是 `{ ... }`，不支持单条语句；
- 操作数以 dict 字面量开头时可以省略括号，例如 `for k, v in {"a": 1}`；
- 操作数本身以 struct / 函数 / match 等复合字面量结尾时仍要加括号，例如
  `for p in (Point { x: 1 })`；
- `in` 是 contextual keyword，只在循环变量列表后作分隔符；其他位置仍是普通
  标识符，例如 `let in = 1;`；
- 省略形式在顶层要求 `{` 和头部同一行，规则与 `if` / `while` 相同；
- list 单变量遍历元素；需要下标时用 `std.utils.range(list.length())` 或 C 风格 `for`；
- deque / heap / set 单变量遍历元素（heap 按层序，set 按插入顺序）；
- dict 单变量遍历 entry pair，双变量得到 `key, value`；遍历 key 使用 `dict.keys()` 或 `dict.iter_keys(d)`；非 dict 的双变量按 tuple 解构；静态类型是 `any` 的双变量保留运行时 dict key/value 行为；
- string 单变量遍历 UTF-8 字符，元素是 `char`；
- bytes 单变量遍历 `0..255` 的字节值；
- 用户类型必须满足 `std.traits.Iterable`（`iter(self): generator[T]`）才能被 `for` 遍历；不满足时编译期报错；静态类型是 `any` 时运行时检查；
- 可以配合 `std.utils.range()` 做计数循环；
- 被遍历对象在循环开始时求值一次；
- 循环变量只存在于循环作用域；
- 支持 `break` / `continue` / `return`。

`std.iter.for_each(iterable, fn)` 逐个调用 `fn` 并返回 `null`：

```skein
import std;

std.iter.for_each([1, 2, 3], func(x) { std.console.write(x); });
std.iter.for_each([10, 20], func(i, x) { std.console.write_line(str(i) + ":" + str(x)); });
std.iter.for_each({"a": 1}, func(k, v) { std.console.write_line(k + "=" + str(v)); });
```

- 支持 list / dict / string / bytes / set / deque / heap / generator；
- 1 个参数：接收元素；dict 接收 key；
- 2 个参数：list / string / bytes / set / deque / heap / generator 接收 `(index, value)`，dict 接收 `(key, value)`；
- 忽略回调返回值，返回 `null`；
- 回调里的 `break` / `continue` 不可用，`return` 只退出回调本身；
- 回调错误会向上传播；
- 返回 task 的回调不会被自动等待。

### 5.6 switch

```text
import std;
switch (value) {
  case 1 => std.console.write("one");

  case 2, 3 => {
    std.console.write("two or three");
  }

  default => std.console.write("other");
}

// 省略条件圆括号
switch value {
  case 1 => std.console.write("one");
  default => std.console.write("other");
}
```

规则：

- `switch` 的选择值只求值一次；
- 按 case 顺序匹配，匹配成功后不再尝试后续 case；
- 没有 fallthrough，不需要用 `break` 阻止贯穿；
- `case` 值用逗号分隔，例如 `case 1, 2, 3`；
- case 体可以是单条语句或代码块，并且有独立作用域；
- `default` 可选，只能出现一次，且必须放在最后；
- `break` 退出当前 switch；
- `continue` 作用于外层循环；
- `return` 退出函数。

支持的 switch 值类型：

```text
int
bool
string
char
byte
bytes
null
```

不支持：

```text
float
list
dict
function
builtin
userdata
result
```

浮点相等容易产生 `0.1 + 0.2 != 0.3`、`NaN` 等问题，因此 switch 不支持 float；浮点判断请使用 `if/else`。

case 值按值比较，使用 `==` 语义；case 值本身不能是逻辑或比较表达式：

```text
switch (x) {
  case x > 1 && x < 5 => ...   // 错误：case 值不能是条件表达式
}
```

需要条件判断时使用 `if / else if`。当前不支持 `case int` 这种类型模式；`int` 只是内置函数值，会作为不支持的 case 值报错。

示例：

```text
import std;
switch (std.bytes.from_hex("00ff")) {
  case std.bytes.from_hex("00ff") => std.console.write("bytes match");
}

switch (null) {
  case null => std.console.write("null");
  default => std.console.write("other");
}
```

### 5.7 match

`match` 是**表达式**：按顺序尝试模式，返回第一个匹配 arm 的值。

```text
let next = match (state) {
  case "idle" => "planning";

  case {kind: "tool_result", ok: true, data: d} => d;

  case [head, ...tail] => head;

  case n if n > 10 => n;

  case is int as n => n;

  case is Point as p => p.x;

  case Point {x, y} => x + y;

  default => state;
};
```

条件圆括号可以省略：`match state { ... }`。如果 subject 以 `(` 开头，会按 `match (subject) { ... }` 解析；subject 中的复合字面量需要括号。

规则：

- 选择值只求值一次；
- 首匹配生效，无 fallthrough；
- arm 体可以是单条语句或代码块；表达式 arm 需要 `;`，块不需要；
- arm 的值是块内最后一条语句的值；
- 绑定只读，作用域限于该 arm；
- `if` 守卫失败时继续尝试下一个 arm；
- 没有 arm 命中且没有 `default` → 运行时错误 `match: no arm matched`；
- enum 匹配在没有 `default` 且缺少变体时报告 `match is not exhaustive: missing Enum.Variant`；
- `case is Type` 是类型模式，例如 `case is int`、`case is Point`；
- 模式匹配无副作用，不能调用函数，也不能写比较表达式；
- 不支持 float 字面量，浮点判断用 `if/else`；
- `as` 可以把整个匹配值绑定到变量：`case Point {x} as p => ...`；
- `case == CONST` 匹配一个常量/名字/无载荷枚举变体；
- `match (a, b)` 是 tuple/pair subject；tuple 模式 `(x, y)` 只匹配 tuple，序列模式 `[x, y]` 匹配任意二元素序列。

支持的模式：

| 模式 | 示例 | 说明 |
|---|---|---|
| 字面量 | `1`、`"idle"`、`'a'`、`true`、`null` | 按 `==` 比较 |
| 值模式 | `case == IDLE`、`case == E.A` | 匹配常量、名字或无载荷枚举变体 |
| 绑定 | `x` | 匹配任意值并绑定 |
| 通配 | `_` | 匹配任意值，不绑定 |
| 整体绑定 | `p as Point {x}` | 先匹配子模式，再把整个值绑定到 `p` |
| 类型 | `case is int`、`case is Point as p` | 按运行时类型匹配，支持内建类型、结构体、enum 和 proto |
| or | `case 1 \| 2`、`case E.A \| E.B` | 任一子模式匹配即可 |
| 整数范围 | `case 1..9` | 包含两端，按 int 比较 |
| dict | `{kind: "tool", data: d}` | 开放匹配，只要求列出的字符串 key 存在 |
| dict rest | `{kind, ...rest}` | `rest` 收集未列出的键 |
| list | `[a, b]` | 定长匹配 |
| list rest | `[h, ...t]` | `t` 是剩余元素组成的新 list |
| tuple | `(a, b)` | 只匹配 pair/tuple，固定长度，禁止 rest |
| struct | `Point {x, y}` | 按字段匹配，未知字段报错 |
| struct 任意 | `Point {}` / `Point { ... }` | 只校验类型 |
| dict 任意 | `{...}` | 匹配任意 dict |
| 守卫 | `case n if n > 0 => ...` | 守卫可访问已绑定变量 |

多值 scrutinee：

```text
match (state, event) {
  case [State.Idle, Event.UserMsg { text }] =>
    State.Planning { goal: text };
  default => state;
}
```

等价于 `match ([state, event])`，所以模式要写成 list 模式。

示例：

```text
import std;
std.console.write(match ({"kind": "tool", "ok": true, "data": [1, 2]}) {
  case {kind: "tool", ok: true, data: d} => d;
  default => null;
});
```

`std.regex.match` 的 `match` 是字段名，不受关键字影响，仍然可用：

```text
import std;
std.regex.match("a+", "aaa")
```

### 5.8 代码块

```text
import std;
{
  let x = 1;
  std.console.write(x);
}

{ ; }
```

空代码块可以写在控制流/函数体位置（如 `if (x) {}`、`func f() {}`），也可以显式写成 `{ ; }`。`->` 后的第一个 `{}` 是空 lambda 块体（返回 `null`）。块内单独出现的 `{}` 按空字典表达式处理；表达式位置的 `{}` 也是空字典。

### 5.9 return / break / continue

```text
return;
return value;
break;
continue;

break outer;
continue outer;
```

- `return` 只能用于函数；
- `break` 可用于循环或 switch；
- `continue` 只能用于循环；
- 都需要分号。

带标签的控制流：

```text
import std;
outer: for (let i in [1, 2, 3]) {
  for (let j in [1, 2, 3]) {
    if (i == 2 && j == 2) {
      break outer;
    }
    std.console.write(str(i) + "," + str(j));
  }
}
```

`goto`：

```text
import std;
func f() {
  goto done;
  std.console.write("skipped");
  done: return 1;
}
```

规则：

- 标签写成 `NAME: statement`，可以修饰任意语句；
- `break NAME;` 只能指向当前位置外层的循环或 switch label；`continue NAME;` 只能指向外层循环 label；否则报错；
- 标签必须是行首（允许缩进）的第一个代码 token；
- `label` 不再是关键字，可以作为普通标识符使用；
- label 是函数级命名空间，嵌套函数和 lambda 各自独立；同一函数内重复 label 报错；
- `goto NAME;` 跳到当前块或外层块的标签；不能跳入内层块或兄弟块；
- 无标签的 `break` / `continue` 仍然作用于最近的循环或 switch；
- 含 `yield` 的生成器函数禁止使用 `goto`；
- 同一块内 `goto` 不能向前或向后跨越 `let` / `const` 声明；
- 未被任何 `goto` / `break` / `continue` 引用的 label 会产生 warning；
- 无标签的越界 `break` / `continue` 仍报 `break outside loop` / `continue outside loop`；带标签时找不到目标报 `break target NAME not found in this function` / `continue target NAME not found in this function`，目标存在但不是外层循环或 switch 时报对应错误；`goto` 找不到当前作用域链内的标签时报 `goto target NAME not found in this block`。

### 5.10 错误处理

抛出错误：

```text
func parse_positive(text) {
  let n = int(text);

  if (n <= 0) {
    std.error.fail!("must be positive: " + str(n));
  }

  return n;
}
```

捕获错误：

```text
import std;
let n = parse_positive("0") on error(e) {
  std.console.write("bad input: " + str(e));
  std.error.recover!(0);
};
```

规则：

- `std.error.fail!(expr);` 抛出错误；
- `std.error.fail!();` 抛出空错误；
- 普通值会被包装成 `error(kind="fail", message=...)`；
- `call() on error(e) { ... }` 捕获 `fail`、运行时错误和 `result.err`；
  `on` / `error` 只在紧贴表达式的 `on error(...)` 中作为 contextual keyword，
  变量名 `on` / `error`、字段 `.on` / `.error` 与类型名 `error` 不受影响；
  两者之间只有空格、制表符或换行且没有注释时，`skein fmt` 会合并到同一行；
- `result.ok(v) on error(...)` 直接得到 `v`，不执行 handler；
- `e` 是 `error` 值，只在 handler 作用域内有效；
- `str(e)` 或 `std.error.message(e)` 取得消息；
- `std.error.kind(e)` 取得错误类别；
- handler 必须以 `std.error.recover!`、`std.error.pass!` 或 `std.error.fail!` 结束，或通过 `return` / `break` / `continue` / `goto` 退出；
- `on error()` 可以不绑定错误值；需要检查错误时用 `on error(e)`；
- `std.task.wait!(t) on error(e) { ... }`、`await f() on error(e) { ... }` 的
  handler 覆盖任务错误，可直接捕获任务内的 `fail`；被观察的任务不会再报
  detached task 诊断；
- `launch f() on error(...)` 会给出 `launch` warning：handler 只覆盖启动调用，
  不能捕获任务体内的 `fail`；请改用 `await f() on error(...)`；
- `std.error.recover!(expr);` 结束 handler，并把 `expr` 作为整个 `on error` 表达式的值；
- `std.error.recover!();` 等价于 `std.error.recover!(null);`；
- `std.error.pass!(e);` 继续向外层传播错误；
- handler 可以用 `return`、`break`、`continue` 或 `goto` 退出；控制流退出时原始错误视为已处理；
- 默认参数值和 `defer` 表达式中的 handler 仍只允许 `std.error.recover!` / `std.error.pass!` / `std.error.fail!`；
- `std.error.recover!` / `std.error.pass!` 只能出现在 handler 内；
- 未捕获的错误在脚本顶层报错并停止脚本。

`try!` / `catch!` 是同一套错误语义的默认宏别名写法：

```text
import std;
let n = try! {
  std.error.fail!("boom");
} catch!(e) {
  std.console.write(str(e));              // boom
  std.error.recover!(0);
};
```

`try! { ... }` 提供受保护的块表达式，`expr catch!(e) { ... }` 展开为
`expr on error(e) { ... }`。规范路径 `std.error.try!` / `std.error.catch!` 可以
显式写出，后缀形式如 `expr std.error.catch!(e) { ... }`。`try!` 不包装 `result`：
成功时整个表达式就是块的值，失败时由 handler 的 `recover` 给出恢复值。要得到
result 值本身时使用 `capture! { ... }` / `std.result.capture`。

`on error` 也直接消费 `result`：

```text
import std;
func parse(s) {
  if (s == "") { return std.result.err("empty"); }
  return std.result.ok(42);
}

let n = parse(input) on error(e) {
  std.console.write(str(e));
  std.error.recover!(0);
};
```

| `expr` 的结果 | `on error` 的行为 |
|---|---|
| `ok(v)` | 表达式值是 `v` |
| `err(e)` | 执行 handler |
| `std.error.fail!` / 运行时错误 | 执行 handler |
| 普通值 | 原样返回 |

- `ok` 只解包一层；
- 不会自动解包嵌套在普通表达式里的 result；
- 如果只想拿到 result 本身，不要对它使用 `on error`。

示例：

```text
import std;
func load() {
  let n = parse_positive("-1") on error(e) {
    std.console.write("load failed: " + str(e));
    std.error.pass!(e);
  };

  return n;
}

load() on error(e) {
  std.console.write("top: " + str(e));
  std.error.recover!(0);
};
```

`do { ... }` 是块表达式：

它用于需要值的位置，例如 `let a = do { ... };`、函数参数或返回值。如果只是想开一个局部作用域，写裸 `{ ... }`；作为脚本语句时必须写结尾 `;`。普通代码块（函数体、`if` / `while` / `for` 体、`-> { ... }` 的 lambda 体）继续使用裸 `{ ... }`。

```text
import std;
let n = do {
  let a = parse_positive(input);
  a * 2;
};

let safe = do {
  let a = parse_positive(input);
  a * 2;
} on error(e) {
  std.console.write("bad: " + str(e));
  std.error.recover!(0);
};
```

规则：

- 块的值是最后一个语句的值：表达式和赋值取其值；`let` / `const` / 函数等声明、`while` / `for`、空块为 `null`；
- 块内语句仍然必须写分号，包括最后一条；
- `on error` 可选；`std.error.recover!` 的值成为整个 `do { ... } on error` 表达式的值；
- `return` / `break` / `continue` 直接穿出块；在块表达式中使用 `return` 会发出警告（包括 `-> do { ... }` 和 lambda 体内的 `do { ... }`），推荐用块的最后一条表达式作为值，或改用裸 `{ ... }` 写普通语句块；
- 该警告只针对块表达式；`do { ... } while (...)` 循环体中的 `return` 不触发警告；`-> { ... }` 直接作为 lambda 块体时也不触发该警告；
- `do { ... }` 和 `on error(e) { ... }` 作为脚本语句时必须写末尾 `;`，交互顶层按普通表达式规则可省略；

`std.error.fail!` 接受任意值，但统一转换成 `error`：

```text
import std;
std.error.fail!(42);
std.error.fail!({"code": 7, "message": "bad"});
std.error.fail!(std.error.new("io", "bad"));
```

需要保留错误类别时，直接抛出 `error`：

```text
import std;
func load() {
  std.error.fail!(std.error.new("io", "open failed"));
}
```

### 5.11 命名函数

```text
import std;
func add(a, b) {
  return a + b;
}

func typed_add(a: int, b: int) {
  return a + b;
}

func hello() {
  std.console.write("hello");
}

func double(x) -> x * 2;
```

- 参数用逗号分隔；
- 参数可以带可选的类型约束：`name: type`；
- 支持空参数；
- 支持默认参数：`name = expr` 或 `name: type = expr`；
- 默认参数必须排在必填参数之后；
- 默认值在调用时求值，可以引用更早的参数和方法中的 `self`，不能引用后面的参数；
- 默认值每次调用重新求值；
- 支持最后一个参数为可变参数；
- 函数体使用 `{ list }`；
- 单表达式可以写成 `-> exp`，隐含 `return`；
- 函数可以带返回类型标注：`func f(...): T { ... }` 或 `func f(...): T -> exp;`；
- 函数/lambda 的表达式体统一使用 `->`；`=>` 只用于 match/switch arm 和 FFI 返回类型；
- 表达式函数需要以 `;` 结束；
- 函数调用深度上限为 1000。

参数类型约束在调用时进行运行时检查，不做隐式转换。支持：

```text
any int float number bool string char byte bytes
list dict deque heap set function builtin null userdata result error task generator socket listener websocket stream file pair tuple union
```

`std.traits.Callable` 是独立的 proto，不是内置类型名。

示例：

```text
import std;

func apply(fn: Callable, x: int) {
  return fn(x);
}

apply(std.math.sqrt, 16)
```

默认参数：

```text
func greet(name: string, greeting: string = "hello") {
  return greeting + ", " + name;
}

func offset(a: int, b: int = a + 1) -> b;

greet("alice");          // "hello, alice"
greet("alice", "hi");    // "hi, alice"
offset(10);              // 11
```

默认值可以引用更早的参数：

```text
func span(start: int, end: int = start + 1, step: int = end - start) {
  return [start, end, step];
}

span(3)                  // [3, 4, 1]
```

默认值读取后面的参数会报错：

```text
func bad(a = b + 1, b = 2) { ... }
bad()                    // parameter b is used before it is initialized
```

方法中的默认值可以引用 `self`：

```text
struct Box { v: int; }
impl Box {
  func add(self, x: int = self.v + 1) -> self.v + x;
}

Box { v: 10 }.add()      // 21
```

`self` 本身不能有默认值，proto 方法声明也不能有默认值。

表达式函数同样支持类型约束：

```text
func typed_double(x: int) -> x * 2;
func fetch_value(x) -> fetch(x);
```

返回类型标注：

```text
func numbers(): list[int] {
  return [1, 2];
}

func numbers_fast(): list[int] -> [1, 2];

func maybe(): int? {
  return;
}
```

- `: type` 是可选的静态返回类型；运行时不做转换或逐元素检查；
- 检查器会检查每个 `return` 表达式；`return;` 对非可空返回类型报错；
- 返回类型会传播到调用方，例如 `let xs: list[int] = numbers();` 后 `xs[0] = "a";` 会报错；
- 表达式体函数把 `-> exp` 当作隐式 `return exp` 检查；
- 方法也支持返回类型标注；
- 匿名函数也支持返回类型标注，例如 `func(x: int): int -> x * 2`；短 lambda 不支持，需要时请使用 `func`；
- 没有返回类型标注时，函数结果对检查器仍是 `any`。

```text
func numbers(): list[int] {
  return [1, "a"];   // 错误：expected int, got string
}

func bad(): int {
  return;            // 错误：expected int, got null
}
```

inline 结构体方法 / impl 方法也支持表达式体：

```text
struct Box {
  v: int;
  func twice(self) -> self.v * 2;
}
impl Box { func half(self) -> self.v / 2; }
```

类型不匹配会报告运行时错误，例如：

```text
function add argument 1 (a) expects int, got string
```

可变参数：

```text
func sum(...nums: number) {
  let total = 0;
  for (let n in nums) {
    total = total + n;
  }
  return total;
}

sum()           // 0
sum(1, 2, 3)    // 6
```

规则：

- `...rest` 只能是最后一个参数；
- 最多一个可变参数；
- `rest` 在函数内是 `list`；
- 没有额外参数时是 `[]`；
- 类型标注作用于每个额外参数；
- 固定参数不足会报错；
- 方法中 `self` 仍是第一个固定参数，例如 `func std.math.log(self, ...items)`；
- proto 方法暂不支持可变参数。

调用点展开：

```text
let xs = [1, 2, 3];

sum(...xs)       // 6
sum(0, ...xs)    // 6
```

- `...expr` 只能出现在调用参数列表；
- `expr` 必须是 `list`；
- 展开项可以和普通参数混用。

匿名函数：

```text
let add = func(a, b) { return a + b; };
```

匿名函数的参数同样支持类型约束、默认值和可变参数。默认值规则与命名函数一致，例如 `let inc = func(x = 0) -> x + 1;`。

#### 5.11.1 命名函数装饰器

命名函数支持 `@expr` 装饰器：

```text
import std;
func trace(fn) {
  return func(...args) {
    std.console.write("enter");
    let result = fn(...args);
    std.console.write("exit");
    return result;
  };
}

@trace
func add(a, b) {
  return a + b;
}

add(1, 2)      // enter / exit / 3
```

规则：

- `@expr` 放在命名 `func` 声明前，可以连续写多个；
- 支持普通函数、generator 函数和 `export func`；
- `@` 写在声明最前面，例如 `@dec export func f`，而不是
  `export @dec func f`；
- 多个装饰器从下往上应用，`@a @b func f` 等价于 `a(b(f))`；
- 装饰器表达式在函数绑定前求值，因此不会被同名函数遮蔽；应用在函数创建后完成；
- 装饰器是普通高阶函数，不需要专用定义语法；
- 装饰器收到 unbound function；对 generator 函数，装饰器可以返回普通函数或 generator 函数，最终结果必须是 callable；
- 装饰器在声明执行时应用一次，不随函数调用重复执行；
- 函数名最终绑定到装饰后的值，递归调用会经过装饰器；
- 装饰器表达式支持名称、成员访问、调用、下标和括号表达式；任意表达式请加括号，例如 `@(make_decorator(x))`；
- 装饰器结果非 callable 时在声明执行时报 `expects callable`。

带参数的装饰器：

```text
import std;
func retry(times: int) {
  return func(fn) {
    return func(...args) {
      let result = null;
      for (let i in std.utils.range(times)) {
        result = fn(...args);
      }
      return result;
    };
  };
}

@retry(3)
func fetch(x) { return x; }
```

当前限制：

- 匿名函数和 `let f = func(...)` 仍然手动包装：`f = dec(f)`；
- 不支持 `struct` / `enum` / `proto` 声明装饰器；
- 不支持在 `let` / `const` 声明前写 `@`；
- 方法装饰器见 5.12.1。

### 5.12 结构体、impl 与 proto

结构体：

```text
import std;
struct Point {
  x: int;
  y: int;

  func length(self) {
    return std.math.sqrt(self.x * self.x + self.y * self.y);
  }

  func moved(self, dx: int, dy: int) {
    return Point { x: self.x + dx, y: self.y + dy };
  }
}

// impl 是补充：给同一类型追加更多方法
impl Point {
  func sum(self) { return self.x + self.y; }
}
```

构造和访问：

```text
let p = Point { x: 3, y: 4 };

p.x
p.x = 5;
p.length()
p.sum()
```

copy-with 与字段默认值：

```text
struct Config {
  host: string = "localhost";
  port: int = 80;
}

let a = Config {};
let b = Config { port: 8080 };
let c = Config { ...a, port: 9090 };
let d = Point { ...p, x: 9 };
```

规则：

- 字段必须全部初始化；有默认值的字段可以省略；
- 未知字段、重复字段、字段类型不匹配都会报错；
- 字段顺序不影响构造；
- 支持 copy-with：`Point { ...p, x: 9 }`，`...` 必须放在最前，后面的显式字段覆盖原字段；
- 字段可以声明默认值：`struct Config { host: string = "localhost"; port: int = 80; }`；
- 默认值在定义包作用域中求值，每次构造重新求值；不能引用 `self` 或其他字段；
- `std.struct.decode` 不自动填充默认值，缺失字段仍然报错；
- `struct` 可直接声明方法，也可以只声明字段；inline 方法使用与 `impl Type`
  方法相同的 `func` 语法；
- `impl Type` 保留为补充手段，用于给同一类型追加更多方法；
- inline 方法与 `impl Type` 方法共享同一个方法命名空间；同一名字不能定义两次
  （inline / inline、inline / impl、impl / impl 都一样），重复时报
  `method repeated <name>`；`impl Type` 不能覆盖已有的 inline 方法；
- 方法第一个参数必须是显式 `self`；
- `self` 的类型隐式为当前结构体；
- 方法参数支持默认值，但 `self` 不能有默认值；默认值可以引用 `self` 和更早的参数；
- 方法通过实例调用：`p.length()`，调用时不传 `self`；
- 方法值可以提取：`let f = p.length; f()`；
- 方法值绑定提取时的结构体快照，之后修改原结构体不会影响它；
- 方法可以修改 `self` 的字段和下标，修改的是接收者副本，调用方原值不变；需要保留修改时返回新结构体；
- 结构体使用 copy-on-write 值语义；
- 字段和方法默认公开；名称以 `_` 开头的成员是“包私有”，定义所在包内的函数和方法可直接访问，其他包直接访问报 `private member`；`_` 不改变 struct literal、`std.meta`、序列化和 `std.ref.snapshot()` 的行为；
- 字段类型必须是已声明的类型；支持自引用，例如 `struct Node { value: int; next: Node?; }`；
  两个 `struct` 的普通值互递归字段不支持，需使用 `ref T?` / `weak T?`（见 5.12.3）；
- 普通值不允许创建环：`a.next = b; b.next = a;` 会报 `recursive value would create a cycle`；共享子结构（DAG）允许；使用 `ref` 字段的强引用环由 GC 回收，见 5.12.3；
- 字段可以保存 `Callable` / `function` 值，作为普通回调使用，不会自动绑定 `self`；
- 不支持继承、静态方法或动态添加方法；`std.ops` 定义的 `Add` / `Sub` / `Mul` /
  `Div` / `Mod` / `Equatable` / `Comparable` proto 对应的 `op_*` 方法可用于用户
  类型重载运算符：当左操作数是静态已知的 struct/enum 且定义了匹配方法时，`a + b`
  在类型检查阶段改写为 `a.op_add(b)`，`a == b` / `a != b` 改用 `op_eq`，
  `< <= > >=` 改用 `op_cmp` 的符号；内置类型仍走原有 fast path，泛型类型变量仍
  使用显式方法调用。唯一例外是构造函数，见 5.12.4；泛型 `struct` / `enum` /
  `proto` / 函数见“用户自定义泛型”；
- 内建容器的类型参数见变量类型标注章节。

#### 5.12.4 构造函数

`impl Type` 或 inline 方法中，**没有 `self` 且名为 `new`** 的函数是构造函数：

```text
struct Point {
  x: float;
  y: float;

  func new(x, y) {
    if (x < 0.0) { std.error.fail!("x must be >= 0"); }
    return Point { x: x, y: y };
  }
}

let p = Point.new(3.0, 4.0);
```

规则：

- 只能叫 `new`；其他无 `self` 方法仍报 `method requires self`；
- 返回类型隐式固定为 `Type`，**不能**写返回类型标注（`func new(...): Point` 报 `constructor return type is implicit`）；
- 只能通过类型名调用：`Point.new(...)`；`p.new(...)` 报方法不存在；
- 不能用于 `enum`，不能带装饰器；
- 构造函数返回普通的 struct 值（值语义）；目标类型是 `ref T` 时，构造函数调用和 `T { ... }`
  字面量会隐式包装为引用；已经持有 struct 值的变量必须用 `ref(expr)` 显式转换，见 5.12.3。

#### 5.12.1 方法装饰器

inline 结构体方法和 `impl` 方法都支持 `@expr` 装饰器：

```text
import std;
func trace(fn) {
  return func(...args) {
    std.console.write("enter");
    let result = fn(...args);
    std.console.write("exit");
    return result;
  };
}

struct Point {
  x: int;
  y: int;

  @trace
  func area(self, scale: int = 1) {
    return self.x * self.y * scale;
  }
}

let p = Point { x: 3, y: 4 };
p.area()      // enter / exit / 12
```

规则：

- `@expr` 放在 `struct` 内的方法或 `impl` 方法声明前，可以连续写多个；
- 支持 inline 结构体方法和 `impl Type` 中的方法；proto 默认方法也走同一套
  方法签名检查；
- 多个装饰器从下往上应用，`@a @b func m` 等价于 `a(b(m))`；
- 装饰器在 `struct` / `impl` 声明执行时应用一次，不随方法调用重复执行；
- 装饰器就是普通高阶函数，不新增 `decorator` 关键字；
- 装饰器表达式支持名称、成员访问、调用和下标；任意表达式请加括号，例如 `@(make_decorator(x))`；
- 装饰器必须返回 callable，否则在方法安装时报告 `expects callable`；
- 方法装饰器收到的是 unbound function，`self` 是第一个参数；推荐用 `...args` 转发；
- 装饰器可以修改参数，包括 `args[0]`（`self`），再调用原方法；
- 调用点不变：`p.area()`、`let f = p.area; f()`，proto 默认方法也走同一套方法查找；
- `std.meta.methods` / `std.meta.protocols` 看到的方法签名不变；
- generator 方法也支持装饰器：生成的 wrapper 是普通函数，直接返回装饰器链产生的
  generator；是否惰性由装饰器决定，与自由函数的 generator 装饰器一致。
  `next` / `for` 仍按 generator 协议驱动，迭代、发送值和 `close` / `defer`
  语义保持。

generator 方法装饰器示例：

```text
import std;
func trace(fn) {
  return func(...args) {
    std.console.write("enter");
    return fn(...args);
  };
}

struct Counter { n: int; }

impl Counter {
  @trace
  func items(self) {
    for (let i in std.utils.range(self.n)) {
      yield i;
    }
  }
}

for (let x in Counter { n: 3 }.items()) {
  std.console.write(x);
}
// enter / 0 / 1 / 2
```

装饰器也可以返回 generator 函数，在 yield 之间做过滤或限流；此时只有装饰器
自身的逐元素逻辑有额外开销，不会为每个元素多生成一层 wrapper。

方法装饰器的默认值由生成的 wrapper 解析，因此装饰器看到的是已经补全默认值的参数；默认值仍可引用 `self` 和更早的参数，并在每次调用时重新求值。

当前限制：

- 自由函数装饰器见 5.11.1；
- 不支持 `struct` / `enum` / `proto` 声明装饰器；
- 被装饰方法不能使用解构参数；
- 被装饰方法可以调用会挂起的 API；wrapper 会在当前 fiber 上一起挂起；
- 装饰器不能改变方法名或声明签名。

带参数的装饰器就是返回装饰器的普通函数：

```text
import std;
func retry(times: int) {
  return func(fn) {
    return func(...args) {
      let result = null;
      for (let i in std.utils.range(times)) {
        result = fn(...args);
      }
      return result;
    };
  };
}

impl Point {
  @retry(3)
  func area(self) { return self.x * self.y; }
}
```

#### 5.12.2 挂起方法

方法可以调用会挂起的 API：

```text
import std;
struct Client {
  host: string;
}

impl Client {
  func get(self, path: string) {
    return await std.http.get_async(self.host + path);
  }
}

let c = Client { host: "http://127.0.0.1:8080" };
let result = c.get("/api");
```

规则：

- 方法调用返回普通值；方法内部等待 task 时在当前 fiber 挂起；
- 方法值 `let f = c.get; f("/api")` 同样会挂起；
- 方法内部可以使用 `defer`、默认参数和可变参数；
- 默认值在方法体执行前求值；
- `self` 是接收者副本；字段中的 userdata 等共享句柄正常共享，普通字段修改不会自动回写调用方；
- enum 方法和 proto 默认方法同样适用，所有方法语义一致；
- 需要显式 task 句柄时使用 `launch c.get("/api")`，再 `task.wait()`；
- generator 方法可以挂起后 `yield`，类型仍为 `generator[T]`。

结构体类型可用于类型标注：

```text
import std;
let p: Point = Point { x: 1, y: 2 };

func show(p: Point) {
  std.console.write(p.x);
}
```

跨包类型：

```text
// package aa
export struct P { x: int; }

// main
import aa;
let p: aa.P = aa.make();

import aa as lib;
let q: lib.P = lib.make();
```

- 类型默认只在声明包内可见；`export struct` / `export enum` 后才能通过包路径引用；
- `export proto` 已移除；proto 名称按包解析，不使用 `export` 建立实现关系；
- 限定类型名使用 `.`；
- 未导出的类型不能通过 `aa.Hidden` 引用，但它的值仍能正常传递和调用方法；
- 其他包的类型只要方法签名匹配就满足 proto，不需要声明实现关系。

proto 定义接口：

```text
proto Drawable {
  func draw(self);
}
```

类型可以直接在 `struct` 内提供匹配方法，`impl Type` 也可以追加匹配方法：

```text
import std;
struct Point {
  x: int;
  y: int;
  func draw(self) {
    std.console.write("point");
  }
}

impl Point {
  func area(self) { return self.x * self.y; }
}
```

接口使用：

```text
func render(x: Drawable) {
  x.draw();
}

render(Point { x: 1, y: 2 });
```

规则：

- proto 可以包含方法签名和默认方法体，不包含字段或 proto 继承；
- 一致性是结构式的：方法名、参数个数、参数类型、`self` 接收者和返回类型都要匹配，不需要 `impl Proto for Type`；
- 没有默认体的签名必须由 inline 方法或 `impl Type` 方法匹配，否则不满足
  proto；
- inline 方法和 `impl Type` 的同名方法都覆盖 proto 默认方法；多个 proto
  提供同名默认方法而类型没有自己的实现时报冲突，需要在 `struct` 中直接实现，
  或在 `impl Type` 中显式实现；
- proto 方法声明不支持默认值和可变参数；inline 方法和 `impl Type` 方法可以
  额外提供默认值；
- enum 上的方法名不能与任意变体字段重名；
- proto 可以声明类型参数和默认方法体；不支持 proto 继承、关联类型和静态方法；`trait`、`impl Proto for Type`、`export proto` 和 `with` 协议简写均已移除；
- struct、enum 和 proto 名称共享类型命名空间，不能在同一个包中重名；
- 类型名按包注册，一个包对应一个源文件；不同包可以定义同名结构体或 proto；
- 未标注类型的方法调用按运行时能力查找；proto 标注和 `is Proto` 是结构式契约；跨包返回的结构体值仍可以通过字段和方法使用。

#### 5.12.3 `ref` / `weak` 与可选链

```text
import std;
struct Node {
  value: int;
  next: ref Node? = null;
  prev: weak Node? = null;
  func bump(self) { self.value = self.value + 1; }
}

let a = ref Node { value: 1 };
let b = ref Node { value: 2 };
a.next = b;
b.prev = a;
b.bump();
std.console.write(a.next.value);        // 2
std.console.write(b.prev?.value);       // 1
```

规则：

- `ref T` 是类型化、受 GC 管理的安全句柄；不支持地址运算、手动释放或裸指针；
- `T { ... }` 仍是普通值；只有 `ref T { ... }` 创建引用对象；
- 目标类型为 `ref T` 时，**新建**的 `T { ... }` 字面量和 `Type.new(...)` 构造函数调用会
  隐式包装；已经保存 struct 值的变量不会隐式包装，必须写 `ref(value)`（复制字段内容）
  或 `value as ref T`；
- `ref(expr)` 只接受 struct 值；`ref(ref_value)` 和 `ref(null)` 报类型错误；容器元素
  不做自动包装，`list[ref T]` 的元素需要写成 `ref(T { ... })`；
- 复制 `ref` 只复制句柄：`let c = a` 与原值指向同一对象；`a = b` 只重新绑定
  `a`；替换整个目标内容用 `a.* = T { ... }` 或 `std.ref.set(a, T { ... })`；
- 通过 `ref` 调用方法时 `self` 是句柄，方法内修改会持久化；普通值接收者仍是
  副本语义；
- `weak T` 不保活，保存 `{id, generation}`；目标回收后 generation 失效；
  `std.ref.upgrade(w)` 得到 `ref T?`；初始化 `weak T` 或 `weak T?` 时可直接使用
  `ref T` / `weak T` / `null`，运行时会转成弱引用；裸 struct 值不能赋给 `weak T`；
- `?.` 是通用可选字段访问：`a?.b` 在 `a` 为 `null`（包括失效弱引用升级失败）时
  返回 `null`，否则读取字段；可继续组合成员访问，例如 `b.prev?.value`；
  目前不支持 `?.()` 或 `?.[index]`；
- 两个不同类型互引用时应使用 `ref T?` / `weak T?`；普通值字段不支持前向互递归；
- 强引用环交给 GC 回收；普通 `struct` / `list` / `dict` 值环仍报
  `recursive value would create a cycle`；
- ref heap 是线程本地的；`ref` / `weak`（包括嵌套在容器、struct、enum 字段中）
  不能跨线程发送，需要显式 `std.ref.snapshot(r)` 得到值语义快照，或发送
  `std.arena` id / owner 线程消息。

### 5.13 枚举

```text
enum Event {
  UserMsg { text: string; };
  ToolResult { ok: bool; data: any; };
  Timeout;
}
```

构造：

```text
let a = Event.UserMsg { text: "hi" };
let b = Event.Timeout;
```

规则：

- 变体字段必须全部初始化；有默认值的字段可以省略；
- 未知字段、重复字段、字段类型不匹配都会报错；
- 无载荷变体直接写成 `Event.Timeout`；
- 变体字段支持默认值；所有字段都有默认值时允许 `Event.Variant {}`；
- 默认值在定义包作用域中求值，每次构造重新求值；不能引用 `self` 或其他字段；
- copy-with 目前只支持 struct，不支持 enum；
- 载荷字段只读：`a.text` 可读，`a.text = ...` 会报错；
- 字段访问按当前变体校验：`Event.Timeout.text` 报错；
- enum 体不声明方法；方法只能写在 `impl Event` 中；方法内 `self` 只读，修改状态时返回新 enum；
- enum 方法同样按结构式规则满足 proto：只要 `impl Event` 的方法签名匹配即可；`Event` 也能用于 `is` 和类型标注；
- 方法名不能与任意变体的字段重名；
- `std.type.kind_of(e)` → `"enum"`，`std.type.name(e)` → `"Event"`，`std.type.package_name(e)` → 包名；
- 类型标注：`let e: Event = Event.UserMsg { text: "hi" };`；
- 相等按 `def + variant + payload` 比较。

```text
enum Shape {
  Circle { r: int; };
  Rect { w: int; h: int; };
}

impl Shape {
  func area(self) {
    return match (self) {
      case Shape.Circle { r } => r * r;
      case Shape.Rect { w, h } => w * h;
    };
  }

  func draw(self) { return self.area(); }
}
```

`match` 变体模式：

```text
match (e) {
  case Event.UserMsg { text } => text;
  case Event.ToolResult { ok: true, data: d } => d;
  case Event.Timeout => "timeout";
  default => "other";
}
```

- 同一变体可以出现多个 arm，靠字段模式或守卫分流；
- 未列出的载荷字段忽略，写错字段名报错；
- `case Event.Timeout` 只匹配该变体；
- `case Event.ToolResult { ... }` 匹配该变体的任意载荷。

JSON：

```text
import std;
std.json.stringify(Event.UserMsg { text: "hi" })
// {"$enum":"Event.UserMsg","payload":{"text":"hi"}}

std.json.stringify(Event.Timeout)
// {"$enum":"Event.Timeout","payload":{}}
```

暂不支持：互递归 enum（自引用 enum 已支持）、enum 的 JSON 自动解码。enum 可以作为 dict/set key：载荷字段递归可哈希时自动哈希，也可以实现 `std.dict_key.DictHashable` 自定义 hash。

### 5.14 导出声明

只能在包中有实际意义：

```text
export let value = 1;
export const fixed = 2;
export func hello() { return "hi"; }
export struct Point { x: int; }

export x = 3;
```

形式：

```text
export let NAME = expr;
export const NAME = expr;
export func NAME(params) { ... }
export struct NAME { ... }
export enum NAME { ... }
export NAME = expr;
```

`export NAME = expr` 等价于导出可变的 `let` 绑定。
导出类型后，其他包可以用 `包名.类型名` 作为类型标注或 `is` 的右操作数。
`export` 是 contextual keyword，只在声明开头作导出修饰符；其他位置仍是普通
标识符，例如 `let export = 1;`。

## 6. 包和导入

源码层只有一种 module 机制：顶层目录中的 `module.skein`。不存在 Module v1，也没有旧目录包或兼容层。项目内的普通文件包不需要 module；需要跨项目复用时再组织成 module。

### 6.1 package

```text
package cc {
  export let value = 42;

  export func hello(name) {
    return "hi " + name;
  }

  func private_helper() {
    return 1;
  }
}
```

- 入口脚本的包固定是 `main`；`package main {}` 可以位于任意目录，也可以省略；
- `package name {}` 创建独立作用域；
- 入口脚本声明其他包名会报错；普通包文件不能直接作为入口运行；
- 被 `import` 的包名必须与所在文件夹名相同，且不能是 `main`；
- `main` 不能被 `import`；
- stdin / REPL 没有文件包身份，`package name {}` 仍可创建临时命名空间；
- 没有 `export` 的定义是包私有；
- 包块是独立作用域；导出值在加载时写入命名空间，导出函数保留包闭包；
- 包块本身不需要分号。
- `package` 是 contextual keyword，只在语句开头作包声明；其他位置仍是普通
  标识符，例如 `let package = 1;`。

### 6.2 import

```text
import aa.bb.cc;
import aa.bb;
import aa;
import aa.bb.cc as c;
import std as s;

import .sibling;        // 当前包目录
import ..common;        // 上一级目录
import @top.pkg;        // 项目根目录

import {answer} from util;              // 只绑定 answer
import {answer as a} from util;         // 绑定别名 a
import {Point, make} from @top.shapes;  // 值和导出类型都可选择
import {parse} from .jsonutil;
import {parse} from ..common;
import {parse} from "github.com/acme/util/json";
import {retry!} from util;              // 只导入宏 retry
import {retry! as r} from util;        // 宏别名 r，调用时写 r!(...)
```

- `import aa.bb.cc;` 绑定最后一个包名 `cc`；
- `import aa.bb;` 绑定 `bb`，子包通过 `bb.cc` 访问；
- `import aa;` 绑定 `aa`，子包通过 `aa.bb` 访问；
- `import aa.bb.cc as c;` 使用别名 `c` 绑定，后续通过 `c.value` 访问；
- `.name` 相对于导入语句所在文件目录；
- `..name` 相对于该目录的上一级；
- `import aa.bb` 的普通包基准是主脚本目录；
- `@name` 只从项目根目录解析，不回退到 `-I` 或环境变量；
- 项目根优先由从主脚本目录向上查找的 `skein.mod` 确定，其次兼容 `.skeinroot` 标记；都没有时使用主脚本目录（stdin 模式使用当前目录）；
- `project_root` 惰性解析：单文件脚本、只 import `std` 或只 import module 时不需要；
- `-I` / `SKEIN_PACKAGE_PATH` 只用于 module，不解析普通文件包；
- 普通文件包必须在 `project_root` 内；
- 裸 `std` 才是内置标准库；`.std`、`..std`、`@std` 都按文件系统包路径解析；
- `main` 不能被导入；`import main;` 和 `import main.*;` 会报错；
- 普通包文件不能声明 `package main {}`；
- 别名必须是普通标识符；`as` 只在别名分隔符位置是 contextual keyword，
  其他位置仍是普通标识符；
- import 语句需要分号；
- 包名绑定到当前作用域。
- `import {name} from pkg;` 只把选中的导出值或导出类型绑定到当前作用域，不绑定
  `pkg` 本身；需要 `pkg.name` 写法时仍要另写 `import pkg;`。
- 选择项可以写 `name as alias`；alias 是普通标识符，不能重复。
- 选择列表至少一项；重复名字、重复 alias、找不到导出名都会报错。
- `import {name!} from pkg;` 只导入该包用 `export macro` 发布的宏，可写
  `name! as alias` 后用 `alias!(...)` 调用。宏选择项不进入值/类型绑定或 bytecode，
  与同名的值选择项互不冲突；同一选择列表里 `name` 与 `name!` 不重复。
- 宏导入在解析期以 parse-only 方式读取包源码，不执行包代码；包内辅助宏随导出模板
  迁移，循环宏依赖会报错。外部 module 的引号路径暂不支持宏导入。syntax-only 工具
  不会执行或解析宏导入包。
- `from` 只在 `import { ... }` 之后、`importref` 之前是 contextual keyword；
  其他位置仍是普通标识符或字段名，例如 `let from = 7;`、
  `std.path.relative(from, to)`。
- check-only / lint / LSP 不执行被导入的包来验证选择项。
- `import` 是 contextual keyword，只在语句开头作导入声明；其他位置仍是普通
  标识符，例如 `let import = 1;`；
- `include` 同样是 contextual keyword，只在语句开头作声明包含；其他位置仍是
  普通标识符，例如 `let include = 1;`。

### 6.2.1 外部包（第三方 module）

```text
import "github.com/acme/util/json";
import "github.com/acme/util/json" as jsonutil;
```

- 带引号的 import 路径只用于 `skein.mod` 中 `require` 的第三方 module；本地包和 module 仍使用点号路径；
- 默认绑定最后一个 `/` 段（上例为 `json`）；非法标识符字符会替换为 `_`，也可用 `as` 指定别名；
- 路径按最长 `require` 前缀匹配；剩余段的第一段必须是 module 的公共 package 导出别名，后续段在导出目标下按文件路径解析；没有前缀匹配时直接报错，不会联网；
- 每个外部 module 的根目录必须有 `module.skein`，模块名与路径最后一段一致（`/vN` 路径取前一段）；
- `skein mod init [module/path]` 创建 `skein.mod`；`skein get <module/path>@<version>` 通过 git 克隆 tag，解析完整依赖图，写入 `require` 和 `skein.sum`；`skein mod verify` 校验缓存，`skein mod download` 预取，`skein mod tidy` 从直接依赖重算，`skein mod clean` 删除全局缓存（`--dry-run` 只预览）；`get --offline` 禁止联网；
- `skein get` 使用 MVS（最小版本选择）：遍历所有依赖的 `skein.mod`，同一 module path 选最高 semver 版本，结果写回主项目 `skein.mod`，非直接依赖标记为 `// indirect`；`skein.mod` 是最终完整构建列表，运行时只读它；
- `/vN`（如 `/v2`）是 module path 的一部分，用于并存不兼容 major 版本：版本 major 必须匹配 N，缓存路径与 import 都保持区分；匹配 `require` 前缀时 `/vN` 不会当作普通子包；
- 不写版本时 `skein get` 用 `git ls-remote --tags --refs` 选择最高 semver tag；`SKEIN_MODULE_URL` 可覆盖仓库 URL（单个 URL 或 `path=url,path=url` 映射，均支持 `{path}` / `{version}` 模板，测试/镜像用）；
- 默认缓存目录为 `~/.skein/mod`（Windows 为 `%LOCALAPPDATA%\skein\mod`），可用 `SKEINMODCACHE` 覆盖；`get` / `build` 使用项目锁、缓存共享锁和 `module@version` 模块锁，`mod clean` 使用缓存独占锁；`skein.mod` / `skein.sum` 以临时文件替换方式写入；
- `skein.sum` 使用 `h1:` dirhash（按相对路径排序的文件 SHA-256 清单再做 SHA-256/base64）；运行时校验缓存，哈希不符直接失败；
- import 是只读的：缺少 `require`、`skein.sum`、缓存或校验失败都是硬错误，运行时不会隐式 `get`；`lint` / `fmt` / `lsp` 不下载、不执行外部包。

### 6.2.2 include 声明包含

```text
include "shared/helpers.skein";
```

- 只在声明层允许（顶层或 `package {}` 内）；
- 只导入声明：`import`、`include`、`func`、`struct`、`enum`、`proto`、
  `impl`、`let` / `const`；
- 被包含文件可 `import std`；相对 import 以被包含文件目录为基准；
- 被包含文件不能声明 `package` / `module`，不能含顶层可执行代码；
- 默认 include-once，按 `(package, module, 规范化路径)` 去重；
- 检测循环并限制嵌套深度；
- 相对路径基于当前包含文件目录，允许 `..` 和绝对路径；
- 被包含声明继承包含者 package/module，`source` 指向被包含文件。

### 6.3 文件包目录约定

项目内的普通文件包和 module 内的包都使用文件包布局：每个可导入包必须是真实 `.skein` 文件：

```text
aa/
  bb.skein
  bb/
    cc.skein
```

```text
import aa.bb;
```

- 包块名只写叶子名：`aa/bb/cc.skein` 写 `package cc`；
- 项目内的普通文件包必须位于 `project_root` 内；module 内的文件包必须位于 module root 内；
- 子包根目录 = 包文件父目录 / 包文件 stem；
- `bb.cc` 需要 `aa/bb/cc.skein` 存在；
- 不支持 `<name>/<name>.skein`、`index.skein`、单文件目录或隐式命名空间容器；
- 直接 `import aa.bb.cc` 按文件路径解析，不要求中间包文件存在。

### 6.4 Module

Module 是唯一的模块机制；源码层不存在 Module v1 或兼容层。顶层目录包含 `module.skein` 时成为 module。module 内仍然只使用文件包：

```text
math/
  module.skein
  add.skein
  vector.skein
  internal/
    helpers.skein
```

manifest：

```skein
module math {
  export add.add;
  export vector.sum as sum;
  export internal.helpers.normalize as normalize;
  export package internal.helpers as helpers;
}
```

- `module` 名必须匹配目录名；
- `module` 只作为 `module.skein` manifest 的结构关键字；在 `.skein` 源码中不是
  保留字，可作为普通标识符；
- package 名必须匹配文件名（只写叶子名）；
- `export <path>.<symbol> [as alias]` 扁平化导出符号；
- `export package <path> [as alias]` 导出 package namespace；
- 只有 manifest 声明的符号/package 对 module 外部可见；
- 子目录 package 默认是 module 内部代码，必须显式提升；
- package 私有符号不会进入 module 公共 namespace；
- 外部不能 `import math.internal.helpers`，只能 `import math` 或使用公共 package 别名；
- module 内部使用普通相对导入；绝对 `import math` / `import math.helpers`
  也解析为公共 API，不能用于访问未导出的内部 package；
- module 内相对导入不能越过 module root；
- module 根目录不能包含 `<module>.skein` 或 `index.skein`；
- 禁止嵌套 `module.skein`；
- 直接运行 module 内文件按独立 `main` 入口处理；
- manifest 中的目标 package/符号不存在、别名重复、module 名不匹配都会报错；
- `std.type.package_name(x)` 返回 `math.add` 等完整包身份，`std.type.module_name(x)` 返回 `math`。

### 6.5 内置标准库 std

```text
import std;
```

`std` 是内置包，不需要文件系统目录，也不参与包目录名规则；`std` 名称保留，不能被源码包覆盖。

模块：

```text
import std;
std.list
std.tuple
std.pair
std.fn
std.iter
std.dict
std.json
std.log
std.string
std.bytes
std.encoding
std.unicode
std.regex
std.time
std.random
std.env
std.sys
std.crypto
std.password
std.db（可选）
std.cache（内嵌 Skein 源码包）
std.kv（内嵌 Skein 源码包）
std.compress
std.math
std.io
std.console
std.fs
std.process
std.worker
std.thread
std.type
std.utils
std.ref
std.meta
std.native
std.module
std.entry
std.net
std.http
std.tls（可选）
std.task
std.generator
std.result
std.error
std.enum
std.struct
std.ffi（可选）
std.fsm（内嵌 Skein 源码包）
std.set（原生实现）
std.deque（原生实现）
std.heap（原生实现）
std.route（内嵌 Skein 源码包）
std.auth（内嵌 Skein 源码包）
std.web（内嵌 Skein 源码包）
std.metrics（内嵌 Skein 源码包）
std.graph（内嵌 Skein 源码包）
std.arena（内嵌 Skein 源码包）
std.path（内嵌 Skein 源码包）
std.lru（内嵌 Skein 源码包）
std.dict_key（内嵌 Skein 源码包）
std.ops（内嵌 Skein 源码包）
std.traits（内嵌 Skein 源码包）
std.rpc（内嵌 Skein 源码包）
std.config（内嵌 Skein 源码包）
```

常用示例：

```text
import std;
std.math.sqrt(9)
std.math.sin(0)
std.math.min(3, 1, 2)
std.console.write("hello")
std.console.write_line("hello")
std.io.read(stream, 4096)
std.io.write_all(stream, data)
std.io.read_all(stream, {"limit": 16 * 1024 * 1024})
std.fs.read_text("data.txt")
std.fs.read_text("data.txt", {"encoding": "gbk"})
std.fs.write_text("data.txt", "中国", {"encoding": "gbk"})
std.regex.replace("[0-9]+", "a1b2", "#")
std.time.format(0, "%Y-%m-%d", true)
std.random.uuid()
std.env.get("HOME")
std.crypto.sha256("abc")
std.compress.gzip(std.bytes.from_string("x"))
std.process.command_status("true")
std.type.name(1)
std.net.resolve("localhost")

std.list.slice([1, 2, 3], 1)
std.list.slice([1, 2, 3], 1, 2)
std.list.contains([1, 2, 3], 2)
std.list.reverse([1, 2, 3])
std.list.sort([3, 1, 2])
std.list.sort([3, 1, 2], func(a, b) { return a - b; })
std.list.sort_by([{"n": 2}, {"n": 1}], func(p) { return p["n"]; })
std.list.sort_by(xs, key, {"desc": true})
std.list.sort_desc([3, 1, 2])
std.list.is_sorted([1, 2, 3])
std.list.append([1, 2], 3)
std.list.map([1, 2], func(x) { return x * 2; })
std.list.filter([1, 2, 3], func(x) { return x % 2 == 1; })
std.list.reduce([1, 2, 3], func(a, b) { return a + b; })

std.fn.compose(func(x) -> x + 1, func(x) -> x * 2)(5)
std.fn.pipe(func(x) -> x + 1, func(x) -> x * 2)(5)
std.fn.partial(func(a, b) -> a + b, 10)(5)
std.fn.always(7)()

std.iter.collect(std.iter.map([1, 2, 3], func(x) -> x * 2))
std.iter.collect(std.iter.filter(std.utils.range(0, 6), func(x) -> x % 2 == 0))
std.iter.collect(std.iter.take(std.utils.range(0, 100), 3))
std.iter.collect(std.iter.enumerate(["a", "b"]))
std.iter.for_each([10, 20], func(i, x) { std.console.write_line(str(i) + ":" + str(x)); })
std.iter.for_each({"a": 1}, func(k, v) { std.console.write_line(k + "=" + str(v)); })

std.dict.get({"a": 1}, "b", 0)
std.dict.keys({"a": 1, "b": 2})
std.dict.items({"a": 1, "b": 2})
std.dict.delete({"a": 1}, "a")
std.dict.merge({"a": 1}, {"b": 2})
std.dict.index_by([{"id": 1}, {"id": 2}], func(x) -> x["id"])
std.json.parse("{\"a\": 1}")
std.json.stringify({"a": 1, "b": [2, 3]})
std.string.join(["a", "b"], ",")
std.string.replace("a-b", "-", "_")
std.string.starts_with("hello", "he")
std.string.contains("hello", "ell")
std.string.repeat("ab", 2)
std.string.trim_start("  x")
std.bytes.hex(std.bytes.from_hex("00ff"))
std.encoding.decode(std.bytes.from_hex("d6d0"), "gbk")
std.encoding.encode("中国", "gbk")
std.encoding.supports("gb18030")
std.unicode.normalize("é", "nfc")
std.unicode.is_normalized("é", "nfc")
std.unicode.version()
```

排序：

```text
import std;
std.list.sort(xs, cmp = null)              // 数字/字符串，升序
std.list.sort_by(xs, key, options = null)  // options: {"desc": true}
std.list.sort_desc(xs)
std.list.is_sorted(xs, cmp = null)
```

- 稳定排序，返回新 list，不修改输入；
- 无 `cmp` 时元素必须全是数字、字符串、`char` 或 `byte`；
- `cmp` 返回 `< 0` / `0` / `> 0`；
- `sort_by` 的 key 必须返回数字、字符串、`char` 或 `byte`；
- `desc` 不破坏相等元素的原始顺序；
- 默认排序和 `sort_by` 中，`NaN` 永远排在最后（升序和降序都一样）。

列表算法：

```text
import std;
std.list.unique(xs[, key])          // 保序去重；key 省略时按值
std.list.unique_by(xs, key)         // 同 unique(xs, key)
std.list.group_by(xs, key)          // dict: key -> list
std.list.chunk(xs, n)               // [[...], [...], ...]
std.list.window(xs, n[, step])      // 滑动窗口，step 默认 1
std.list.zip(a, b, ...)             // [[a0, b0], ...]，取最短
std.list.top_k(xs, k, cmp = null)        // 排序后取前 k 个（O(n log k)）
std.list.binary_search(xs, value, cmp = null) -> {found, index}
```

- `unique` / `unique_by` 保留第一次出现的元素；`unique(xs)` 按值去重，`unique(xs, key)` / `unique_by(xs, key)` 按 key 去重；
- `group_by` 的 key 必须是合法 dict key（包括 tuple/pair、字段递归可哈希的 struct/enum 或实现 `std.dict_key.DictHashable` 的 struct/enum），结果 dict 保持首次出现顺序；
- `chunk` / `window` 的 `n` 必须 >= 1，`window` 的 `step` 必须 >= 1；
- `chunk` 最后一块可以不满；`window` 只返回完整窗口；
- `zip` 以最短输入为准，多余元素丢弃；
- `top_k` 不修改输入，`k` 必须 >= 0；有 `cmp` 时语义与 `sort` 一致；
- `binary_search` 要求输入已升序；返回 `{found, index}`，未找到时 `index` 是插入点；
- 空列表的 `binary_search` 返回 `{found: false, index: 0}`。

示例：

```text
import std;
std.list.unique([1, 2, 1, 3, 2])        // [1, 2, 3]
std.list.chunk([1, 2, 3, 4, 5], 2)      // [[1, 2], [3, 4], [5]]
std.list.window([1, 2, 3, 4], 2)        // [[1, 2], [2, 3], [3, 4]]
std.list.zip([1, 2], ["a", "b"])        // [[1, a], [2, b]]
std.list.top_k([5, 1, 4, 2, 3], 3)      // [1, 2, 3]
std.list.binary_search([1, 3, 5], 4)    // {found: false, index: 1}
```

`unique` / `unique_by` 在 key 可哈希（int/bool/string/char/byte/bytes/null）时使用哈希去重，O(n)；否则回退到 O(n²) 比较。`top_k` 使用 partial sort，O(n log k)，结果仍按升序排列。

编码转换：

```text
import std;
std.encoding.decode(bytes, encoding[, errors])  → string
std.encoding.encode(string, encoding[, errors]) → bytes
std.encoding.supports(encoding)                 → bool
```

支持的编码包括 `utf-8`、`ascii`、`latin-1`、`windows-1252`、`utf-16le`、
`utf-16be`、`utf-16`、`utf-32le`、`utf-32be`、`utf-32`、`gbk` / `cp936`、
`gb18030`。GBK 和 GB18030 使用内置码表，不依赖平台 iconv 或代码页。
`errors` 支持 `strict`、`replace`、`ignore`。

```text
import std;

let s = std.encoding.decode(std.bytes.from_hex("d6d0b9fa"), "gbk");
std.console.write(s);                                      // 中国

std.bytes.hex(std.encoding.encode("中国", "gbk"))  // d6d0b9fa
std.bytes.hex(std.encoding.encode("€", "gbk"))     // 80
std.bytes.hex(std.encoding.encode("€", "gb18030")) // a2e3
```

Unicode 归一化：

```text
import std;
std.unicode.normalize(text, form)      → string
std.unicode.is_normalized(text, form)  → bool
std.unicode.version()                  → string
```

`form` 支持 `nfc`、`nfd`、`nfkc`、`nfkd`。字符串归一化只在显式调用时发生，
字符串比较、拼接、下标和 `length()` 不会自动归一化。标识符按 NFC 归一化，不做 NFKC。

```text
import std;

let decomposed = std.encoding.decode(std.bytes.from_hex("65cc81"), "utf-8");
let composed = std.unicode.normalize(decomposed, "nfc");
std.bytes.hex(std.encoding.encode(composed, "utf-8"))  // c3a9

std.unicode.is_normalized(decomposed, "nfc")       // false
std.unicode.is_normalized(composed, "nfc")         // true
std.unicode.version()                              // "16.0.0"
```

正则表达式：

```text
import std;
std.regex.match(pattern, text[, flags])       → bool
std.regex.search(pattern, text[, flags])      → dict / null
std.regex.find_all(pattern, text[, flags[, limit]]) → list
std.regex.replace(pattern, text, replacement[, flags]) → string
std.regex.split(pattern, text[, flags])       → list
```

使用 PCRE2 语法，兼容常用 ECMAScript 写法；Unicode 码点转义使用 `\x{...}`（如 `\x{4f60}`），不是 `\uXXXX`。`flags` 支持 `i`（忽略大小写）、`m`（多行）和 `u`（Unicode 模式）。

```text
import std;
std.regex.match(".", "你", "u")               // true
std.regex.match("\\p{L}+", "中文", "u")        // true
std.regex.match("é", "É", "iu")               // true

let m = std.regex.search("(\\p{L}+)", "123中文456", "u");
m["text"]                                     // 中文
m["start"]                                    // 3（码点偏移）
m["end"]                                      // 5（码点偏移）
```

- 不带 `u` 时按 UTF-8 字节匹配，`search` / `find_all` 的 `start` / `end` 是字节偏移；
- 带 `u` 时按 Unicode 码点匹配，支持 `\p{...}`、Unicode 字符类和 Unicode 大小写折叠，`start` / `end` 是码点偏移；
- `u` 模式要求模式和文本是合法 UTF-8；
- `replace` 使用 `$1` / `${1}` 引用捕获组。

时间、随机数和编码工具：

```text
import std;
std.time.now() / now_ms() / monotonic_ms() / utc_offset()
std.time.format(timestamp[, format[, utc]])
std.time.parse(text[, format[, utc]])
std.time.sleep(ms)

std.random.seed(n)
std.random.int(min, max)
std.random.float()
std.random.bytes(n)
std.random.choice(list)
std.random.shuffle(list)
std.random.uuid()

std.encoding.base64_encode(bytes) / base64_decode(string)
std.encoding.url_encode(string) / url_decode(string)
std.crypto.sha256(data)
std.crypto.hmac_sha256(key, data)
std.compress.gzip(bytes) / gunzip(bytes)
std.compress.zlib(bytes) / unzlib(bytes)
std.compress.deflate(bytes) / inflate(bytes)
```

环境变量、目录、路径和进程：

```text
import std;
std.env.get(name[, default]) / has(name) / set(name, value)
std.env.unset(name) / all()
std.sys.args() / script() / executable()
std.sys.exit([code]) / is_main() / os_info() / capabilities()

std.fs.exists(path)                       → bool
std.fs.listdir(path[, options]) / mkdir(path[, options])
std.fs.remove(path[, options]) / rename(old, new[, options]) / stat(path[, options])
std.fs.copy(src, dst[, options]) / which(name) / glob(pattern[, options])
std.fs.mkdtemp([options])                 → string
std.fs.watch(path[, options])             → watcher
watcher.events([timeout_ms])              → list[dict]
watcher.events_async([timeout_ms])        → list[dict]
watcher.close()                           → bool
std.fs.cwd() / chdir(path)

std.process.run_command(command[, options]) → dict
```

`std.path` 是内嵌 Skein 源码包，不是 C++ builtin 模块，其 API 不列入内建函数
注册表，详见 [std.path](#stdpath)。宿主原生的 `std.fs.path_*` 已移除。

解释器选项必须写在脚本路径之前；脚本路径之后的参数原样进入
`std.sys.args()`（包括以 `-` 开头的参数）。`std.fs.exists` 返回 `bool`，
`std.fs.which` 找不到时返回 `null`；`std.fs.glob` 默认只支持最后一段路径中的
`*` / `?`，传 `{"recursive": true}` 支持 `**`。`mkdir` 的选项支持 `recursive`
和 `exist_ok`，`remove` 支持 `recursive` 和 `missing_ok`，`rename` 支持
`overwrite`，`copy` 支持 `recursive` 和 `overwrite`，`listdir` 支持 `absolute`
和 `sorted`，`stat` 返回 `kind` / `size` / `mtime_ns`。
`std.sys.exit(code)` 立即停止脚本并以 `code`（0–255）退出，适合命令行工具。
`std.sys.is_main()` 在入口 main 包（含 stdin/REPL）中返回 `true`，在被 import
的包中返回 `false`；用于 `if (std.sys.is_main()) { ... }` 形式的工具入口。

`std.process.run_command` 的 `options` 支持 `stdin`、`cwd`、`env`，返回
`{"status", "stdout", "stderr"}`，其中 stdout/stderr 是 `bytes`。
旧名 `std.process.run` 已移除；请使用 `run_command`。

长驻进程：

```text
import std;
std.process.spawn_command(file[, options]) → dict
std.process.spawn_pipe(command[, options]) → dict {process, io}
std.process.io(process_dict) → process_io
std.process.wait(process[, timeout_ms[, options]]) → int
std.process.kill(process[, signal])
std.process.close(process)
std.process.pid(process)
std.process.rss(process_or_pid) → int
std.process.children(process_or_pid) → list[int]
std.process.tree_rss(process_or_pid) → int
```

`rss` / `tree_rss` 返回字节数；已退出的进程句柄返回 `0`。

`options` 支持 `args`、`env`、`cwd`、`stderr`（`pipe` 或 `inherit`）。
`spawn_command` 返回包含 `pid`、`stdin`、`stdout`、`stderr` 和 `handle` 的 dict；
旧名 `std.process.spawn` 已移除；请使用 `spawn_command`；
四个流都支持 `std.io` 的同步和异步读写；`stderr = "inherit"` 时 `stderr` 为 `null`。

`std.process.spawn_pipe(command[, options])` 返回
`{"process": <spawn_command dict>, "io": <process_io>}`。`process_io` 只提供
字节 I/O（`write` / `flush` / `read_line` / `read_exact` / `close`），不再提供
`wait` / `kill` / `pid` / `process`，也不属于 `stream` 能力；生命周期控制通过
`process` 字段完成。`std.process.io(process_dict)` 借用现成进程 dict 的
`stdin` / `stdout`，返回纯 `process_io`。

`std.process.wait(process[, timeout_ms[, options]])` 超时默认只报
`std.process.wait timed out`，不会终止子进程；可随后显式 `kill` 再 `wait` 回收。
显式传 `{"terminate_on_timeout": true}` 才保留超时 SIGTERM 行为。

```text
import std;

let p = std.process.spawn_command("/bin/cat");
std.io.write_text(p["stdin"], "hello");
std.io.close(p["stdin"]);
std.bytes.to_string(std.io.read(p["stdout"], 4096))
std.process.wait(p)
std.process.close(p)
```

`std.io.stdin` / `std.io.stdout` / `std.io.stderr` 是标准流对象。

Worker 进程池：

```text
import std;
std.worker.pool(size, script[, options]) -> pool
std.worker.call(pool, method, args[, timeout_ms]) -> result
std.worker.map(pool, method, items[, timeout_ms]) -> list
std.worker.submit(pool, method, args) -> job
std.worker.wait(job[, timeout_ms]) -> result
std.worker.shutdown(pool)
std.worker.stats(pool) -> dict
```

worker 脚本使用 JSON Lines 协议，并先发送 ready 帧：

```text
import std;

std.io.write_all(std.io.stdout,
                 std.bytes.from_string("{\"ready\":true,\"version\":1}\n"));
std.io.flush(std.io.stdout);

while (true) {
  let line = std.io.read_line(std.io.stdin);
  if (line == null) { break; }

  let request = std.json.parse(std.bytes.to_string(line));
  let result = request["params"][0] + request["params"][1];
  let response = {"id": request["id"], "ok": true, "result": result};

  std.io.write_all(std.io.stdout,
                   std.bytes.from_string(std.json.stringify(response) + "\n"));
  std.io.flush(std.io.stdout);
}
```

主进程：

```text
import std;

let pool = std.worker.pool(4, "worker.skein");
std.result.unwrap(std.worker.call(pool, "add", [2, 3]))
std.worker.map(pool, "add", [[1, 2], [3, 4]])
std.worker.shutdown(pool)
```

`call` / `map` 的超时或 worker 崩溃会返回错误，并重启对应 worker。
当前协议是 JSON Lines，不支持原始 `bytes`。

JSON：

```text
import std;

let value = std.json.parse("{\"name\": \"alice\", \"tags\": [1, 2]}");
std.json.stringify(value)       // {"name":"alice","tags":[1,2]}

let r = std.json.try_parse("{bad}");
std.result.is_err(r)            // true
```

函数：

```text
import std;
std.json.parse(text)        → value
std.json.try_parse(text)    → result
std.json.stringify(value)   → string
```

`text` 可以是 `string` 或 `bytes`，HTTP body 可以直接传入。

```text
import std;
let data = std.json.parse(req["body"]);
std.http.respond(req, 200, {"Content-Type": "application/json"},
                 std.json.stringify({"ok": true}));
```

规则：

- JSON object 映射为 `dict`，key 一律是 `string`；array 映射为 `list`；
- number：在 int64 范围内的整数映射为 `int`，否则映射为 `float`；
- `true` / `false` / `null` 映射为 `bool` / `null`；
- `parse` 遇到非法 JSON 会报运行时错误，`try_parse` 返回 `result`；
- 重复 key 以最后一个为准；
- `stringify` 只接受 JSON 子集；object key 必须是 `string`，否则报错；
- `stringify` 拒绝 `bytes`、`function`、`userdata`、`result`、`error` 和 `NaN` / `Inf`；
- `struct` 编码为普通 object，`enum` 编码为 `{"$enum":"Type.Variant","payload":{...}}`，`char` 编码为单字符字符串，`byte` 编码为整数；
- 字符串按 UTF-8 校验并转义控制字符；JSON 的 `\u0000` 不支持；
- 嵌套深度上限为 512；
- 默认输出紧凑 JSON，并保持 dict 的插入序。

流式读写：

```text
import std;

let f = std.fs.open("data.bin", "r");
defer std.io.close(f);

std.io.readable(f)
std.io.writable(f)
std.io.seekable(f)

let chunk = std.io.read(f, 4096);       // bytes；EOF 为 null
let rest = std.io.read_all(f, {"limit": 16 * 1024 * 1024});
std.io.eof(f)
```

socket 异步流：

```text
import std;
let s = std.net.tcp_connect("127.0.0.1", 8080);

await std.io.write_text_async(s, "hello", {"timeout_ms": 1000});
let data = await std.io.read_async(s, 4096, {"timeout_ms": 1000});
std.io.close(s);
```

文件异步流：

```text
import std;
let f = std.fs.open("data.bin", "r");
let first = await std.io.read_async(f, 4096);
let rest = await std.io.read_async(f, 4096);
std.io.close(f)
```

标准流异步：

```text
import std;
let line = await std.io.read_line_async(std.io.stdin, {"timeout_ms": 1000});
await std.io.write_text_async(std.io.stdout, "ok\n");
await std.io.write_text_async(std.io.stderr, "warn\n");
```

带编码的文本文件：

```text
import std;
std.fs.read_text(path, options = {})        → string
std.fs.write_text(path, text, options = {})  → int
std.fs.append_text(path, text, options = {}) → int
```

`options` 的 `encoding` 使用 `std.encoding` 支持的编码名；`errors` 支持
`strict`、`replace`、`ignore`。写入函数返回实际写入的字节数。例如：

```text
import std;

std.fs.write_text("data-gbk.txt", "中国", {"encoding": "gbk"});
std.fs.read_text("data-gbk.txt", {"encoding": "gbk"})  // 中国
```

流函数：

```text
import std;
std.io.read(stream, max_bytes, options = {})       → bytes / null
std.io.read_exact(stream, size, options = {})      → bytes
std.io.read_all(stream, options = {})              → bytes
std.io.read_line(stream, options = {})             → bytes / null
std.io.read_text(stream, max_bytes, options = {})  → string / null
std.io.read_line_text(stream, options = {})        → string / null
std.io.write(stream, data, options = {})           → int
std.io.write_all(stream, data, options = {})       → int
std.io.write_text(stream, text, options = {})      → int
std.io.flush(stream)
std.io.close(stream)                               → bool
std.io.eof(stream)                                 → bool
std.io.readable(stream)                            → bool
std.io.writable(stream)                            → bool
std.io.seekable(stream)                            → bool
std.io.seek(stream, offset, options = {})          → int
std.io.tell(stream)                                → int
std.io.copy(src, dst, options = {})                → int
std.io.buffered(stream, options = {})              → stream
std.io.read_async(stream, max_bytes, options = {})  → bytes / null
std.io.read_exact_async(stream, size, options = {}) → bytes
std.io.read_all_async(stream, options = {})         → bytes
std.io.read_line_async(stream, options = {})        → bytes / null
std.io.read_text_async(stream, max_bytes, options = {}) → string / null
std.io.read_line_text_async(stream, options = {})   → string / null
std.io.write_async(stream, data, options = {})      → int
std.io.write_all_async(stream, data, options = {})  → int
std.io.write_text_async(stream, text, options = {}) → int
std.io.copy_async(src, dst, options = {})           → int
std.io.flush_async(stream, options = {})            → null
std.io.close_async(stream, options = {})            → bool
```

可选 `options`：`timeout_ms`、`limit`、`size`、`whence`、`encoding`、`errors`。

规则：

- EOF 返回 `null`；
- `write` / `write_all` / `write_async` / `write_all_async` 的 `data` 必须是 `bytes`，文本使用 `write_text` / `write_text_async`；
- `read_exact` 不足抛 `io.unexpected_eof`，编码错误抛 `encoding.error`；
- `read_all` 默认上限 16 MiB；
- `close` 幂等，返回是否实际关闭；
- `seek` / `tell` 只适用于可 seek 的流；
- `copy` 源在前、目标在后；
- `buffered` 同时提供读缓冲和写缓冲，`close` 会先 flush；
- 每个阻塞读/写/复制/flush/close API 都有对应的 `*_async` 版本；
- 文件、标准流和 socket 的异步 I/O 使用 libuv 线程池；
- 标准流 `*_async` 在 TTY 等不支持异步的平台上抛 `io.async_unsupported`，不静默退化为同步调用；
- `close(std.io.stdin)` / `close(std.io.stdout)` / `close(std.io.stderr)` 默认禁止，抛 `io.not_closable`；
- 同一流同时只允许一个异步操作；异步未完成时同步操作会报错；
- `write_async` 可能部分写入，返回实际写入字节数；
- buffered 流会代理底层流的异步读写；
- 文件、标准流和 socket 共用 `std.io`；
- 文件句柄的定位使用 `std.io.seek` / `std.io.tell`。

新增模块说明：

- `std.math`：数学函数与常量；
- `std.io`：文件、socket 与标准流的通用流式读写，导出 `stdin` / `stdout` / `stderr`；不再提供控制台辅助 API；
- `std.console`：控制台辅助，提供 `write`（不换行）、`write_line`（追加换行）和 `read_line`（从 stdin 读一行）；格式化使用 `std.string.format`；
- `std.fs`：整文件读写、目录与元数据操作；文件句柄 I/O 使用 `std.io`；
- `std.process`：命令执行、`command_status` / `run_command` / `spawn_command`；
- `std.worker`：JSON Lines 进程池；
- `std.json`：JSON 解析与序列化，object 映射为 `dict`；
- `std.websocket`：WebSocket 握手与帧编解码；
- `std.type`：`kind_of`、`name`、`module`、`source`；
- `std.meta`：只读类型反射，查询字段、变体、方法和 proto；
- `std.net`：同步和 task 形式异步的 TCP/DNS，底层使用 libuv；
- `std.http`：统一 HTTP/1.1 / HTTP/2 客户端和服务端，客户端支持 sync/task；
- `std.tls`：基于 OpenSSL 的同步 TLS 流包装（可选）；
- `std.task`：原生 task、等待、批量等待、取消和完成状态；
- `std.generator`：生成器的 `next` / `done` / `close`；
- `std.result`：result 值、错误检查和错误捕获；
- `std.error`：error 值和 `kind` / `message` 访问；
- `std.ffi`：可选的 libffi C ABI 调用。

TCP 示例：

```text
import std;

let s = std.net.tcp_connect("127.0.0.1", 8080);
std.net.tcp_send(s, "hello");
let data = std.net.tcp_recv(s, 4096);
std.console.write(std.bytes.to_string(data));
std.net.close(s);
```

网络函数签名：

```text
tcp_connect(host, port[, timeout_ms[, family]])        → tcp_socket
tcp_listen(host, port[, timeout_ms[, family]])         → tcp_listener
tcp_accept(listener[, timeout_ms])                     → tcp_socket
tcp_send(tcp, data[, timeout_ms])                      → int
tcp_recv(tcp, size[, timeout_ms])                      → bytes
resolve(host[, timeout_ms[, family]])
tcp_shutdown(tcp[, timeout_ms])                        → null
local_addr(socket)
tcp_peer_addr(tcp)
```

`timeout_ms = 0` 或省略表示不设置超时；正数表示一次调用的总超时时间，检查精度约 10ms。`family` 支持 `"any"`、`"ipv4"`、`"ipv6"`；`"any"` 使用解析结果中的第一个可绑定地址。

地址查询返回：

```text
{address: "127.0.0.1", port: 8080, family: "ipv4"}
```

`std.net` 同时提供同步接口和 `*_async` 异步接口；libuv 事件循环只在内部运行，不会作为对象暴露给脚本。

异步网络：

```text
tcp_connect_async(host, port[, timeout_ms[, family]]) → tcp_socket
tcp_listen_async(host, port[, timeout_ms[, family]])  → tcp_listener
tcp_accept_async(listener[, timeout_ms])              → tcp_socket
tcp_send_async(tcp, data[, timeout_ms])               → int
tcp_recv_async(tcp, size[, timeout_ms])               → bytes
resolve_async(host[, timeout_ms[, family]])           → list
tcp_shutdown_async(tcp[, timeout_ms])                 → null
```

```text
import std;

let tcp = await std.net.tcp_connect_async("127.0.0.1", 8080, 1000);
```

- 操作自身的 `timeout_ms` 和等待 `launch` task 的超时是两回事；
- `launch std.net.*_async(...)` 得到的 task 可 `cancel`，会取消底层网络操作；
- 多个 `launch` task 可以用 `std.task.wait_all` 并发等待；
- `std.net.close` 仍然同步。

Task 示例：

```text
import std;

let a = std.task.sleep(100);
let b = std.task.yield();

std.task.done(a)
std.task.wait(a)
std.task.wait_all([a, b])
```

Task 函数：

```text
sleep(ms)                  → task
yield()                    → task
in_fiber()                 → bool
scope(fn)                  → value
std.task.wait!(task[, timeout_ms])   → result
wait_all(tasks[, timeout_ms]) → list
cancel(task)               → bool
done(task)                 → bool
catch(task)                → result task
try_wait(task[, timeout_ms]) → result
try_wait_all(tasks[, timeout_ms]) → result
retry(factory[, options]) → result
timeout(task, timeout_ms) → result
rate_limit(rate, burst) → rate_limiter
acquire(limiter[, tokens]) → bool
bounded_parallel_map(items, limit, fn) → list[result]
```

`std.task.scope(fn)` 在子 task/fiber 中执行 `fn`，等待它和所有未 detach 的子任务，返回 `fn` 的结果；子任务失败会取消同 scope 其他任务并传播。

`std.task.yield` 是函数字段；单独的 `yield` 关键字用于生成器。`wait` 超时不会自动取消 task；需要显式调用 `cancel`。

task 是协作式调度的：只有运行事件循环时才会推进，例如 `wait`、`wait_all` 或同步网络调用期间。

目前 task 覆盖原生定时器、`launch` 启动的函数和 `std.net.*_async` 异步 I/O。

可靠性工具：

```text
import std;
std.task.retry(factory[, options]) -> result
std.task.timeout(task, timeout_ms) -> result
std.task.rate_limit(rate, burst)   -> rate_limiter
std.task.acquire(limiter[, tokens]) -> bool
std.task.bounded_parallel_map(items, limit, fn) -> list[result]
```

`retry` 每次调用 `factory()`；factory 可以直接返回值、返回 `result`，或返回 task。失败后按退避等待再试，最终失败返回最后一个 `err`。

options：

```text
attempts      总尝试次数，默认 3
delay_ms      首次等待毫秒数，默认 0
backoff       退避倍数，默认 2.0
max_delay_ms  单次等待上限，0 表示不限制
retry_on      错误 kind 字符串或列表；省略表示所有错误都重试
```

`timeout` 等价于带超时的 `try_wait`，超时返回 `err`，不会自动取消 task。

`rate_limit(rate, burst)` 返回共享的限流器；`acquire` 阻塞到拿到令牌为止。rate 是每秒补充的令牌数，burst 是上限。

`bounded_parallel_map` 最多同时运行 `limit` 个 task，结果按输入顺序返回，每个元素是 `result`；单项失败不会中断其他项。

### HTTP/1.1

客户端：

```text
import std;

let r = std.http.get("http://127.0.0.1:8080/api");

r["status"]
r["headers"]["content-type"]
std.bytes.to_string(r["body"])
```

带 headers / timeout：

```text
import std;
let r = std.http.get("http://127.0.0.1:8080/api", {
  "headers": {"Accept": "application/json"},
  "timeout_ms": 1000
});
```

POST 和自定义方法：

```text
import std;
let r = std.http.post("http://127.0.0.1:8080/items", "hello", {
  "headers": {"Content-Type": "text/plain"}
});

let d = std.http.request("DELETE", "http://127.0.0.1:8080/items/1");
```

async 客户端：

```text
import std;
let r = await std.http.get_async("http://127.0.0.1:8080/api");
let p = await std.http.post_async("http://127.0.0.1:8080/items", "hello");
let d = await std.http.request_async(
    "DELETE", "http://127.0.0.1:8080/items/1");
```

HTTPS 同步客户端：

```text
import std;
let r = std.http.get("https://example.com/", {
  "tls": {"ca_path": "/etc/ssl/certs/ca-certificates.crt"}
});
```

HTTPS 同步服务端：

```text
import std;
let s = std.http.listen_tls("127.0.0.1", 8443, "cert.pem", "key.pem");
let req = std.http.accept(s, 5000);
std.http.respond(req, 200, {"Content-Type": "text/plain"}, "secure");
std.http.close(s);
```

HTTP/1.1 服务端：

```text
import std;
let s = std.http.listen("127.0.0.1", 8080);
let req = std.http.accept(s, 5000);

std.http.respond(req, 200, {
  "Content-Type": "text/plain"
}, "hello " + req["path"]);

std.http.close(s);
```

async 服务端：

```text
import std;
let s = std.http.listen("127.0.0.1", 8080);
let req = await std.http.accept_async(s, 5000);
await std.http.respond_async(req, 200, {"Content-Type": "text/plain"},
                             "hello " + req["path"]);
std.http.close(s);
```

协议升级（Upgrade）：

客户端：

```text
import std;
let r = std.http.get(url, {
  "upgrade": true,
  "headers": {"Upgrade": "websocket"}
});

if (r["upgraded"]) {
  std.io.write_text(r["socket"], "hello");
  std.bytes.to_string(std.io.read(r["socket"], 4096));
  std.io.close(r["socket"]);
}
```

服务端：

```text
import std;
let req = std.http.accept(s, 5000);
let stream = std.http.upgrade(req, {"X-Test": "yes"});

std.io.write_text(stream, "hello");
std.bytes.to_string(std.io.read(stream, 4096));
std.io.close(stream);
```

- `upgrade: true` 时客户端使用独立连接，不进入 keep-alive 连接池；
- 服务端返回 `101` 时，响应 dict 包含 `"upgraded": true` 和 `"socket"`；
- `std.http.upgrade(request[, headers])` 发送 `101 Switching Protocols` 并返回原始 stream；
- 升级后的读写使用 `std.io`；
- `upgrade` 只适用于 HTTP/1.1；`protocol: "http2"` 时显式报错，HTTP/2 extended CONNECT 尚未实现。

WebSocket：

```text
import std;
std.websocket.connect(url[, options])          → ws
std.websocket.connect_async(url[, options])    → ws
std.websocket.accept(request)                  → ws
std.websocket.send(ws, data[, timeout_ms])     → bool
std.websocket.send_async(ws, data[, timeout_ms]) → bool
std.websocket.receive(ws[, timeout_ms])        → message
std.websocket.receive_async(ws[, timeout_ms])  → message
std.websocket.ping(ws[, data])                 → bool
std.websocket.close(ws[, code[, reason]])      → bool
```

客户端：

```text
import std;
let ws = std.websocket.connect("ws://127.0.0.1:8080/");

std.websocket.send(ws, "hello");

let msg = std.websocket.receive(ws);
std.console.write(msg["type"] + ": " + msg["data"]);

std.websocket.close(ws);
```

服务端：

```text
import std;
let req = std.http.accept(s, 5000);
let ws = std.websocket.accept(req);

let msg = std.websocket.receive(ws);
std.websocket.send(ws, "echo:" + msg["data"]);
std.websocket.close(ws);
```

消息 dict：

```text
text   → {"type": "text", "data": string}
binary → {"type": "binary", "data": bytes}
pong   → {"type": "pong", "data": bytes}
close  → {"type": "close", "code": int, "reason": string}
```

规则：

- 支持 `ws://` 和 `wss://`；
- 客户端发出的帧自动 masking，服务端发出的帧不 masking；
- 自动回复 ping；
- 支持分片消息重组；
- 单条消息默认上限 16 MiB；
- `send` 对 string 使用 text 帧，对 bytes 使用 binary 帧；
- `close` 发送 close 帧并关闭底层 stream；
- 目前只支持 HTTP/1.1 WebSocket 握手，不支持 HTTP/2 extended CONNECT。

统一 server 入口（唯一服务端 API）：

```text
std.http.server(config) → HttpServer
```

`std.http.server(config)` 是惰性的：构造时只创建并配置 listener，不会立即接受
请求。除 `serve()` / `join()` 会隐式启动外，必须显式调用 `start()` 才会开始
服务。构造后立即可用 `listener` / `strategy` / `protocol` / `capabilities()`
和启动前的 `stats()`；池内 worker 的统计指标要等 `start()` 后才会出现在
`stats()` 中。

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "protocol": "auto",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) {
    return {
      "status": 200,
      "headers": {"Content-Type": "text/plain"},
      "body": "hello " + req["path"]
    };
  },
  "limits": {"max_requests": 100}
});
srv.start();
```

配置形状：

```text
{
  "model": "fiber" | "threads" | "processes",   // 默认 "fiber"
  "strategy": "auto" | "dispatch" | "reuse_port", // 默认 "auto"
  "protocol": "auto" | "http1" | "http2",       // 默认 "auto"
  "listen": {"host", "port"},
  "socket": listener,                            // 或 "listener"
  "handler": func(req) {...},                    // fiber 模型
  "entry": {"script", "func"},                   // threads / processes 模型
  "workers": N,
  "tls": {"cert_path", "key_path", "client_ca_path", "client_auth", "alpn", "certs"},
  "limits": {
    "max_requests", "max_per_connection", "idle_timeout_ms",
    "max_connections", "max_header_bytes", "max_headers", "max_body_bytes",
    "handler_timeout_ms", "worker_timeout_ms", "h2_max_concurrent_streams",
    "stream_request_body", "on_request_body"
  },
  "require": [...],
  "on_unsupported": "error" | "warn" | "501",
  "options": {...}
}
```

先选 `model`，再选 `strategy`，最后选 `protocol`：`"auto"` 策略在支持
`reuse_port` 的平台解析为 `reuse_port`，其他平台解析为 `dispatch`；
`protocol: "auto"` 用 TLS ALPN / 明文 h2c 探测选择协议，`"http1"` 强制
HTTP/1.1，`"http2"` 要求 `model: "fiber"` 或 `strategy: "reuse_port"`。
`threads` / `processes` 模型用 `entry.script` 导出的 `handle(req)`（可用
`entry.func` 改名），`fiber` 模型用内联 `handler`。

方法：`start()` / `serve()`（等于 `start()` + `join()`）/ `join([timeout_ms])` /
`stop()` / `shutdown([timeout_ms])` / `stats()` / `capabilities()`；字段：
`model` / `strategy` / `protocol` / `served` / `started` / `listener` /
`config`。

handler 接收 request dict，返回 response dict；等待期间其他连接或 stream
可以继续处理，同一个连接支持 keep-alive。`limits.max_requests` 默认 0
（不限制），`max_per_connection` 默认 100（0 表示不限制），
`idle_timeout_ms` 默认 0，`handler_timeout_ms` 默认 0（task handler 超时
返回 504 JSON）；达到限制后关闭连接，`join()` / `shutdown()` 返回已处理
请求数。

函数：

```text
import std;
std.http.request(method, url[, options])
std.http.get(url[, options])
std.http.post(url[, body][, options])
std.http.request_async(method, url[, options])
std.http.get_async(url[, options])
std.http.post_async(url[, body][, options])
std.http.request_many(requests[, options])
std.http.request_many_async(requests[, options])
std.http.server(config) → HttpServer
std.http.listen(host, port[, timeout_ms])
std.http.listen_tls(host, port, cert_path, key_path[, timeout_ms[, options]])
std.http.accept(server[, timeout_ms])
std.http.accept_async(server[, timeout_ms])
std.http.respond(request, status[, headers[, body]])
std.http.respond_async(request, status[, headers[, body]])
std.http.upgrade(request[, headers])
std.http.cookies(response)
std.http.read_body(request)
std.http.close(server_or_request)
std.http.json_response(status, value[, headers])
std.http.json_error(status, code, message[, details])
std.http.set_cookie(name, value[, options])
```

流式 body：

```text
import std;
func parts() {
  yield "hello";
  yield "world";
}

let sent = std.http.post(url, {"body_stream": parts()});

let received = std.http.get(url, {
  "on_body": func(chunk) {
    std.console.write(std.bytes.to_string(chunk));
  }
});
```

- `body_stream` 必须是生成器，逐块产生 string/bytes；
- 使用 `body_stream` 时请求使用 `Transfer-Encoding: chunked`；
- `body` 与 `body_stream` 不能同时设置；
- `on_body` 逐块接收响应 body，响应 dict 的 `body` 为空；
- 使用流式 body 时不会自动重试；
- `max_body_bytes` 默认 16 MiB，对 `on_body` 同样生效。

服务端流式响应：

```skein
import std;
func parts() {
  yield "hello";
  yield "world";
}

let srv = std.http.server({
  "model": "fiber",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) { return {"status": 200, "body_stream": parts()}; }
});
srv.start();
```

- 统一 server 的响应 dict 支持 `body_stream`；
- `std.http.respond` 的 body 参数也可以是生成器；
- HTTP/1.1 使用 `Transfer-Encoding: chunked`；
- HTTP/2 使用 data provider。

服务端请求 body 流式回调：

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) { return {"status": 200, "body": "ok"}; },
  "limits": {"on_request_body": func(chunk) {
    std.console.write(std.bytes.to_string(chunk));
  }}
});
srv.start();
```

- `limits.on_request_body` 逐块调用，设置后 handler 的 `req["body"]` 为空；
  需要完整 body 时应在回调中自行累积；
- HTTP/2 多 stream 的 body 回调可能交错；未设置时仍整体读取请求 body；
- `limits.max_body_bytes` 同时限制流式请求 body。

handler 拉取请求 body：

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) {
    let body = "";
    let chunk = std.http.read_body(req);
    while (chunk != null) {
      body = body + std.bytes.to_string(chunk);
      chunk = std.http.read_body(req);
    }
    return {"status": 200, "body": body};
  },
  "limits": {"stream_request_body": true}
});
srv.start();
```

- `stream_request_body` 为 `true` 时，handler 在请求 headers 到达后立即执行；
- 此时 `req["body"]` 为空，使用 `std.http.read_body(req)` 逐块拉取；
- 请求 body 结束时 `std.http.read_body` 返回 `null`；
- 不能与 `on_request_body` 同时设置；
- HTTP/1.1 下未读完 body 就返回响应会关闭连接；
- HTTP/2 下未读取的 body 会被丢弃；
- `protocol: "auto"` / `"http2"` 的统一 server 使用相同配置。

请求 dict：

```text
method, path, target, query, cookies, headers, header_values,
body, http_major, http_minor, socket, request_id, client_ip,
forwarded_for, forwarded_proto
```

- `path` 不含 query string，原始目标在 `target`；
- `query` / `cookies` 是解析后的 dict；重复 query 参数变成 list；
- `header_values` 保留重复 header；
- `request_id` 来自合法的 `X-Request-Id` 或自动生成；
- `client_ip` 默认等于 `remote_addr`，代理头单独放在
  `forwarded_for` / `forwarded_proto`。

启用 `stream_request_body` 后请求 dict 还包含 `body_reader`。

响应 dict：

```text
status, status_text, headers, body, http_major, http_minor
```

响应 dict 还可以使用 `body_stream` 代替 `body`。`headers` 的值可以是
string 或 string list；list 会写成多个同名 header，例如多个 `Set-Cookie`。
服务端会自动补充 `X-Request-Id`。

JSON helper：

```text
import std;
std.http.json_response(status, value[, headers]) -> response
std.http.json_error(status, code, message[, details]) -> response
```

限制：

- 支持 `http://` 和 `https://`；
- `https://` 支持同步和 task-returning 客户端/服务端；
- `std.http` 是唯一客户端入口，通过 `options.protocol` 选择 HTTP/1.1 或
  HTTP/2；`std.http.server` 用同名选项选择服务端协议；
- 所有响应都带 `protocol`：HTTP/1.1 为 `"http/1.1"`，HTTP/2 为 `"h2"`；
- 连接池按实际协议隔离，同一 origin 不会跨协议复用连接；
- 复用连接失败时，幂等方法（GET/HEAD/OPTIONS/TRACE）会自动用新连接重试一次；
- `std.http.server` 支持服务端 keep-alive；
- `std.http.accept` / `respond` 仍是一次连接一个请求；
- 默认整体读取请求和响应 body；可用 `body_stream` / `on_body` 流式处理；
- 客户端 `options` 还支持 `upgrade`，仅用于 HTTP/1.1 协议升级；
- `max_body_bytes` 默认 16 MiB；
- 同名 header 在 dict 中只保留最后一个；
- `std.http` 客户端和服务端都提供同步和 task-returning 接口。

协议选择：

```text
import std;
let r = std.http.get(url, {"protocol": "auto", "decompress": true});
```

| `protocol` | 行为 |
| --- | --- |
| `auto`（默认） | HTTPS 先用 ALPN 协商；HTTP 先按 HTTP/1.1 请求，失败后再探测 h2c 并以 HTTP/2 重试 |
| `http1` | 强制 HTTP/1.1 |
| `http2` | 强制 HTTP/2；HTTPS 未协商出 `h2` 时报错，HTTP 使用 h2c prior knowledge |

- HTTPS 的 `auto` 探测只建立独立连接，不会重复发送业务请求；
- HTTP 的 `auto` 首次失败后才探测 h2c；h2c 服务会在处理 HTTP/1.1 字节前拒绝
  连接，因此重试不会重复执行非幂等请求；探测结果按 origin 缓存；
- `body_stream` 是一次性生成器，`auto` 不会在失败后重试；h2c 流式上传需显式
  指定 `protocol: "http2"`；
- `http1` 下传 `settings` 或 `max_connections` 会报错；
- `http2` 下传 `follow_redirects`、`max_redirects` 或 `upgrade` 会报错；
- HTTP/2 不支持自动重定向，避免静默忽略选项；
- `std.http.close(handle)` 保持不变，用于关闭句柄持有的底层 socket。

重定向：

```text
import std;
let r = std.http.get(url, {
  "follow_redirects": true,
  "max_redirects": 5
});
```

- `follow_redirects` 默认 `false`；
- `max_redirects` 默认 5，`0` 表示不跟随；
- 支持 `301` / `302` / `303` / `307` / `308`；
- `303` 和 `301/302` 的 POST 会改为 GET 并丢弃 body；
- `307` / `308` 保留方法和 body；
- `Location` 支持绝对 URL、`//host/path`、`/path`、`?query` 和相对路径；
- 跨 origin 重定向会删除 `Authorization` / `Cookie`；
- 重定向时删除 `Host`、`Content-Length`、`Transfer-Encoding`、`Connection`、`Upgrade`；
- `body_stream` 无法重放：`301/302/303` 会丢弃 body，`307/308` 会报错；
- 仅 HTTP/1.1 支持；`protocol: "http2"` 时这些选项会报错。

Cookie：

```text
import std;
let jar = {};

let r = std.http.get(url, {"cookie_jar": jar});
let cookies = std.http.cookies(r);

let next = std.http.get(url + "/next", {"cookie_jar": jar});
```

- `cookie_jar` 是普通 dict，可跨请求复用；
- 自动读取响应中的 `Set-Cookie`；
- 自动发送匹配 domain / path / secure / expires 的 `Cookie`；
- `Max-Age=0` 会删除对应 cookie；
- 用户显式提供 `Cookie` header 时不会覆盖；
- `std.http.cookies(response)` 返回解析后的 cookie 列表。

cookie dict：

```text
name
value
domain
path
secure
http_only
max_age
expires
same_site
host_only
```

- HTTP/1.1 与 HTTP/2 的单请求和 `request_many` 都支持自动 cookie jar；
- 两种协议的响应都提供 `set_cookie`，可用 `std.http.cookies` 解析。

压缩：

```text
import std;
let r = std.http.get(url, {"decompress": true});
std.console.write(std.bytes.to_string(r["body"]));
```

- `decompress` 默认 `false`；
- 开启后自动添加 `Accept-Encoding: gzip, deflate, br`（取决于构建支持）；
- 自动解码 `Content-Encoding`；
- 支持 `gzip`、`deflate`、`br`；
- 解码后响应带 `"decompressed": true`；
- 删除响应 header 中的 `Content-Encoding`，并更新 `Content-Length`；
- 不能与 `on_body` 同时使用；
- 同步和 task-returning 客户端都支持；
- 构建选项 `-DSKEIN_ENABLE_COMPRESSION=OFF` 可关闭；
- HTTP/1.1 与 HTTP/2 的单请求和 `request_many` 都支持自动解压。

资源限制：

客户端：

```text
import std;
let r = std.http.get(url, {
  "max_header_bytes": 65536,
  "max_headers": 100,
  "max_body_bytes": 1048576
});
```

服务端：

```text
import std;
let s = std.http.listen("127.0.0.1", 8080);

s["max_header_bytes"] = 65536;
s["max_headers"] = 100;
s["max_body_bytes"] = 1048576;
s["max_connections"] = 100;
```

- 超过限制时请求失败或连接关闭；
- `max_connections = 0` 表示不限制；
- `std.http.accept` / `accept_async` 也使用 server dict 中的限制；
- HTTP/2 的 `max_header_bytes` 映射为 `settings.max_header_list_size`；
  `max_headers` 保留给 HTTP/1.1；
- `settings` 和 `max_connections` 仅在 `protocol: "http2"` 下有效。

统一客户端 API：

```text
import std;
std.http.request(method, url[, options])          → response
std.http.get(url[, options])                      → response
std.http.post(url[, body[, options]])             → response
std.http.request_async(method, url[, options])     → dict
std.http.get_async(url[, options])                 → dict
std.http.post_async(url[, body[, options]])        → dict
std.http.request_many(requests[, options])        → list
std.http.request_many_async(requests[, options])   → list[dict]
std.http.close(handle)
```

客户端示例：

```text
import std;
let a = std.http.get("https://example.com/", {
  "headers": {"Accept": "text/plain"},
  "tls": {"verify": true, "ca_path": "/etc/ssl/certs/ca-certificates.crt",
          "cert_path": "client-cert.pem", "key_path": "client-key.pem"}
});

std.console.write(str(a["status"]) + " " + a["protocol"]);
std.console.write(std.bytes.to_string(a["body"]));

let b = std.http.post("https://example.com/echo", "payload",
                      {"protocol": "http2"});
let c = await std.http.get_async("https://example.com/async");
```

批量并发请求：

```text
import std;
let responses = std.http.request_many([
  {"url": "https://example.com/a"},
  {"url": "https://example.com/b", "method": "POST", "body": "payload"},
  {"url": "https://example.com/c", "method": "PUT", "body": "x"}
], {"protocol": "http2"});

let responses2 = await std.http.request_many_async([
  {"url": "https://example.com/d"},
  {"url": "https://example.com/e", "method": "DELETE"}
]);
```

- 返回列表顺序与输入顺序一致；
- 每个请求项支持 `url`、`method`、`headers`、`body`、`body_stream`、`on_body`；
- `options` 中的 `cookie_jar` / `decompress` 分别应用到每个请求项的 URL / path；
- HTTP/2 要求所有请求属于同一 origin，并在单连接上并发提交多个 stream；
- HTTP/1.1 使用多个连接并发，结果同样按输入顺序返回，不承诺单连接复用。

服务端（统一入口）：

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "protocol": "http2",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) {
    return {
      "status": 200,
      "headers": {"Content-Type": "text/plain"},
      "body": "h2 " + req["method"] + " " + req["path"]
    };
  },
  "limits": {"max_requests": 100}
});
srv.start();
```

规则：

- `protocol: "http2"` 的 `http://` 使用 h2c prior knowledge；
- `protocol: "http2"` 的 `https://` 通过 TLS ALPN 协商 `h2`，未协商成功会报错；
- 客户端 `auto` 在 HTTPS 上按 ALPN 结果选择协议，在明文上先走 HTTP/1.1、
  失败后探测 h2c 并重试；
- 统一 server 的 `protocol: "auto"` / `"http2"` 支持 h2c / TLS 服务端；
- flow control 由 nghttp2 管理：大 body 在 `initial_window_size` 较小时通过 WINDOW_UPDATE 推进；
- 服务端 draining 时会等待响应 body 发送完成后再发送 GOAWAY；
- 客户端允许在响应完成前收到 GOAWAY，只要对应 stream 已被处理；
- `stream_request_body` + `read_body` 与客户端 `on_body` / `body_stream` 形成双向背压；
- priority/weight 交给 nghttp2 默认调度，当前未暴露显式权重 API；
- 默认整体读取请求和响应 body；可用 `body_stream` / `on_body` 流式处理；
- `max_body_bytes` 默认 16 MiB；
- request dict 额外包含 `connection_id`，便于标识所属连接；
- 支持 `body_stream` 生成器流式发送请求 body；
- 支持 `on_body` 回调流式接收响应 body；
- 服务端响应 dict 支持 `body_stream` 流式发送；
- task-returning 服务端 handler 可在多个 stream 之间并发执行；
- 客户端 `options` 支持 `headers`、`body`、`body_stream`、`on_body`、`timeout_ms`、`max_body_bytes`、`tls`；
- 服务端 handler 接收 request dict，返回 response dict；
- 每个请求在独立 fiber 中执行，task-returning handler 可以跨 stream 并发；
- 每个客户端连接也在独立 fiber 中处理，多个连接可以并发服务；
- 达到 `max_requests` 后进入 graceful drain：停止接受新连接和新 stream，已启动的 handler 会继续完成并发送响应；
- 达到 `max_per_connection` 后关闭当前连接，未处理的 stream 由客户端按幂等规则重试；
- `max_requests = 0` 表示总请求数不限制；
- `max_per_connection` 默认 100，`0` 表示不限制；
- `idle_timeout_ms` 默认 0，表示不设置连接空闲超时；
- `limits.handler_timeout_ms` 默认 0；超时的 task handler 会返回 504 JSON；
- 同步和 task-returning 客户端分别按协议复用对应连接池；
- HTTP/2 的 task 请求可以共享同一连接并并发执行；
- HTTP/2 的 `request_many` / `request_many_async` 在单连接上并发提交多个 stream；
- 收到 GOAWAY 或共享连接失败时，task 幂等请求会换新连接重试一次；
- 使用 `body_stream` / `on_body` 的请求不自动重试。

HTTP/2 SETTINGS 与 flow control：

客户端：

```text
import std;
let a = std.http.get(url, {
  "protocol": "http2",
  "settings": {"initial_window_size": 1048576}
});
```

服务端（统一入口）：

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "protocol": "http2",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": func(req) { return {"status": 200, "body": "ok"}; },
  "limits": {"h2_max_concurrent_streams": 100}
});
srv.start();
```

支持的设置项：

```text
max_concurrent_streams   // > 0
initial_window_size      // 1 .. 2147483647
max_frame_size           // 16384 .. 16777215
max_header_list_size     // > 0
enable_push              // 仅客户端，bool
```

- 未设置时使用 nghttp2 默认值；
- 统一 server 通过 `limits.h2_max_concurrent_streams`（默认 16）设置服务端的
  `max_concurrent_streams`；
- 客户端 `settings` 参与连接池 key，不同 settings 不会错误复用同一连接；
- 批量请求在提交前会等待服务端 SETTINGS，避免超过服务端并发 stream 限制；
- `initial_window_size` 可以用于调大单 stream 流控窗口。

### TLS

```text
import std;
std.tls.client(stream, server_name[, options]) → tls_stream
std.tls.server(stream, cert_path, key_path[, options]) → tls_stream
std.tls.alpn(tls_stream)                       → string
std.tls.reused(tls_stream)                     → bool
std.tls.peer_subject(tls_stream)               → string
std.tls.server_name(tls_stream)                → string
```

客户端：

```text
import std;
let socket = std.net.tcp_connect("127.0.0.1", 8443, 1000);
let tls = std.tls.client(socket, "example.com", {
  "verify": true,
  "ca_path": "/etc/ssl/certs/ca-certificates.crt",
  "alpn": ["h2", "http/1.1"]
});

std.io.write_text(tls, "hello");
std.bytes.to_string(std.io.read(tls, 4096));
std.io.close(tls);
```

服务端：

```text
import std;
let listener = std.net.tcp_listen("127.0.0.1", 8443);
let client = std.net.tcp_accept(listener, 5000);
let tls = std.tls.server(client, "cert.pem", "key.pem");
let data = std.io.read(tls, 4096);
std.io.write_all(tls, data);
std.io.close(tls);
std.net.close(listener);
```

选项：

```text
verify          // 客户端默认 true
ca_path         // 客户端 CA 文件
cert_path       // 客户端证书（mTLS）
key_path        // 客户端私钥（mTLS）
client_ca_path  // 服务端校验客户端证书的 CA 文件
client_auth     // none / optional / required
alpn            // 客户端/服务端 ALPN 列表
session_reuse   // 客户端会话复用，默认 true
certs           // 服务端 SNI 证书列表
```

路径型 option 规则：`ca_path`、`cert_path`、`key_path`、
`client_ca_path`、SNI `certs[]` 条目、`std.http.server` 的 TLS 路径、
`std.log.new` 的 `path` 与 `shared_state_path` 都是本地文件路径，按调用线程的
cwd 解析。非字符串抛 `fs.invalid_path`，文件不存在抛 `fs.not_found`，
权限不足抛 `fs.permission`；URI、`std.config` 的配置键路径和 HTTP request
`path` 不属于本地路径，不做解析。

服务端 SNI：

```text
import std;
let tls = std.tls.server(client, "default-cert.pem", "default-key.pem", {
  "certs": [
    {"server_name": "api.example.com", "cert_path": "api.pem",
     "key_path": "api-key.pem"},
    {"server_name": "*.example.com", "cert_path": "wild.pem",
     "key_path": "wild-key.pem"}
  ]
});
```

- 精确匹配优先，其次匹配单层通配符，最后回退默认证书；
- 证书/私钥文件变化会重建全部上下文，失败时保留旧证书；
- `std.http.listen_tls` 使用相同的 `certs` 选项。

`std.tls.alpn(tls)` 返回协商出的 ALPN：

```text
import std;
std.tls.alpn(tls)          // "h2" / "http/1.1" / ""
std.tls.reused(tls)        // 是否复用会话
std.tls.peer_subject(tls)  // 对端证书 CN
std.tls.server_name(tls)   // 服务端收到的 SNI
```

- 服务端默认启用会话缓存和 TLS ticket；
- 客户端进程内按 server name 缓存 resumable 会话，最多 64 条；
- OCSP / 吊销检查遵循当前操作系统的信任库和 OpenSSL 默认策略，
  Skein 不实现自定义 OCSP 拉取或 stapling。

规则：

- 默认校验证书和主机名；
- TLS 流实现 `std.io` 接口；
- TLS 流支持 `std.io.read_async` / `write_async`；
- TLS 握手在包装时同步完成；
- 服务端 ALPN 会按服务端列表选择第一个客户端也支持的协议；

### launch / task

```text
import std;

func fetch(port) {
  let tcp = await std.net.tcp_connect_async("127.0.0.1", port, 1000);
  let data = await std.net.tcp_recv_async(tcp, 4096, 1000);
  std.net.close(tcp);
  return data;
}

let a = launch fetch(8080);
let b = launch fetch(8081);

let da = a.wait();
let db = b.wait();
```

规则：

- 普通函数可以直接调用会挂起的 API，并在当前 fiber 上隐式挂起；
- `launch` 创建新 task 并立即返回 `task[T]`，不阻塞、不自动 `.wait()`；
- `launch` 作用于其后的完整调用链：`launch make().get()` 启动的是
  `make().get()`；`launch f().wait()` 解析为 `launch (f().wait())`，
  不会先 launch 再 wait。需要“启动后等待”请写 `await f()` 或
  `(launch f()).wait()`；
- `t.wait()` 等待并返回值；`std.task.wait(t)` 是同包命名空间函数形式，
  `std.task.wait!` 展开为 `t.wait()`；
- `std.task.wait!(t)` 是 `t.wait()` 的内置宏糖；`await f()` 等价于
  `std.task.wait!(launch f())`，即启动调用并立即等待；
- 多个 task 可以先 `launch`，再分别 `wait()`，从而并发执行；
- task 内部错误会变成 task 失败，在 `wait()` 处抛出；
- `t.try_wait()` 返回 `result[T]`，可在不抛出的情况下检查结果；
- `yield` 不用于 task；主动让出使用 `std.task.yield()`；
- 使用 Boost.Context 提供有栈协程。

旧的 `async` 函数颜色与 `await` 任意表达式写法已移除。当前 `await` 是
表达式起始 contextual 语法：只接受调用表达式，表示“启动子 fiber 并立即等待”，不引入函数
颜色，也不等待任意 task 表达式（后者用 `std.task.wait!(t)`）：

```text
import std;
// 旧写法不再解析
// async func old_fetch(port) { return await ...; }

func fetch(port) {
  let socket = await std.net.tcp_connect_async("127.0.0.1", port, 1000);
  return socket;
}

let socket = await fetch(8080);
let t = launch fetch(8081);
let other = std.task.wait!(t);
```

生成器：

```text
import std;

func numbers() {
  yield 1;
  yield 2;
  yield 3;
}

let g = numbers();

std.generator.next(g)
std.generator.next(g)
std.generator.next(g)
std.generator.next(g)
std.generator.done(g)
```

规则：

- 函数体中出现 `yield` 时，该函数自动成为生成器；
- 第一次 `std.generator.next` 才开始执行函数体；
- `std.generator.next(g[, value])` 返回 `{done: bool, value: ...}`，第一次 `next` 的发送值会被忽略；
- `yield;` 等价于 `yield null;`；
- `yield` 恢复时返回 `next(value)` 发送的值；
- `return` 的返回值作为结束时 `{done: true, value: ...}` 的 value；
- 可以直接 `for (let x in generator)`；
- `std.generator.close(g)` 关闭生成器并执行 `defer`；
- 挂起生成器被直接丢弃且仍有待执行 `defer` 时，会打印 warning，但不会执行清理；
- 提前 `break` 出 `for (let x in g())` 时，临时生成器会被丢弃并触发 warning；需要清理时先绑定变量并 `defer std.generator.close(g)`；
- 未开始的生成器调用 `close` 不会执行函数体；
- 已结束的生成器调用 `close` 返回 `false`；
- `close` 期间 `defer` 抛出的 `fail` 会传给调用方，可被 `on error` / `std.result.capture` 捕获；
- 正在运行的生成器不能关闭自己；
- 不提供 `std.generator.throw`；生成器内部错误使用 `fail`，调用方使用 `on error` / `std.result.capture`；
- 生成器依赖 Boost.Context 提供的有栈协程。

生成器可以直接迭代：

```text
import std;
for (let x in numbers()) {
  std.console.write(x);
}
```

向生成器发送值：

```text
import std;
func echo() {
  let x = yield 1;
  yield x + 1;
}

let g = echo();
std.generator.next(g)       // {done: false, value: 1}
std.generator.next(g, 10)   // {done: false, value: 11}
```

关闭生成器：

```text
import std;
func worker() {
  defer std.console.write("cleanup");
  yield 1;
  std.console.write("not reached after close");
}

let g = worker();
std.generator.next(g)
std.generator.close(g)      // cleanup，返回 true
std.generator.done(g)       // true
std.generator.next(g)       // {done: true, value: null}
```

错误传播：

```text
import std;
func broken() {
  std.error.fail!(std.error.new("io", "generator boom"));
  yield 1;
}

let g = broken();
let v = std.generator.next(g) on error(e) {
  std.console.write(std.error.kind(e));    // io
  std.console.write(str(e));               // generator boom
  std.error.recover!(0);
};
```

没有 `std.generator.throw`。需要从外部注入错误时，用 `next(g, error)` 发送一个 `error` 值，生成器内部再显式 `fail` 它：

```text
import std;
func worker() {
  let signal = yield 1;
  if (signal is error) {
    std.error.fail!(signal);
  }
  yield 2;
}

let g = worker();
std.generator.next(g)

let v = std.generator.next(g, std.error.new("cancel", "stop")) on error(e) {
  std.console.write(std.error.kind(e));    // cancel
  std.console.write(str(e));               // stop
  std.error.recover!(0);
};
```

生成器内部错误使用 `fail`，调用方用 `on error` 或 `std.result.capture` 恢复。

Result 示例：

```text
import std;

let r = std.result.capture(func() {
  return std.net.tcp_connect("127.0.0.1", 1, 100);
});

std.result.is_err(r)
std.result.error(r)
```

task 错误恢复：

```text
import std;
let t = launch std.net.tcp_connect_async("127.0.0.1", 1, 1000);
let r = std.task.catch(t).wait();
std.result.is_err(r)
```

Result 函数：

```text
import std;
std.result.ok(value)
std.result.err(message)
std.result.is_ok(result)
std.result.is_err(result)
std.result.unwrap(result)
std.result.unwrap_or(result, default)
std.result.value(result)
std.result.error(result)
std.result.capture(fn)

std.error.new(kind, message)
std.error.new(message)
std.error.kind(error)
std.error.message(error)
```

规则：

- `result` 和 `error` 是独立类型；
- `ok(result)` 为真，`err(result)` 为假；
- `std.result.error(result)` 返回 `error` 值，`str(error)` 返回消息；
- `fail` 和 `std.result.err` 会把普通值包装成 `error`；
- `capture` 捕获同步 `fail` 和运行时错误，不打印错误；
- `std.result.unwrap` 在 `err` 时通过 `fail` 抛出；
- `std.task.catch(task)` 返回总会以 result 完成的 task；
- `std.task.catch(task).wait()` 可以恢复 task 失败；
- `std.task.try_wait` / `try_wait_all` 是同步 result 等待；
- `on error` 捕获显式 `fail`、运行时错误和 `result.err`，并对 `result.ok` 解包。

defer：

```text
import std;
func work() {
  let h = std.fs.open("x", "w");
  defer std.io.close(h);
  ...
}
```

规则：

- 块级或函数级作用域退出时执行；
- LIFO；
- 支持 return / break / continue / 运行时错误；
- 没有其他错误时，defer 内的错误会继续向外传播；
- 已有错误正在展开时，原错误优先，defer 错误以 `error in defer: ...` 报告；
- defer 表达式只能引用在 defer 之前已经声明的局部变量、参数或 upvalue；
  引用同一函数/代码块中后续才声明的同名局部会报编译错误；
- 顶层 `defer` 不允许；
- 生成器正常结束会执行 defer；
- `std.generator.close(g)` 会执行生成器的 defer；
- 直接丢弃挂起生成器不会执行脚本级 defer；如果仍有待执行 defer，会打印 warning。

声明式 FFI 绑定：

```text
extern "c" lib shape from "./libshape.so" {
  type Point {
    x: f64;
    y: f64;
  }

  type PointPtr = *Point;

  callback Compare(a: i32, b: i32) => i32;

  func point_len(p: Point) => f64;
  func point_new(x: f64, y: f64) => Point;
  func sort(base: *Point, n: usize, cmp: Compare);

  const POINT_MAX: i32 = 16;
}

shape.point_len({"x": 1.0, "y": 2.0});
shape.POINT_MAX;
```

块内条目用 `;` 结束，返回类型箭头是 `=>`；声明 lowering 到 manifest，
运行时等价于 `std.ffi.open(path, manifest)`。

函数可以带所有权注解：

```text
func point_new(x: f64, y: f64) => *Point owns "point_free";
func point_destroy(p: *Point) consumes p;
func point_sort(base: *Point, n: usize, cmp: Compare) retains cmp;
```

- `owns "free_fn"`：返回的指针由绑定自动释放；
- `consumes p`：参数所有权转移给 C，之后脚本再访问会报错；
- `retains cb`：C 保存该回调/指针，绑定保持其存活。

FFI 示例：

```text
import std;

let lib = std.ffi.open("libm.so.6");
std.ffi.call(lib, "cos", "f64", ["f64"], [0.0])
std.ffi.close(lib)
```

FFI 支持的类型：

```text
void i8 u8 i16 u16 i32 u32 i64 u64 f32 f64
cstring bytes buffer usize isize
```

`bytes` 作为输入参数时，FFI 会复制脚本 bytes 的内容并传 `const void *`。
`buffer` 是 FFI 管理的原生内存，可作为 C 的输出缓冲区。

```text
import std;
let buf = std.ffi.buffer(1024);
let n = std.ffi.call(lib, "shim_read", "i64",
                     ["buffer", "usize"], [buf, 1024]);
let data = std.ffi.buffer_bytes(buf, n);
std.ffi.buffer_free(buf);
```

`buffer` 相关函数：

```text
import std;
std.ffi.buffer
std.ffi.buffer_len
std.ffi.buffer_bytes
std.ffi.buffer_free
```

`bytes` / `buffer` 不能直接作为 `std.ffi.call` 的返回类型；二进制输出请使用 `buffer` 或 C shim 返回字符串/句柄。

`bytes` 传递的是调用期间的临时副本，C 侧不能保存该指针。
`buffer` 的容量和写入边界由调用方保证，C 侧越界写入会破坏内存。

`u64` / `usize` 返回值必须在脚本有符号 64 位整数范围内，否则 `std.ffi.call` 报错。

限制：

- 只支持 C ABI 边界（C 库或 `extern "C"` 导出）；不支持 C++ ABI；
- 拒绝 packed/bitfield、union、柔性数组、匿名 struct/union、
  `long double`、`_Complex`、`__int128`、平台不支持的调用约定，以及
  `aligned` / `vector_size` / `mode` 等影响布局的属性；
- 变参函数通过 `std.ffi.call_variadic` 显式传入变参类型；
- `stdcall` / `fastcall` 通过 manifest 的 `calling_convention` 指定；
- `ffi.call_async` 不可取消、没有超时，必须在 fiber 内调用（`await`），当前 fiber 会挂起直到 C 返回；
  可能挂死的调用应放到外部进程；
- 旧名 `ffi.call_task` 已删除；`*_async` 是必须通过 `launch` / `await` 调用的普通函数；
- 网络和 FFI 错误是运行时错误，可以通过 `on error` 或 `std.result.capture` 捕获；
- Ctrl-C 或超时中断时，`accept` / `recv` 保留 socket，`connect` / `send` 关闭当前 socket；
- `std.net` 暂不支持 TLS、HTTP；
- `std.net.*_async` 的 `timeout_ms` 是操作自身超时，等待 `launch` task 的超时是等待超时；
- 普通函数可以挂起和恢复；可用 `launch` 把函数作为独立 task 启动；
- `std.task.wait` / `wait_all` 超时不会自动取消 task，需要显式 `cancel`；
- `std.result.capture` 捕获同步 `fail` 和运行时错误；task 使用 `std.task.catch`；
- `defer` 只允许在函数或代码块内；
- 直接丢弃挂起的生成器不会执行脚本级 defer，但会打印 warning；
- task 和生成器使用 Boost.Context 提供的有栈协程；
- DNS 超时依赖 libuv 取消系统解析请求，极端情况下可能延迟返回。

原有全局函数仍可使用，作为兼容别名保留；新代码建议优先使用 `std.*`。

### 状态机 std.fsm

`std.fsm` 是**内嵌 Skein 源码包**：源码在 `lib/std/fsm.skein`，构建时嵌入二进制，`import std.fsm;` 即可使用，不需要安装额外文件。

```text
import std;
import std.fsm;

let m = fsm.define(0, func(state, event) {
  return state + event;
});

let ctx = m.start();
std.console.write(ctx.state);            // 0

ctx = m.step(ctx, 1);
ctx = m.step(ctx, 2);
std.console.write(ctx.state);            // 3

std.console.write(fsm.history(ctx));     // [0, 1, 3]

ctx = fsm.undo(ctx);
std.console.write(ctx.state);            // 1

ctx = fsm.redo(ctx);
std.console.write(ctx.state);            // 3

ctx = m.run(ctx, [1, 2, 3]);
std.console.write(ctx.state);            // 9
```

API：

```text
fsm.define(initial, step, on_transition = null) -> Machine
m.initial()                    -> any
m.start()                      -> Context
m.step(ctx, event)             -> Context
m.run(ctx, events)             -> Context
fsm.history(ctx)               -> list
fsm.undo(ctx)                  -> Context
fsm.redo(ctx)                  -> Context
fsm.snapshot(ctx)              -> dict
fsm.restore(snap, decode = null)    -> Context
```

规则：

- `step` 是纯函数 `(state, event) -> next_state`；
- `Machine` 的 `initial` / `start` / `step` / `run` 满足 `fsm.MachineApi`，包级同名函数已移除；
- `define` 的第三个参数可选，是 `on_transition(from, event, to)` 回调；
- 如果初始状态是 enum 或 struct，`step` 返回值必须保持同一类型，否则 `std.error.fail!("step must return ...")`；
- `Context` 是值，可以赋值、传参、比较；
- `history` 包含初始状态和每一步的状态；
- `undo` / `redo` 是线性的；`undo` 之后再 `step` 会清空 redo，形成新分支；
- `snapshot` 返回普通 dict，可 JSON 序列化；`restore` 会重建历史并校验；
- 枚举状态在 JSON 往返时通过 `std.enum.decode` 自动恢复；
- struct 状态可传解码回调：`fsm.restore(snap, func(v) { return std.struct.decode(v, "S"); })`；
- `ctx._history` / `ctx._head` / `ctx._redo` 是内部字段，不要依赖；
- 非法 `step` 会 `std.error.fail!("step must be callable")`，非法回调会 `std.error.fail!("on_transition must be callable")`。

性能提示：单步 `step` 每次都会为值语义复制历史表，O(history)/次；`run` 在单次调用内复用同一份历史，整体 O(events)，`history` 为 O(n)。线性撤销/重做适合中小规模，超长历史请等待原生 fsm 实现。

### std.ref

```text
import std;
std.ref.set(target, value)   // 替换整个 ref 目标内容
std.ref.upgrade(weak)        // weak T? -> ref T?；目标已回收时返回 null
std.ref.snapshot(value)      // 递归得到不含 ref / weak 的普通值快照
```

`std.ref.snapshot` 可用于 channel payload；`ref` / `weak`（含嵌套）不能直接
跨线程发送。ref heap 严格线程本地，GC 在 safepoint 回收强引用环并使弱引用
失效。详见 5.12.3。

### std.meta

```text
import std;
std.meta.type_info(type)                -> dict
std.meta.fields(type)                   -> list
std.meta.variants(type)                 -> list
std.meta.methods(type)                  -> list
std.meta.protocols(type)                -> list
std.meta.implements(type, protocol_name) -> bool
std.meta.has_type(type)                 -> bool
```

`std.meta` 是只读类型反射。`type` 可以是 struct / enum 实例、内建类型的值，
或类型名字符串（支持 `module.Type`）。`kind_of` 返回的 `struct` / `enum` /
`method` 等是运行时 kind，不是类型名，不能传给 `std.meta`；应使用
`std.type.name(value)` 或字符串。

字符串参数始终按类型名解释：`std.meta.type_info("Hello")` 查找名为
`Hello` 的类型；要查询 string 类型本身，请写 `std.meta.type_info("string")`。

```text
import std;

struct Point { x: int; y: int = 0; }
impl Point {
  func moved(self, dx: int, dy: int = 0) {
    return Point { x: self.x + dx, y: self.y + dy };
  }
}

let info = std.meta.type_info("Point");
info["kind"];                  // "struct"
info["name"];                  // "Point"
info["module"];                // "main"
info["fields"][0]["name"];     // "x"
info["fields"][1]["has_default"]; // true
info["methods"][0]["name"];    // "moved"
info["methods"][0]["params"];  // ["int", "int"]，不包含 self
info["methods"][0]["has_defaults"]; // true
```

`type_info` 的返回结构：

```text
{
  "kind": "struct" | "enum" | "proto" | "builtin",
  "name": "Point",
  "module": "main",
  "source": "main",
  "exported": true,
  "fields": [ ... ],
  "variants": [ ... ],
  "methods": [ ... ],
  "protocols": [ ... ]
}
```

字段描述：

```text
{
  "name": "x",
  "type": "int",
  "nullable": false,
  "readonly": false,
  "has_default": false
}
```

enum 变体字段的 `readonly` 为 `true`。变体描述：

```text
{
  "name": "UserMsg",
  "fields": [ ... 字段描述 ... ]
}
```

方法描述中的 `params` 不包含 `self`，是调用时显式传入的参数类型。

规则：

- `fields` / `variants` / `methods` / `protocols` 对不适用的类型返回空列表；
- 只查询**已加载且可见**的类型：当前包/当前源文件中的类型可见；其他包的
  类型必须 `export`。不可见类型在 `type_info` 等函数中报
  `type X is not visible`，`has_type` 返回 `false`；
- 值形式的参数同样受可见性约束，不能用隐藏类型的值绕过；
- 未限定类型名跨包同名时报歧义，使用 `pkg.Type`；
- 内建类型使用 `kind = "builtin"`，例如 `"str"` 规范化为 `"string"`，
  `"func"` 规范化为 `"function"`；
- 内建类型的内建类型名包括 `any` / `int` / `float` / `number` / `bool` /
  `string` / `char` / `byte` / `bytes` / `list` / `dict` / `deque` / `heap` /
  `set` / `function` / `builtin` / `null` / `userdata` /
  `result` / `error`；
- `method` / `native` / `class` / `struct` / `enum` 是运行时 kind，
  不是类型名；
- `has_type` 对未知类型返回 `false`；其他函数对未知类型报错；
- `protocols` / `implements` 按结构式签名匹配返回满足的 proto；`implements` 要求 proto 名已知，未知 proto 报错；
- 不返回值默认值，只提供 `has_default` 标记。

### std.enum

```text
import std;
std.enum.decode(value)                          -> enum
std.enum.decode(value, type_name)               -> enum
std.enum.decode(value, options)                 -> enum
std.enum.decode(value, type_name, options)      -> enum
std.enum.tag(value)                             -> string
std.enum.tag(type_name, variant_name)           -> string
```

`decode` 把 `std.json.parse` 得到的 `{"$enum":"Event.UserMsg","payload":{...}}` 还原成枚举值；嵌套枚举会递归还原。输入不是枚举对象时报错。

```text
import std;
enum Event { UserMsg { text: string; }; }
let e = std.enum.decode(std.json.parse(
  std.json.stringify(Event.UserMsg { text: "hi" })
));
```

可选类型名用于校验 tag 并消除跨包同名歧义：

```text
import std;
std.enum.decode(value, "aa.Event")
std.enum.decode(value, "aa.Event", {"defaults": true})
```

`options` 当前支持：

```text
{"defaults": true}
```

`defaults: true` 时，载荷中缺失且有默认值的字段会在声明包作用域中重新求值；
可空字段缺失时填 `null`。不传 options 时保持原有行为。



`tag` 返回 `module.Enum.Variant` 形式的规范字符串，丢弃载荷：

- 同一变体的不同载荷得到同一个 tag；
- 不同 enum 类型即使变体名相同，tag 也不同；
- tag 是普通字符串，可直接作 dict key、写进 JSON；
- 无实例时可用 `std.enum.tag("Event", "UserMsg")` 或跨包 `std.enum.tag("aa.Event", "UserMsg")`。

```text
import std;
enum E { A { n: int; }; B; }
std.enum.tag(E.A { n: 1 })   // "main.E.A"
std.enum.tag(E.A { n: 2 })   // "main.E.A"
std.enum.tag(E.B)            // "main.E.B"
std.enum.tag("E", "A")        // "main.E.A"
```

### std.struct

```text
import std;
std.struct.decode(value, type_name)                 -> struct
std.struct.decode(value, type_name, options)        -> struct
std.struct.decode(value, "aa.Point")               -> 跨包
```

schema 驱动解码：JSON 保持普通 object，类型由调用方提供。

```text
import std;
struct Point { x: int; y: int; }

let p = std.struct.decode({"x": 1, "y": 2}, "Point");
std.console.write(p);          // Point { x: 1, y: 2 }
```

`options` 当前支持：

```text
{"defaults": true}
```

`defaults: true` 时，缺失且有默认值的字段会在声明包作用域中重新求值。
默认值每次 decode 都重新计算，可能有副作用；求值失败或类型不匹配时报错。

```text
import std;
struct Config {
  host: string = "localhost";
  port: int = 80;
}

let c = std.struct.decode({"port": 8080}, "Config", {"defaults": true});
std.console.write(c.host);     // localhost
std.console.write(c.port);     // 8080
```

规则：

- `value` 必须是 dict；
- 未知字段、类型不匹配报错；
- 没有 `defaults` 时，缺字段报错；
- 有 `defaults` 时，缺失字段优先使用声明默认值；
- 可空字段 `T?` 缺失时填 `null`；
- 嵌套 struct / enum 递归解码，`defaults` 同样作用于嵌套字段；
- 递归 struct 依赖 JSON 深度限制；
- 跨包类型写成 `module.Type`；
- `std.json.stringify` 的输出格式不变，不引入 `$struct` 标签。

### std.lru

`std.lru` 是内嵌 Skein 源码包（`lib/std/lru.skein`），需要 `import std.lru;`：

```text
lru.new(capacity)              -> Lru
lru.get(lru, key[, default])   -> {lru, found, value}
lru.peek(lru, key[, default])  -> {lru, found, value}
lru.put(lru, key, value)       -> {lru, evicted}
lru.delete(lru, key)           -> {lru, removed}
lru.has(lru, key)              -> bool
lru.keys(lru)                  -> list
lru.values(lru)                -> list
lru.size(lru)                  -> int
lru.capacity(lru)              -> int
lru.clear(lru)                 -> Lru
```

`Lru` 是普通 struct（字段 `cap` / `map` / `order`），保持值语义（每次更新返回新值）：

```text
import std;
import std.lru;

let l = lru.new(2);
let r = lru.put(l, "a", 1);
l = r["lru"];

r = lru.put(l, "b", 2);
l = r["lru"];

r = lru.get(l, "a");       // a 变成最近使用
l = r["lru"];

r = lru.put(l, "c", 3);    // 淘汰最久未使用的 b
std.console.write(r["evicted"]);       // {key: b, value: 2}
```

规则：

- `capacity` 必须 >= 1；
- key 必须是合法 dict key（包括由合法 key 元素组成的 tuple/pair，以及字段递归可哈希的 struct/enum，或实现 `std.dict_key.DictHashable` 的 struct/enum）；
- 顺序从最久未使用到最近使用：`keys` / `values` 按此顺序返回；
- `get` 命中时把 key 移到最近使用端，`peek` 不改变顺序；
- 未命中时返回 `found: false`，`value` 是第三个参数或 `null`；
- `put` 返回被淘汰的 `{key, value}`，没有淘汰时 `evicted` 为 `null`；
- `delete` 返回 `{lru, removed}`；
- `clear` 保留 capacity；
- 每次更新为 O(n)，适合小容量缓存；
- 不再是原生不透明类型：`kind_of` 返回 `"struct"`，JSON 会编码内部字段；跨线程按普通 struct 传输，函数 / heap 等特殊值不能嵌套在 LRU 字段中。

性能提示：脚本版 `put` / `get` 每次都会复制 dict / list 以保持值语义，O(n)/次；比原 C++ 实现慢 2–10x。

### std.dict_key

`std.dict_key` 是内嵌 Skein 源码包（`lib/std/dict_key.skein`），定义 struct/enum 自定义 dict/set key hash 接口：

```text
import std;
import std.dict_key;

struct User {
  id: int;
  cache: list[int];
}

impl User {
  func dict_hash(self) {
    return self.id;
  }

  func key_eq(self, other) {
    return self.id == other.id;
  }
}
```

`dict_hash` 必须返回 `int`，并且是纯函数、确定性、无副作用；相等的 key 必须返回相同的 hash。实现后该值可以跳过字段递归可哈希检查直接作为 key。

`KeyEquatable` 是可选的 key 相等接口：

- 只有同时实现 `DictHashable` 的 struct/enum 才会使用 `key_eq`。
- 未实现 `KeyEquatable` 时继续使用结构相等。
- `key_eq` 只影响 dict/set（以及 unique、group_by、LRU 等内部使用 dict/set 的操作），不改变普通 `==`。
- `key_eq` 必须返回 `bool`，并且与 `dict_hash` 一致：`a.key_eq(b)` 为 true 时 hash 必须相同。
- key_eq 期间禁止重入 dict/set key equality。
- `op_eq` 不会自动成为 key 相等。若希望复用，可显式委托：

```text
func key_eq(self, other: User): bool {
  return self.op_eq(other);
}
```

此时仍需 `dict_hash` 与 `key_eq` 保持一致。

### std.set / std.deque / std.heap

`std.set` / `std.deque` / `std.heap` 都是原生实现。`deque` 的 push/pop/size/peek 为均摊 O(1)，`to_list` 为 O(n)；`heap` 的 push/pop 为 O(log n)，`from_list` 为 O(n log n)，`to_list` 为 O(n)；`set` 的 add/remove/has 为 O(log n)，`from_list` O(n log n)，`values` O(n log n) 且保持插入顺序。

#### std.set

```text
import std;
import std.set;

let s = set.from_list([1, 2, 2, 3]);
set.size(s)              // 3
set.values(s)            // [1, 2, 3]
set.has(s, 2)            // true
set.add(s, 4)
set.remove(s, 2)
set.union(a, b)
set.intersect(a, b)
set.difference(a, b)
set.is_subset(a, b)
```

元素必须是合法 dict key：`int / float / bool / string / char / byte / bytes / null`、由这些类型递归组成的 tuple/pair、字段递归可哈希的 struct/enum，或实现 `std.dict_key.DictHashable` 的 struct/enum。

`std.set` 是 C++ 原生持久化集合（哈希 treap + 插入日志），具有值语义：`add` / `remove` 返回新 set，不修改原 set。`add` / `remove` / `has` 为 O(log n)，`from_list` 为 O(n log n)，`values` 为 O(n log n) 并保持插入顺序（删除后重新添加会排到末尾）。也可以只 `import std;` 然后使用 `std.set.*`。`(s).length()`、`for ... in s`、JSON 编码（数组）和类型标注 `set` 均支持；`set` 默认值为空集合。

#### std.deque

```text
import std;
import std.deque;

let d = deque.from_list([2, 3]);
d = deque.push_front(d, 1);
d = deque.push_back(d, 4);
deque.size(d)            // 4
deque.to_list(d)         // [1, 2, 3, 4]
deque.peek_front(d)      // 1
deque.peek_back(d)       // 4

let r = deque.pop_front(d);
r["ok"]                  // true
r["value"]               // 1
d = r["deque"];
```

`pop_front` / `pop_back` 返回 `{ok, deque, value}`；空队列返回 `{ok: false, error: "empty deque", deque}`。

`std.deque` 是 C++ 原生值类型，提供均摊 O(1) 的双端 push/pop 和 O(1) 的 `size` / `peek`，`from_list` / `to_list` 为 O(n)。与 `list` / `dict` / `lru` 一样具有值语义：`let e = deque.push_back(d, 1)` 不会修改 `d`。也可以只 `import std;` 然后使用 `std.deque.*`。`(d).length()`、`for ... in d`、JSON 编码（数组）和类型标注 `deque` 均支持。

#### std.heap

```text
import std;
import std.heap;

let h = heap.new(func(a, b) { return a < b; });
h = heap.push(h, 3);
h = heap.push(h, 1);
heap.peek(h)             // 1
let r = heap.pop(h);
r["value"]               // 1
h = r["heap"];

let h2 = heap.from_list([3, 1, 2], func(a, b) { return a > b; });  // 大顶堆
```

`less(a, b)` 返回 `true` 表示 `a` 优先出堆。`pop` 返回 `{ok, heap, value}`；空堆返回 `{ok: false, error: "empty heap", heap}`。

`std.heap` 是 C++ 原生持久化左偏堆（leftist heap），具有值语义：push/pop 返回新堆，不修改原堆；push/pop 为 O(log n)，`from_list` 为 O(n log n)，`to_list` 为 O(n)（层序）。也可以只 `import std;` 然后使用 `std.heap.*`。`(h).length()`、`for ... in h`（层序）、JSON 编码（数组）和类型标注 `heap` 均支持；`heap` 没有默认值，声明时必须提供初始值。

### std.route

```text
import std;
import std.route;

let app = route.new();
app.get("/users/:id", func(req) {
  return {"status": 200, "body": req["params"]["id"]};
});
app.get("/users/me", func(req) {
  return {"status": 200, "body": "me"};
});
app.get("/files/*path", func(req) {
  return {"status": 200, "body": req["params"]["path"]};
});
app.use(func(req) {
  if (req["path"] == "/private") {
    return {"status": 401, "body": "no"};
  }
  return null;
});

app.dispatch({"method": "GET", "path": "/users/42"});
```

API：

```text
route.new()                         -> Router
app.add(method, pattern, handler)
app.get/post/put/delete(pattern, handler)
app.use(middleware)
app.use_after(middleware)
app.dispatch(request)               -> response | task
app.inspect()                       -> [{method, pattern, handler}, ...]
```

`Router` 是可变引用句柄：`let b = a;` 之后 `b` 和 `a` 共享同一个路由表；注册方法原地更新，不返回新 Router。`Router` 的公开操作是满足 `route.RouterApi` 的方法，可用 `app: route.RouterApi` 做结构式类型检查；`let d = app.dispatch;` 仍可取出方法值。


规则：

- `:name` 匹配单段并写入 `req["params"][name]`；
- `*name` 匹配剩余路径，必须是最后一段，并且可以匹配 0 段；
- 优先级逐段比较：静态段 > `:name` > `*name`；靠前的段优先；
- 同一个路径形状的 param / wildcard 名必须一致，否则注册时 `fail`；
- 同一个 `(method, pattern)` 重复注册会 `fail`；
- 方法不匹配但路径存在 → 405；完全不存在 → 404；
- middleware 签名是 `func(req) -> response|null`，返回 `null` 继续，否则短路；
- `use_after` 签名是 `func(req, response) -> response|null`，返回 `null`
  保留响应，返回 dict 替换响应；响应产生后按注册顺序执行；
- handler 返回 response dict；`req["params"]` 已填好；
- handler 可以是普通函数；handler 内部等待 task 时会挂起；
- middleware 也可以返回 task；`dispatch` 会在内部 `.wait()` 该 task，然后返回 response dict；
- 静态路由使用精确表，dispatch 为 O(1)；动态路由使用段级 trie，dispatch 与路由总数基本无关；注册为 O(pattern 深度)；
- pattern 深度上限为 32 段；
- 注册应在开始服务前完成，运行期修改 Router 不是线程安全的。

统一 server 接受返回 task 的 handler，因此可以直接注册：

```skein
import std;
let srv = std.http.server({
  "model": "fiber",
  "listen": {"host": "127.0.0.1", "port": 8080},
  "handler": app.dispatch
});
srv.start();
```

装饰器可用于包装 handler，路由本身不要求装饰器：

```text
@logged
func user(req) {
  return {"status": 200, "body": req["params"]["id"]};
}

app.get("/users/:id", user);
```

### std.graph

```text
import std;
import std.graph;

let g = graph.new();
let r = graph.add_node(g, "a");
g = r["graph"];
let a = r["id"];

r = graph.add_node(g, "b");
g = r["graph"];
let b = r["id"];

r = graph.add_edge(g, a, b, "next", 1);
g = r["graph"];

graph.bfs(g, a)               // [1, 2]
graph.dfs(g, a)               // [1, 2]
graph.neighbors(g, a)         // [2]
graph.topo_sort(g)            // {ok: true, order: [1, 2]}
graph.has_cycle(g)            // false
graph.path(g, a, b)           // {ok: true, path: [1, 2]}
graph.shortest_path(g, a, b)  // {ok: true, path: [1, 2], cost: 1}
graph.components(g)           // [[1, 2]]
graph.reverse(g)              // 反向图
graph.subgraph(g, [a])        // 只保留指定节点
graph.to_dot(g)               // Graphviz 文本
```

API：

```text
graph.new()                                 -> Graph
graph.add_node(g, value)                    -> {graph, id}
graph.add_nodes(g, values)                  -> {graph, ids}
graph.remove_node(g, id)                    -> Graph
graph.has_node(g, id)                       -> bool
graph.get_node(g, id)                       -> value
graph.set_node(g, id, value)                -> Graph
graph.node_count(g) / graph.edge_count(g)   -> int
graph.node_ids(g) / graph.nodes(g)          -> list
graph.add_edge(g, from, to, tag = "", weight = 1) -> {graph, id}
graph.add_edges(g, edges)                   -> Graph
graph.from_edges(count, edges)              -> Graph
graph.remove_edge(g, id)                    -> Graph
graph.edges(g)                              -> list
graph.neighbors(g, id, tag = null)          -> list
graph.bfs(g, start) / graph.dfs(g, start)   -> list
graph.topo_sort(g)                          -> {ok, order} | {ok: false, error}
graph.has_cycle(g)                          -> bool
graph.path(g, from, to)                     -> {ok, path} | {ok: false, error}
graph.shortest_path(g, from, to, weight_fn = null) -> {ok, path, cost} | {ok: false, error}
graph.components(g)                         -> list[list[id]]
graph.reverse(g)                            -> Graph
graph.subgraph(g, ids)                      -> Graph
graph.to_dot(g)                             -> string
```

规则：

- 节点 id 和边 id 都是递增整数；
- `add_node` / `add_edge` 返回新 graph，必须用 `r["graph"]` 取回；
- `add_nodes(g, values)` 返回 `{graph, ids}`；`add_edges(g, edges)` 的每条边是 `[from, to[, tag[, weight]]]`；`from_edges(count, edges)` 创建 1..count 节点；三者都只触发一次 COW；
- `add_edge` 的两个端点必须已存在，否则 `fail`；
- `remove_node` 会级联删除所有相关边；
- 边标签字段叫 `tag`（避免与语句标签混淆）；
- `topo_sort` 遇到环返回 `{ok: false, error: "cycle"}`；
- `bfs` / `dfs` 返回访问顺序，不存在的起点返回空列表；
- `path` 是 BFS 最短路径，不可达返回 `{ok: false, error: "not found"}`；
- `shortest_path` 使用 Dijkstra；默认用边的 `weight`（默认 1），也可传 `func(edge) -> number` 自定义权重；
- 负权重或非数字权重返回 `{ok: false, error: "negative edge weight"}` / `"edge weight must be a number"`；
- `add_edge` 的 `weight` 必须是非负数字；
- `edges` 返回的 dict 包含 `id / from / to / tag / weight`；
- `components` 返回弱连通分量，按节点插入顺序；
- `reverse` 保留节点和边 id，只反转方向；
- `subgraph` 保留给定节点，以及两端都在集合内的边；
- `neighbors` 可按 `tag` 过滤。

性能提示：`add_node` / `add_edge` / `set_node` 每次都会为值语义复制对应的 dict，分别是 O(V) / O(E)/次；大图请用 `add_nodes` / `add_edges` / `from_edges` 批量构造（只触发一次 COW）。`bfs` / `dfs` / `topo_sort` / `path` / `components` / `shortest_path` 会先构建一次邻接表，遍历为 O(V+E)；单次 `neighbors` 仍扫描全部边 O(E)。

### std.arena

```text
import std;
import std.arena;

let s = arena.new();
let r = arena.add(s, "a");
s = r["arena"];
let a = r["id"];

r = arena.add(s, "b");
s = r["arena"];
let b = r["id"];

arena.get(s, a)        // {ok: true, value: a}
arena.set(s, a, "A")   // {arena, ok: true}
arena.remove(s, b)     // {arena, removed: true}
arena.has(s, b)        // false
arena.size(s)          // 1
arena.values(s)        // [A]
```

API：

```text
arena.new()                 -> Store
arena.from_list(values)     -> Store
arena.add(store, value)     -> {arena, id}
arena.get(store, id)        -> {ok, value} | {ok: false, error}
arena.set(store, id, value) -> {arena, ok}
arena.remove(store, id)     -> {arena, removed}
arena.has(store, id)        -> bool
arena.size(store)           -> int
arena.capacity(store)       -> int
arena.ids(store)            -> list
arena.values(store)         -> list
arena.clear(store)          -> Store
```

性能提示：`add` / `set` / `remove` 每次都会为值语义复制 `slots` 列表，O(capacity)/次；`from_list` 批量构造 O(n)，`ids` / `values` 也是 O(n)。适合中小规模；超大规模请等待原生 arena 实现。

规则：

- 句柄是整数，包含槽位和 generation；
- 槽位复用后 generation 递增，旧句柄永久失效，不会误指向新值；
- `set` / `remove` 对失效句柄返回 `ok: false` / `removed: false`，不报错；
- `size` 是存活条目数，`capacity` 是历史槽位数；
- `ids` / `values` 按槽位顺序返回；
- `clear` 丢弃全部槽位；
- Store 是值语义，每次更新返回新 Store。

### std.path

`std.path` 是纯词法路径库，不访问文件系统；它是内嵌 Skein 源码包
（`lib/std/path.skein`），不是 C++ builtin 模块，其 API 不列入内建函数注册表。
风格通过最后的 `options` dict 显式指定：`path.POSIX` / `path.WINDOWS` 是固定风格，
`path.HOST` 是当前 OS 的宿主风格，不再根据输入字符串自动探测。

```text
import std;
import std.path;

path.style()                                       // "posix" / "windows"，宿主风格
let p = path.parse("C:/Users/alice/../notes.txt", {"style": path.WINDOWS});
p["style"]       // "windows"
p["root"]        // "C:\\"
p["drive"]       // "C:"
p["parts"]       // ["Users", "alice", "..", "notes.txt"]
p["absolute"]    // true
p["normalized"]  // "C:\\Users\\notes.txt"

path.normalize("/a/./b/../c", {"style": path.POSIX})    // "/a/c"
path.join(["C:/a", "b"], {"style": path.WINDOWS})       // "C:\\a\\b"
path.relative("/a/b", "/a/c/d", {"style": path.POSIX})  // "../c/d"
path.with_ext("a/b.txt", "md", {"style": path.POSIX})   // "a/b.md"
path.to_posix("C:/a/b", {"style": path.WINDOWS})        // "C:/a/b"
```

API：

```text
path.POSIX                                  = "posix"
path.WINDOWS                                = "windows"
path.HOST                                   = "host"
path.style()                                -> "posix" | "windows"
path.sep(options = {})                      -> "/" | "\\"
path.delimiter(options = {})                -> ":" | ";"
path.parse(text, options = {})              -> dict
path.join(parts, options = {})              -> string
path.normalize(text, options = {})          -> string
path.is_absolute(text, options = {})        -> bool
path.is_relative(text, options = {})        -> bool
path.resolve(base, text, options = {})      -> string
path.absolute(text, options = {})           -> string
path.relative(from, to, options = {})       -> string
path.basename(text, options = {})           -> string
path.dirname(text, options = {})            -> string
path.extname(text, options = {})            -> string
path.stem(text, options = {})               -> string
path.with_ext(text, extension, options = {}) -> string
path.equals(a, b, options = {})             -> bool
path.to_posix(text, options = {})           -> string
path.to_windows(text, options = {})         -> string
```

`options`：

```text
style  默认 path.HOST；可取 path.POSIX / path.WINDOWS / path.HOST
cwd    仅供 path.absolute；必须显式提供绝对路径，不提供时报错
```

`parse` 返回 `style / input / root / drive / dir / base / stem / ext /
parts / absolute / rooted / normalized / sep`；`parts` 保留原始 `.` 和 `..`。

Windows 模式支持盘符、UNC、`\\?\`、drive-relative、rooted 路径和混合分隔符，
输出统一使用 `\`。`join` 接收路径片段列表，遇到带根的后续片段时重置累积结果；
`resolve` 要求 `base` 是绝对路径；`relative` 在根不同时返回规范化后的目标绝对路径。
`absolute` 不隐式读取 `std.fs.cwd()`，必须通过 `{"cwd": std.fs.cwd()}` 显式传入。
`\\?\` 只作为词法前缀处理；`equals` 在 Windows 模式下只做 ASCII 大小写不敏感比较。
`std.path.AUTO` / `detect` / `join_list` 与宿主原生 `std.fs.path_*` 均已移除，
路径字符串处理请使用本节 API；真实文件 I/O 仍使用 `std.fs`。

### std.config

`std.config` 是分层配置库，源码位于 `lib/std/config.skein`，是内嵌 Skein 源码包，不是 C++ builtin 模块；其 API 不列入内建函数注册表。它只负责配置层、key path、类型化读取和 JSON 文件读写，JSON 解析与文件 I/O 仍分别走 `std.json` 和 `std.fs`：

```text
import std;
import std.config;

let cfg = config.create(
  {"db": {"host": "localhost", "port": 5432}, "debug": false},
  {"path": "app.json", "env_prefix": "APP_", "overrides": {"debug": true}}
);

config.get(cfg, "db.host")        // "db.host" 或 ["db", "host"]
config.get_int(cfg, "db.port")
config.get(cfg, "missing", "fallback")
let updated = config.set(cfg, "db.host", "127.0.0.1");
```

API：

```text
config.load(path[, options])                  -> dict
config.load_async(path[, options])             -> dict
config.load_text(text[, options])             -> dict
config.save(path, value[, options])           -> int
config.save_async(path, value[, options])      -> int
config.env(prefix = "", options = {})         -> dict
config.layers(values[, options])              -> dict
config.merge(base, override[, options])       -> dict
config.create(defaults = {}, options = {})    -> dict
config.watch(path[, options])                 -> config_watcher
config_watcher.config()                       -> dict
config_watcher.events([timeout_ms])           -> list[dict]
config_watcher.events_async([timeout_ms])     -> list[dict]
config_watcher.close()                        -> bool
config.get(config, key_path[, fallback])      -> value / fallback
config.has(config, key_path)                  -> bool
config.set(config, key_path, value)           -> dict
config.snapshot(config)                       -> dict
config.decode(value, schema)                  -> T
config.get_string / get_int / get_float / get_bool / get_list / get_dict
```

`create` 的合并顺序是 `defaults -> JSON 文件 -> 环境变量 -> overrides`；后面的层覆盖前面的层。`key_path` 支持点分字符串和字符串列表。由于 dict/list 是值语义，`set` 返回新 dict，`snapshot` 递归复制。

常用 `options`：

```text
format          "json"；默认从 .json 后缀推断，不做内容嗅探
encoding        文本编码，传给 std.fs
missing_ok      文件不存在时是否回退到 default / defaults
default         load 的缺失文件回退 dict
overwrite       save 目标已存在时是否允许覆盖，默认 true
timeout_ms      save_async 的异步超时
prefix          env 读取的环境变量前缀
separator       env 嵌套分隔符，默认 "__"；APP_DB__PORT -> db.port
parse           env 值是否尝试 std.json 标量解析，默认 true
lower           env key 是否转小写，默认 true
env_prefix      create / watch 的环境变量层前缀，null 表示禁用
overrides       create / watch 的最高优先级 dict
defaults        watch 的文件层默认 dict
timeout_ms      watch 的默认事件等待毫秒数，默认 5000
deep            是否递归合并 dict，默认 true；list 整体替换
conflict        "overwrite" 或 "error"，后者对冲突叶子值报错
```

`config.watch` 基于 `std.fs.watch` 的 OS 原生事件自动重载完整配置；文件不存在且 `missing_ok` 为 `true` 时监听父目录。`config()` 返回当前配置，`events()` / `events_async()` 返回包含 `type` / `path` / `is_dir`、rename 的 `old_path`、`ok`、`config` 和 `error` 的事件；重载失败时保留上一次成功的 `config`。`close()` 幂等。

错误 `kind` 使用 `config.*` 命名空间，例如 `config.invalid_format`、`config.parse_error`、`config.serialize_error`、`config.merge_conflict`、`config.decode_error`、`config.invalid_path`、`config.invalid_option`；文件层错误沿用 `fs.*`。当前仅内置 JSON；TOML / YAML / INI 未来按需求通过注册式 format handler 接入（YAML 仅支持受限子集）。XML 单列为独立 `std.xml` / 数据交换能力，不进入 `std.config` 默认格式矩阵。

### 6.6 查找路径

优先级：

```text
入口脚本所在目录
> 命令行 -I / --package-path
> 环境变量 SKEIN_PACKAGE_PATH
```

示例：

```bash
./skein -I ./lib --package-path ./vendor app/main.skein
SKEIN_PACKAGE_PATH=./lib:./vendor ./skein app/main.skein
```

POSIX 使用 `:`，Windows 使用 `;`。

## 7. 内置函数

内置转换函数 `int` / `float` / `bool` / `str` / `char` / `byte` 仍是词法识别的
转换函数，同时也是类型名。`std` 是语言级默认根绑定，无需 `import std;`；默认裸值
只有 `list` / `dict` / `input` / `print` / `println`，其余使用规范路径：

```text
list(...)           std.list.new(...)
dict(...)           std.dict.new(...)
input()             std.console.read_line
print(...)          std.console.write
println(...)        std.console.write_line
                    std.utils.range
                    std.type.kind_of    std.type.name
                    std.type.package_name
                    std.type.module_name                    std.type.source
```

`len` / `iter!` 已移除；容器长度用 `x.length()` / `std.list.length(x)` 等，
迭代用 `x.iter()` / `std.iter.*`。`list[T]` / `dict[K, V]` 是类型命名空间写法。

数学、字符串、格式化、文件与 bytes 函数位于标准库命名空间，`std` 默认可见：

```text
import std;
std.math.*       数学函数与常量
std.string.*     字符串与格式化
std.fs.*         文件与 bytes I/O
std.bytes.*      bytes 操作
```

### 数学

```text
import std;
std.math.sqrt std.math.exp std.math.log std.math.abs
std.math.sin std.math.cos std.math.tan
std.math.asin std.math.acos std.math.atan std.math.atan2
std.math.pow std.math.floor std.math.ceil std.math.round std.math.trunc
std.math.log2 std.math.log10 std.math.hypot
std.math.min std.math.max std.math.sign std.math.clamp
std.math.fmod std.math.mod std.math.is_nan std.math.is_inf
std.math.is_finite std.math.cbrt std.math.gcd std.math.lcm
std.math.degrees std.math.radians
```

常量：

```text
import std;
std.math.pi     // 3.141592653589793
std.math.e      // 2.718281828459045
std.math.tau    // 6.283185307179586
```

规则：

- `std.math.sqrt`、`std.math.exp`、`std.math.log`、三角函数、`std.math.pow`、`std.math.log2`、`std.math.log10`、`std.math.hypot` 返回 `float`；
- `std.math.floor`、`std.math.ceil`、`std.math.round`、`std.math.trunc` 返回 `int`，超出整数范围会报错；
- `std.math.round` 按远离零的方向处理半值，例如 `std.math.round(-1.5) == -2`；
- `std.math.min` / `std.math.max` 至少需要一个参数；全为数值时保持原规则（全 `int` 返回 `int`，否则返回 `float`），全部实现 `std.ops.Comparable.op_cmp` 的用户值按 `op_cmp` 符号选出原值；`op_cmp` 必须返回 `int`；
- `std.math.sqrt(-1)`、`std.math.log(0)`、`std.math.log2(0)`、`std.math.log10(<=0)` 返回 `nan`；
- `std.math.sign(x)` 返回 `-1` / `0` / `1`；`std.math.sign(nan)` 返回 `nan`；
- `std.math.clamp(x, lo, hi)` 要求 `lo <= hi`，全为 `int` 时返回 `int`，否则返回 `float`；
- `std.math.fmod` 始终返回 `float`，`std.math.mod` 的结果符号跟随除数；
- `std.math.is_nan` / `std.math.is_inf` / `std.math.is_finite` 返回 `bool`；
- `std.math.gcd` / `std.math.lcm` 只接受整数并返回非负值，`std.math.lcm(0, x) == 0`；
- `std.math.degrees` / `std.math.radians` 返回 `float`；
- `std.math.atan2(y, x)` 返回 `std.math.atan(y / x)` 的角度；
- 所有数学函数的参数必须是数值，不做隐式转换。

### 输出和转换

```text
print println int float bool str char byte input list dict
std.utils.range
std.type.kind_of std.type.name std.type.package_name
std.type.module_name std.type.source
```

`print` 输出后不追加换行，`println` 输出后自动追加换行符；两者都返回 `null`，等价于
`std.console.write` / `std.console.write_line`。格式化使用 `std.string.format`；
`std.io.print` / `println` / `format` / `input` 已删除。

```text
import std;
std.console.write("a");
std.console.write("b");     // 输出 ab
std.console.write_line("a");
std.console.write_line("b");   // 输出 a\nb\n
```

字符串格式化使用 `std.string.format`（需要 `import std;`）。

### 进程

进程命令通过 `std.process` 提供：

```text
import std;
std.process.command
std.process.command_status
std.process.run_command
std.process.spawn_command
std.process.run_entry
std.process.spawn_entry
std.process.run_function
std.process.spawn_function
std.process.wait
std.process.kill
std.process.close
std.process.pid
std.process.rss
std.process.children
std.process.tree_rss

std.process.run_entry(blob, message[, options]) -> envelope
std.process.spawn_entry(blob, message[, options]) -> process
std.process.run_function(fn, message[, options]) -> envelope
std.process.spawn_function(fn, message[, options]) -> process
std.entry.encode(fn) -> bytes

std.worker.pool
std.worker.call
std.worker.map
std.worker.submit
std.worker.wait
std.worker.shutdown
std.worker.stats

std.thread.Channel
std.thread.Channel.unbounded
std.thread.Message.from
std.thread.pool
std.thread.spawn_script
std.thread.spawn_source
std.thread.spawn_function
std.thread.spawn_entry
std.thread.select
std.thread.try_broadcast
std.thread.broadcast
std.thread.debug_counts
std.thread.collect
```

`std.thread.Channel.unbounded` 是 `Channel` 的注册静态成员，等价于 `Channel(-1)`。
`std.thread.spawn_script` 的 `options` 支持 `entry` 和 `channel`；`channel`
取非负整数或 `-1`，替代已删除的 `std.thread.spawn_script_with_channel`。
`std.thread.capabilities()` 已迁移到 `std.sys.capabilities()`，返回可追加的
运行时能力快照。

### 文件

```text
import std;
std.fs.read_text std.fs.write_text std.fs.append_text std.fs.exists
std.fs.read_bytes std.fs.write_bytes std.fs.append_bytes std.fs.open
std.fs.mkdir std.fs.remove std.fs.rename std.fs.copy std.fs.stat
std.fs.listdir std.fs.glob std.fs.which std.fs.mkdtemp std.fs.watch
```

### 控制台和字符串

```text
import std;
input
std.string.split std.string.trim
std.string.find std.string.substr
```

`std.string.split(text)` 按连续空白切分；`std.string.split(text, separator)` 按精确分隔符切分。

### bytes

```text
import std;
std.bytes.from_string std.bytes.to_string
std.bytes.length std.bytes.get std.bytes.slice std.bytes.concat
std.bytes.hex std.bytes.from_hex
std.bytes.to_int std.bytes.from_int
std.fs.read_bytes std.fs.write_bytes std.fs.append_bytes
```

### 常用示例

```text
import std;
std.console.write("hello");
std.console.print("x = {}", 3);
let s = std.string.format("{:.2}", 1.234);
let n = int("42");
let b = std.fs.read_bytes("data.bin");
let h = std.fs.open("data.bin", "r");
```

### range

```text
import std;
std.utils.range(length)                 → [0, 1, ..., length-1]
std.utils.range(start, length)          → [start, ..., start+length-1]
std.utils.range(start, length, step)    → 长度为 length 的等差数列
```

示例：

```text
import std;
std.utils.range(5)             → [0, 1, 2, 3, 4]
std.utils.range(-2, 3)         → [-2, -1, 0]
std.utils.range(5, 3, -2)      → [5, 3, 1]
```

规则：

- 第二个参数是**长度**，不是结束值；
- `length` 必须是非负整数；
- `step` 不能为 0；
- 结果始终是 list；
- 元素计算超出 `int64` 范围时报错；
- 默认类型检查启用时，`for ... in std.utils.range(...)` 的参数是编译期整数常量表达式
  时，循环直接按算术步进执行，不会物化列表；其他上下文中的 `std.utils.range()` 仍返回
  list。

## 8. 值语义

- `int` / `float`：复制值；
- `string`：复制内容；
- `bytes`：复制内容；
- `list` / `dict`：值语义，内部使用写时复制；
- `deque`：值语义，push/pop 返回新 deque，内部节点结构共享；
- `heap`：值语义，push/pop 返回新 heap，内部节点结构共享；
- 函数值：共享函数代码和闭包环境；
- 文件句柄等 userdata：共享底层资源。

示例：

```text
let a = [1, 2];
let b = a;
b[0] = 9;

a               // [1, 2]
b               // [9, 2]
```

函数值共享闭包：

```text
func make_counter() {
  let n = 0;
  func inc() { n = n + 1; return n; }
  return inc;
}

let c = make_counter();
c()             // 1
c()             // 2
```

递归深度保护：

- `print` / `str` 超过 100 层后输出 `...`；
- `value_equals` 超过 512 层后返回 `false`；
- `freeval` 超过 1000 层后停止释放，避免 C++ 栈溢出（极深值可能泄漏）；
- JSON 编解码深度上限为 512。

### 8.1 对象生命周期与回收

- 普通值由引用计数管理；
- 闭包按引用捕获定义处的作用域，局部变量在闭包存活期间继续存在；
- 运行时有一个**作用域粒度的标记式环回收器**：从全局作用域、当前作用域链和恢复栈出发标记可达 scope，再清理不可达 scope 的符号表；
- 每 64 个顶层语句或 scope 数量明显增长时触发，只在顶层语句边界执行；
- 标记遍历覆盖 `list` / `dict` / `struct` / `enum` / `result` / `method`；
- 它不是完整的逐值 tracing GC：值本身仍由引用计数管理，没有压缩、移动或 finalizer；
- 单个超长顶层语句内部产生的闭包环，可能要到该语句结束后才会被回收。

## 9. 错误和退出码

脚本默认在第一条错误后停止；REPL 继续交互。

```text
skein -k script.skein
```

`-k` / `--keep-going` 会继续执行后续顶层语句，但最终退出码仍为 `1`。

| 情况 | 退出码 |
|---|---:|
| 正常结束 | `0` |
| REPL 正常 EOF | `0` |
| 脚本语言错误（词法/语法/运行时/包） | `1` |
| 命令行参数错误 | `2` |
| 脚本文件无法打开 | `2` |
| 脚本被 Ctrl-C 中断 | `130` |

## 10. 当前不支持

```text
def
var
多变量声明
for ... of
try/catch
通配导入
命名参数
静态方法 / 关联函数（构造函数 `new` 除外）
类型声明装饰器
可变 self
私有成员
struct 继承
proto 继承
trait / impl Proto for Type / export proto / with 协议简写
Option / 匿名联合类型
```

动态链接库加载目前是设计方向，尚未作为语言语法实现。

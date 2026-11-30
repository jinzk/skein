---
name: Skein
description: Write and run Skein (.skein) programs. Use when creating, editing, reviewing, or debugging Skein scripts and examples, especially newline-sensitive control flow, for-in loops, match expressions, structs, enums, and error handling.
---

# Skein

Skein 是一个动态类型脚本语言，源文件使用 `.skein` 后缀。本 skill 只覆盖
**写 Skein 程序**；完整语法见仓库的 `SYNTAX.md`，标准库函数见
`docs/stdlib.md`。

## 先跑再交付

写完的代码要实际执行，不要只靠阅读：

```bash
skein path/to/file.skein          # 运行文件
printf '1 + 2\n' | skein -        # 运行 stdin 片段
skein -i                          # REPL
```

在本仓库内用 `./build/skein`。错误格式是
`line:col: syntax error: ...` 或 `line:col: runtime error: ...`，先读第一行。

最小程序：

```skein
func main() {
  std.console.write_line("hello");
}

main();
```

`main` 不会自动执行；顶层代码按顺序执行。`std` 是语言级默认根绑定，`std.*`
无需 `import std;`；显式导入合法且幂等。默认裸值只有 `list` / `dict` /
`input` / `print` / `println`；`str` / `int` / `float` / `bool` 等是词法识别的
转换函数。`len` / `iter!` 已移除，长度用 `x.length()`，迭代用 `x.iter()`，
`range` 用 `std.utils.range`。

## 管道与占位符

`|>` 把左侧值插入右侧调用的第一个参数，左结合：

```skein
xs |> f          // f(xs)
xs |> f(a)       // f(xs, a)
```

没有 `|>>`；需要把左值应用到右侧调用的返回值时，直接写 `(f(a))(xs)`。
调用参数中的 `$` 是占位符，`add($, 2)` 返回 `x -> add(x, 2)`；
`$1`–`$9` 是编号占位符，可复用（`add($1, $1)`）或换序（`add($2, $1)`），
编号必须连续覆盖 `1..N`，且不能与裸 `$` 混用。

## 必须记住的规则

### 1. 换行和分号

括号外换行通常表示语句结束；`()`、`[]`、`{}` 内部换行会被忽略。

- 块内每条表达式语句都要以 `;` 结尾，包括块的最后一条；
- 是否强制分号看是否指定脚本文件：脚本文件顶层表达式必须写 `;`；无脚本文件时（管道输入或 REPL）按交互顶层处理，可省略；`do { ... }` / `on error(e) { ... }` 在脚本文件中必须写 `;`，交互顶层可省略；带尾块的宏调用在两种模式下都可省略；
- 提示符的有无不改变分号规则，但改变头部换行：有 `> ` 提示符时头部后换行即结束语句并报错，不会等下一行的 `{`；无提示符的管道/脚本输入会吞掉换行，允许 `{` 写在下一行；
- `let` / `const` / `return` / `break` / `continue` / `fail` 等语句要 `;`；
- `if` / `while` / `for` / `func` 的块结束处不需要 `;`。

### 2. 提倡紧凑 K&R 风格

```text
if x {
  ...
} else {
  ...
}
```

- `skein fmt` 会把 `{` 贴到头部行，把 `}` 与后续 `else` / `while` 合并到同一行；
- 唯一强制要求是省略括号的控制头（`if x` / `while x` / `for x in xs`）的 `{` 必须与头部同一行；
- `else` / `else if` 和 `do ... while` 的 `while` 推荐紧接在 `}` 后面；
- `//` 固定在行尾，`/*` 另起一行，`*/` 后若有内容也另起一行。

进入 `{}` 之后可以自由换行。

### 3. 条件括号可以省略，但 body 必须是块

```skein
import std;
let x = 3;

if x > 0 {
  std.console.write_line("positive");
} else {
  std.console.write_line("other");
}

while x > 0 {
  x = x - 1;
}
```

- 省略条件括号时，`if` / `while` / `for` / `switch` / `match` 的 body 必须是
  `{ ... }`，不能写单条语句；
- 带括号的形式仍支持单条语句：`if (x > 0) std.console.write_line("positive");`；
- 条件里的 dict、struct、函数、`match` 等复合字面量必须加括号：
  `if (d == {"a": 1}) { ... }`；
- 条件本身以 `(` 开头时按带括号形式解析。

### 4. for 和 for-in

```skein
import std;
for x in [1, 2, 3] {
  std.console.write(x);
}

for key, value in {"a": 1, "b": 2} {
  std.console.write_line(key + "=" + str(value));
}

for let i = 0; i < 3; i = i + 1 {
  std.console.write_line(str(i));
}
```

- `for x in xs` / `for k, v in d` 不带 `let`，也不带圆括号；
- 双变量 for-in 只支持 dict；list / string / bytes / set / deque / heap /
  generator 只支持单变量；
- 旧的 `for (let x in xs) { ... }` 仍然有效；
- C 风格 `for i = 0; ...` 是赋值，`i` 必须已经声明；要新建变量写
  `for let i = 0; ...`。

需要下标时用 `std.iter.for_each`，不要给 list 写双变量 for-in：

```skein
import std;

std.iter.for_each(["a", "b"], func(i, value) {
  std.console.write_line(str(i) + ":" + value);
});
```

回调 1 个参数时接收元素（dict 接收 key）；2 个参数时 list / string / bytes /
set / deque / heap / generator 接收 `(index, value)`，dict 接收
`(key, value)`。回调里的 `break` / `continue` 不可用，`return` 只退出回调。

### 5. `{}` 既是空字典也是空块

- 表达式位置：`let d = {};` 是空 dict；
- 语句体位置：`if x {}` 是空块；
- 需要明确的空块可以写 `{ ; }`；
- 非空 dict 字面量是 `{"a": 1}`，注意它和代码块长得一样，条件中要加括号。

### 6. match 是表达式

```skein
import std;
func describe(n) {
  return match n {
    case 0 => "zero";
    case 1 | 2 => "small";
    default => "other";
  };
}

std.console.write_line(describe(2));
```

- 表达式 arm 以 `;` 结尾，块 arm 不用；
- 没有 `default` 且没有覆盖所有情况时，运行时报
  `match: no arm matched`；
- 多值 subject 写 `match (a, b) { case [1, 2] => ...; }`。

### 7. struct 和 enum

```skein
import std;
struct Point {
  x: int;
  y: int;

  func length_sq(self) -> self.x * self.x + self.y * self.y;
}

impl Point {
  func sum(self) -> self.x + self.y;
}

let p = Point { x: 3, y: 4 };
std.console.write_line(str(p.length_sq()));
```

- 构造用 `Point { x: 1, y: 2 }`；字段有默认值时可写 `Config {}`；
- 方法可以直接写在 `struct` 中，也可以用 `impl Type` 追加；两者共享方法表，
  同名重复报 `method repeated <name>`；
- 方法第一个参数必须是显式 `self`，调用时写 `p.method()`；
- enum 变体也是结构体风格：`Event.Msg { text: "hi" }`、`Event.Timeout`；enum
  方法仍只写在 `impl Event` 中；
- `with` 是普通标识符，可作变量名或字段名；`struct Name with Protocol` 简写不存在；
- struct 是 copy-on-write 值语义，方法内改 `self` 不会改调用方原值。

### 8. 字符串没有插值

```skein
import std;
let name = "skein";
std.console.write_line("hello, " + name);
std.console.write_line("n=" + str(42));
```

`+` 用于数值加法、字符串/char 拼接和 list 拼接。数字、bool、list 等和
string 混合拼接时先套 `str()`，否则报 `cannot add string and int`。

### 9. dict 缺 key 会直接报错

```skein
import std;

let d = {"a": 1};
std.console.write_line(str(std.dict.has(d, "a")));
std.console.write_line(str(std.dict.get(d, "b", 0)));
```

`d["missing"]` 报 `runtime error: key not found`。需要默认值时用
`std.dict.get(d, key, default)`，需要判断存在性用 `std.dict.has(d, key)`。

### 10. 错误处理

```skein
import std;
func parse_positive(text) {
  let n = int(text);
  if n <= 0 {
    std.error.fail!("must be positive: " + str(n));
  }
  return n;
}

let n = parse_positive("0") on error(e) {
  std.console.write_line("bad input: " + str(e));
  std.error.recover!(0);
};

std.console.write_line(str(n));
```

- `std.error.fail!(expr);` 抛出错误，`std.error.fail!();` 抛出空错误；
- `do { ... } on error(e) { ... }` 捕获错误；
- handler 必须以 `recover`、`pass` 或 `fail` 结尾；
- `std.error.recover!(expr);` 的值成为整个 `on error` 表达式的值。

## 常见报错速查

| 现象 | 原因 / 修复 |
|---|---|
| `syntax error: unexpected end of line`，指向 header 末尾 | 省略括号的控制头后 `{` 写到了下一行；把它移到 header 同一行 |
| `syntax error: opening brace must be on the same line as its header` | 省略括号的 `if` / `while` / `for` 头部要求 `{` 与头部同一行 |
| `syntax error: unexpected built-in function` | 省略条件括号后写了单语句 body，或 for-in 后直接写语句；改用 `{ ... }` |
| `runtime error: cannot add string and int` | 字符串拼接里混入了非字符串，套 `str()` |
| `runtime error: key not found` | dict 没有该 key；用 `std.dict.get` / `std.dict.has` |
| `runtime error: two-variable for-in requires dict, got list` | list 不能用 `for i, x in xs`；用 `std.iter.for_each` |
| `runtime error: match: no arm matched` | match 未穷尽且没有 `default` |
| `runtime error: cannot assign to constant` | 给 `const` 重新赋值 |
| `runtime error: symbol not found X` | 名字拼错；`std.*` 默认可见，但 `std.lru` 等包仍需显式 import |

## 查标准库，不要猜

模块和函数很多，先查再写：

```bash
grep '^std\.dict\.' docs/stdlib.md
grep -n '^std\.' docs/stdlib.md | head -50
grep -n 'std\.iter' docs/stdlib.md SYNTAX.md
```

也可以看 `src/interpreter/std_namespace.cpp` 和
`src/interpreter/package.cpp` 的注册表。`std.*` 默认可见；其他包按模块清单显式
导入。模块清单在 `docs/stdlib.md` 的「模块：」代码块中。

## 语法地图（SYNTAX.md）

| 内容 | 章节 |
|---|---|
| 注释、空白、换行 | §1.3–1.4 |
| 整数/浮点/字符串/字符/bytes/null | §2 |
| 真值规则 | §3 |
| 算术、比较、逻辑、三元、索引、切片、lambda | §4 |
| 变量与类型标注 | §5.2 |
| if / while / do while | §5.3–5.4 |
| for / for-in / `std.iter.for_each` | §5.5 |
| switch | §5.6 |
| match | §5.7 |
| 错误处理 | §5.10 |
| 函数、默认参数、可变参数 | §5.11 |
| struct / impl / proto | §5.12 |
| enum | §5.13 |
| package / import / std | §6 |

## 交付前检查

- [ ] 用 `skein -` 或实际文件跑过，退出码为 0；
- [ ] 采用紧凑 K&R 风格；省略括号的控制头 `{` 与头部同一行；
- [ ] 省略条件括号时，body 用了 `{ ... }`；
- [ ] for-in 没写 `let`，双变量 for-in 只用于 dict；
- [ ] 字符串拼接里的非字符串都套了 `str()`；
- [ ] dict 可疑 key 用了 `std.dict.get` / `std.dict.has`；
- [ ] 用到的 `std.*` 函数在 `docs/stdlib.md` 中存在；`std` 默认可见，其他包已显式导入。

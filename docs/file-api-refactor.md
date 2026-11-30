# `std` 文件操作 API 系统性归一化方案

状态：**主重构与专项 1–5（P1 / P2）已完成，P3 见文末**。

本方案不考虑向后兼容性，只考虑模块职责、类型语义、调用形式和命名的一致性。目标是彻底拆分“文件系统路径操作”“通用 stream I/O”“词法路径处理”和“文件型存储”，并把所有可选参数、返回值、错误和异步形式收敛到一套规则。

## 背景

当前 `std` 文件相关 API 不是统一设计，而是多层历史能力叠加：

1. `std.fs` 同时承担路径式文件操作、目录操作和文件句柄操作；
2. `std.io` 是通用 stream 抽象，`std.fs.open` 返回的文件句柄也走 stream，但 `std.fs` 又保留了一套重复的 `read` / `write` / `seek` / `eof` / `close`；
3. 整文件读写入口有 `read_file` / `read_text` / `read_bytes` 三套，写侧也有 `write_file` / `write_text` / `write_bytes` / `append_file` / `append_bytes`；
4. `std.fs.path_*` 与 `std.path.*` 大量重叠，但前者是 host-native，后者是词法/cross-platform；
5. `std.io.copy(dst, src[, limit])` 与 `std.fs.copy(src, dst)` 参数顺序相反；
6. 谓词返回值混用 `int 1/0` 和 `bool`，其中 `std.fs.exists` 静态声明为 `bool`，运行时却返回整数；
7. 异步能力只有 `std.io.read_task` / `std.io.write_task`，其余阻塞 API 没有 task 版本；
8. `std.db` / `std.kv` 的路径解析与 options 形态和 `std.fs` 不一致；
9. 错误风格混用 `yyerror` 裸字符串和 `std.error.fail!`，错误前缀有 `read_file`、`file_open`、`file_seek` 等；
10. 文档中存在 `std.fs.open("x")` 这类缺少必填参数的示例。

权威注册位置：

- `std.io`: `src/interpreter/std_namespace.cpp:275-310`
- `std.fs`: `src/interpreter/std_namespace.cpp:311-351`
- 嵌入式 `std.path` / `std.kv`: `src/interpreter/package.cpp:110-129`
- 文档函数列表：`docs/stdlib.md:4083-4129`、`docs/stdlib.md:4424-4441`、`docs/stdlib.md:4666-4685`
- 语法说明：`SYNTAX.md:3438-3452`、`SYNTAX.md:3645-3682`

## 目标

- 一个概念一个模块：
  - `std.fs`：只做文件系统路径操作；
  - `std.io`：只做 stream 字节 I/O；
  - `std.path`：只做词法路径字符串处理；
  - `std.kv` / `std.db`：只做结构化存储，不引入新的文件操作风格。
- 一个参数契约：
  - 必填参数用位置参数；
  - 所有可选参数统一收进最后一个 `options: dict = {}`；
  - 删除变参 options、尾部 magic dict、位置可选参数混用；
  - 不再接受 `int` 代替 `bool`。
- 一个返回契约：
  - 读字节返回 `bytes`，读文本返回 `string`；
  - stream 读 EOF 返回 `null`，整文件读空文件返回空值；
  - 谓词返回 `bool`；
  - 写操作返回实际写入字节数 `int`；
  - `seek` / `tell` 返回位置 `int`；
  - `close` 返回 `bool was_open`；
  - 未找到返回 `null` 或空列表，不用 `""` 或 `0`。
- 一个错误契约：
  - 失败统一抛出结构化 error；
  - 稳定 `kind`，例如 `fs.not_found`、`fs.permission`、`io.closed`、`io.timeout`；
  - 不再出现 `file_read`、`read_file`、`file_seek` 这类内部前缀；
  - 调用方可使用 `std.result.capture` 转成 result。
- 一个异步契约：
  - 所有可能阻塞的文件/stream API 都提供 `*_task`；
  - task 版本保持同步版本的参数，只在 `options` 中增加 `timeout_ms`；
  - 纯内存/纯状态操作不提供 task。
- 一个路径解析契约：
  - `std.fs`、`std.kv`、文件型 `std.db.open/pool` 的路径统一经过 `thread_resolve_path`；
  - `std.path` 完全词法化，不隐式读取 `std.fs.cwd()`；
  - URI 路径如 `redis://`、`postgres://` 不按本地路径解析。

## 目标类型体系

### 具体类型与能力类型

| 静态类型 / userdata 名 | 含义 | 说明 |
| --- | --- | --- |
| `file` | 文件句柄 | `std.fs.open` 的返回类型，userdata 名为 `file` |
| `stream` | 字节流能力 | 由 `stream_ops` 决定，`file`、`tcp_socket`、`tls_stream`、`buffered_stream`、`process_pipe` 等均具备 |
| `task[T]` | 异步任务 | task API 的返回类型 |

规则：

- `file` 可赋给 `stream`；
- `stream` 不可赋给 `file`；
- `TYPE_STREAM` 继续按 `stream_ops` 匹配，不按 userdata 名字匹配；
- 新增 `TYPE_FILE` 具体类型，按 userdata 名 `"file"` 匹配。

## 目标 API

### `std.fs`：整文件读写

```text
std.fs.read_bytes(path, options = {})            -> bytes
std.fs.read_text(path, options = {})             -> string
std.fs.write_bytes(path, data, options = {})     -> int
std.fs.write_text(path, text, options = {})      -> int
std.fs.append_bytes(path, data, options = {})    -> int
std.fs.append_text(path, text, options = {})     -> int
```

`options`：

| key | 适用 API | 默认值 | 含义 |
| --- | --- | --- | --- |
| `encoding` | `read_text` / `write_text` / `append_text` | `"utf-8"` | 编码名 |
| `errors` | 文本 API | `"strict"` | 编码错误策略 |
| `timeout_ms` | `*_task` | `0` | 异步超时 |

task 版本：

```text
std.fs.read_bytes_task(path, options = {})         -> task<bytes>
std.fs.read_text_task(path, options = {})          -> task<string>
std.fs.write_bytes_task(path, data, options = {})  -> task<int>
std.fs.write_text_task(path, text, options = {})   -> task<int>
std.fs.append_bytes_task(path, data, options = {}) -> task<int>
std.fs.append_text_task(path, text, options = {})  -> task<int>
```

删除：

```text
std.fs.read_file
std.fs.write_file
std.fs.append_file
```

### `std.fs`：打开文件

```text
std.fs.open(path, mode, options = {}) -> file
```

`mode` 只允许：

```text
"r"   "w"   "a"
"r+"  "w+"  "a+"
```

规则：

- 文件 stream 始终是二进制；
- Windows 上公开 mode 会归一化为 CRT 二进制模式，避免 `\n` ↔ `\r\n` 转换；
- 删除 `b` / `t` 后缀；
- 文本流通过 `std.io.read_text` / `std.io.write_text` 显式指定编码；
- `std.fs.open` 之后所有读写操作都在 `std.io`。

### `std.fs`：目录、元数据、搜索

```text
std.fs.exists(path) -> bool
std.fs.stat(path, options = {}) -> dict
std.fs.listdir(path, options = {}) -> list[string]

std.fs.mkdir(path, options = {}) -> bool created
std.fs.remove(path, options = {}) -> bool removed
std.fs.rename(src, dst, options = {}) -> null
std.fs.copy(src, dst, options = {}) -> int bytes_copied

std.fs.cwd() -> string
std.fs.chdir(path) -> null

std.fs.glob(pattern, options = {}) -> list[string]
std.fs.which(name) -> string | null
std.fs.mkdtemp(options = {}) -> string
```

`options`：

| API | key | 默认值 | 含义 |
| --- | --- | --- | --- |
| `stat` | `follow_symlinks` | `true` | 是否跟随符号链接 |
| `listdir` | `absolute` | `false` | 返回绝对路径还是名字 |
| `listdir` | `sorted` | `true` | 是否排序 |
| `mkdir` | `recursive` | `false` | 等价于 `mkdir -p` |
| `mkdir` | `exist_ok` | `true` | 已存在目录是否成功 |
| `remove` | `recursive` | `false` | 删除目录树 |
| `remove` | `missing_ok` | `false` | 不存在是否成功 |
| `rename` | `overwrite` | `false` | 目标存在是否覆盖 |
| `copy` | `recursive` | `false` | 是否递归复制目录 |
| `copy` | `overwrite` | `false` | 目标存在是否覆盖 |
| `glob` | `recursive` | `false` | 是否允许 `**` |
| `mkdtemp` | `prefix` | `"skein-"` | 目录名前缀 |

`stat` 返回：

```text
{
  "kind": "file" | "dir" | "other",
  "size": int,
  "mtime_ns": int
}
```

task 版本：

```text
std.fs.exists_task(path, options = {})
std.fs.stat_task(path, options = {})
std.fs.listdir_task(path, options = {})
std.fs.mkdir_task(path, options = {})
std.fs.remove_task(path, options = {})
std.fs.rename_task(src, dst, options = {})
std.fs.copy_task(src, dst, options = {})
std.fs.glob_task(pattern, options = {})
std.fs.which_task(name, options = {})
std.fs.mkdtemp_task(options = {})
```

`cwd` / `chdir` 是线程局部状态操作，不提供 task。

删除：

```text
std.fs.remove_all   -> std.fs.remove(path, {"recursive": true, "missing_ok": true})
std.fs.temp_dir     -> std.fs.mkdtemp
std.fs.path_*       -> std.path.*
```

### `std.io`：读

```text
std.io.read(stream, max_bytes, options = {})       -> bytes | null
std.io.read_exact(stream, size, options = {})      -> bytes
std.io.read_all(stream, options = {})              -> bytes
std.io.read_line(stream, options = {})             -> bytes | null

std.io.read_text(stream, max_bytes, options = {})  -> string | null
std.io.read_line_text(stream, options = {})        -> string | null
```

`options`：

| key | 默认值 | 含义 |
| --- | --- | --- |
| `timeout_ms` | `0` | 超时 |
| `limit` | `16 * 1024 * 1024` / `4096` | `read_all` / `read_line` 上限 |
| `encoding` | `"utf-8"` | 文本读编码 |
| `errors` | `"strict"` | 编码错误策略 |

规则：

- EOF 一律返回 `null`；
- `read_exact` 不足则抛 `io.unexpected_eof`；
- 二进制读永不返回 `string`；
- 文本读永不返回 `bytes`。

### `std.io`：写

```text
std.io.write(stream, data, options = {})       -> int
std.io.write_all(stream, data, options = {})   -> int
std.io.write_text(stream, text, options = {})  -> int
```

规则：

- `data` 接受 `bytes`；
- `write_text` 接受 `string`；
- 所有写操作返回实际写入字节数；
- `write_all` 写不满则抛 `io.short_write`；
- `write` 可以部分写；
- `write_text` 使用 `options.encoding` / `options.errors`。

### `std.io`：stream 状态与能力

```text
std.io.flush(stream) -> null
std.io.close(stream) -> bool was_open

std.io.eof(stream) -> bool
std.io.readable(stream) -> bool
std.io.writable(stream) -> bool
std.io.seekable(stream) -> bool

std.io.seek(stream, offset, options = {}) -> int
std.io.tell(stream) -> int

std.io.copy(src, dst, options = {}) -> int
std.io.buffered(stream, options = {}) -> stream
```

规则：

- `seek` 的 `options.whence` 默认 `0`；
- `copy` 统一为源在前、目标在后，与 `std.fs.copy(src, dst, options = {})` 一致；
- 不为 `eof/readable/writable/seekable/seek/tell/buffered` 提供 task。

### `std.io`：task 版本

```text
std.io.read_task(stream, max_bytes, options = {})
std.io.read_exact_task(stream, size, options = {})
std.io.read_all_task(stream, options = {})
std.io.read_line_task(stream, options = {})
std.io.read_text_task(stream, max_bytes, options = {})
std.io.read_line_text_task(stream, options = {})

std.io.write_task(stream, data, options = {})
std.io.write_all_task(stream, data, options = {})
std.io.write_text_task(stream, text, options = {})

std.io.copy_task(src, dst, options = {})
std.io.flush_task(stream, options = {})
std.io.close_task(stream, options = {})
```

### `std.fs` 文件句柄操作删除清单

```text
std.fs.read
std.fs.write
std.fs.seek
std.fs.tell
std.fs.eof
std.fs.close
std.fs.flush
std.fs.file_read_bytes
std.fs.file_write_bytes
```

### `std.path`：纯词法路径

删除 host 自动探测歧义。`AUTO` 改为 `HOST`，`HOST` 表示当前 OS 的固定风格，不再根据输入字符串逐个猜测。

```text
std.path.POSIX   = "posix"
std.path.WINDOWS = "windows"
std.path.HOST    = "host"

std.path.style() -> "posix" | "windows"

std.path.sep(options = {}) -> string
std.path.delimiter(options = {}) -> string

std.path.parse(text, options = {}) -> dict
std.path.join(parts, options = {}) -> string
std.path.normalize(text, options = {}) -> string

std.path.is_absolute(text, options = {}) -> bool
std.path.is_relative(text, options = {}) -> bool

std.path.resolve(base, text, options = {}) -> string
std.path.absolute(text, options = {}) -> string
std.path.relative(from, to, options = {}) -> string

std.path.basename(text, options = {}) -> string
std.path.dirname(text, options = {}) -> string
std.path.extname(text, options = {}) -> string
std.path.stem(text, options = {}) -> string
std.path.with_ext(text, extension, options = {}) -> string

std.path.equals(a, b, options = {}) -> bool
std.path.to_posix(text, options = {}) -> string
std.path.to_windows(text, options = {}) -> string
```

`options`：

| key | 默认值 | 含义 |
| --- | --- | --- |
| `style` | `HOST` | `posix` / `windows` / `host` |
| `cwd` | `null` | 仅供 `absolute`；不提供时错误 |

删除：

```text
std.path.AUTO
std.path.detect
std.path.join_list
std.path.join(...parts)         // 改为 join(parts, options)
std.fs.path_join
std.fs.path_basename
std.fs.path_dirname
std.fs.path_extname
std.fs.path_abs
std.fs.path_normalize
```

`std.path.absolute` 不再隐式调用 `std.fs.cwd()`，必须显式传：

```text
std.path.absolute("x", {"style": std.path.HOST, "cwd": std.fs.cwd()})
```

### `std.db` / `std.kv`

保留模块定位，但统一路径与 options。

```text
std.db.open(path_or_uri, options = {}) -> db
std.db.pool(path_or_uri, options = {}) -> pool
std.db.close(db) -> bool

std.kv.open(path, options = {}) -> store
std.kv.open_options(options = {}) -> dict
std.kv.drivers() -> list[string]
```

规则：

- `std.kv.open` 不再接受 typed `OpenOptions` 重载，统一 dict；
- 本地文件路径统一走 `thread_resolve_path`；
- URI 保持 URI 语义；
- `std.db` / `std.kv` 的 timeout key 统一为 `timeout_ms` 或 `busy_timeout_ms`，不再混用。

## 错误模型

统一为结构化错误，公开 `kind` 集合：

```text
fs.not_found
fs.already_exists
fs.not_dir
fs.is_dir
fs.permission
fs.invalid_path
fs.invalid_mode
fs.invalid_option

io.closed
io.not_readable
io.not_writable
io.not_seekable
io.timeout
io.short_write
io.unexpected_eof

encoding.error
```

实现要求：

- C++ builtin 使用 `eval_raise(newerrorval(kind, message))`；
- 不再用 `yyerror("file_read: ...")` 这种裸字符串前缀；
- message 只写人类可读细节，不重复 API 名；
- 缺失文件是否报错由 API 语义决定：
  - `exists` / `which` / `glob` / `listdir` 不报；
  - `read` / `stat` / `remove(missing_ok=false)` 报；
  - `remove(missing_ok=true)` 不报。

调用方需要值语义时使用：

```text
let r = std.result.capture(func() {
  return std.fs.read_text("a.txt");
});
```

## 旧名 → 新名迁移表

### 整文件读写

| 旧 | 新 |
| --- | --- |
| `std.fs.read_file(path)` | `std.fs.read_text(path)` 或 `std.fs.read_bytes(path)` |
| `std.fs.write_file(path, text)` | `std.fs.write_text(path, text)` |
| `std.fs.append_file(path, text)` | `std.fs.append_text(path, text)` |
| `std.fs.read_text(path, enc[, err])` | `std.fs.read_text(path, {"encoding": enc, "errors": err})` |
| `std.fs.write_text(path, text, enc[, err])` | `std.fs.write_text(path, text, {"encoding": enc, "errors": err})` |
| `std.fs.read_bytes(path)` | `std.fs.read_bytes(path, {})` |
| `std.fs.write_bytes(path, b)` | `std.fs.write_bytes(path, b, {})` |
| `std.fs.append_bytes(path, b)` | `std.fs.append_bytes(path, b, {})` |

### 文件句柄

| 旧 | 新 |
| --- | --- |
| `std.fs.open(path, "rt")` | `std.fs.open(path, "r")` + `std.io.read_text(...)` |
| `std.fs.read(h)` | `std.io.read_all(h)` |
| `std.fs.read(h, n)` | `std.io.read(h, n)` |
| `std.fs.file_read_bytes(h)` | `std.io.read_all(h)` |
| `std.fs.file_read_bytes(h, n)` | `std.io.read(h, n)` |
| `std.fs.write(h, text)` | `std.io.write_text(h, text)` |
| `std.fs.file_write_bytes(h, b)` | `std.io.write(h, b)` 或 `std.io.write_all(h, b)` |
| `std.fs.seek(h, off[, w])` | `std.io.seek(h, off, {"whence": w})` |
| `std.fs.tell(h)` | `std.io.tell(h)` |
| `std.fs.eof(h)` | `std.io.eof(h)` |
| `std.fs.close(h)` | `std.io.close(h)` |
| `std.fs.flush(h)` | `std.io.flush(h)` |

### `std.io`

| 旧 | 新 |
| --- | --- |
| `std.io.read(s, n[, t])` | `std.io.read(s, n, {"timeout_ms": t})` |
| `std.io.write(s, d[, t])` | `std.io.write(s, d, {"timeout_ms": t})` |
| `std.io.write_all(s, d[, t])` | `std.io.write_all(s, d, {"timeout_ms": t})` |
| `std.io.read_exact(s, n[, t])` | `std.io.read_exact(s, n, {"timeout_ms": t})` |
| `std.io.read_all(s[, limit])` | `std.io.read_all(s, {"limit": limit})` |
| `std.io.read_line(s[, limit])` | `std.io.read_line(s, {"limit": limit})` |
| `std.io.copy(dst, src[, limit])` | `std.io.copy(src, dst, {"limit": limit})` |
| `std.io.buffered(s[, size])` | `std.io.buffered(s, {"size": size})` |
| `std.io.read_task(s, n[, t])` | `std.io.read_task(s, n, {"timeout_ms": t})` |
| `std.io.write_task(s, d[, t])` | `std.io.write_task(s, d, {"timeout_ms": t})` |

### 目录、元数据、搜索

| 旧 | 新 |
| --- | --- |
| `std.fs.exists(path)` | `std.fs.exists(path)`，返回 `bool` |
| `std.fs.stat(path)` | `std.fs.stat(path, {})` |
| `std.fs.listdir(path)` | `std.fs.listdir(path, {})` |
| `std.fs.mkdir(path, recursive)` | `std.fs.mkdir(path, {"recursive": recursive})` |
| `std.fs.remove(path)` | `std.fs.remove(path, {})` |
| `std.fs.remove_all(path)` | `std.fs.remove(path, {"recursive": true, "missing_ok": true})` |
| `std.fs.copy(src, dst)` | `std.fs.copy(src, dst, {})` |
| `std.fs.temp_dir([prefix])` | `std.fs.mkdtemp({"prefix": prefix})` |
| `std.fs.which(name) == ""` | `std.fs.which(name) == null` |
| `std.fs.glob(pattern)` | `std.fs.glob(pattern, {})` |

### 路径

| 旧 | 新 |
| --- | --- |
| `std.fs.path_join(a, b, c)` | `std.path.join([a, b, c])` |
| `std.fs.path_basename(p)` | `std.path.basename(p, {"style": std.path.HOST})` |
| `std.fs.path_dirname(p)` | `std.path.dirname(p, {"style": std.path.HOST})` |
| `std.fs.path_extname(p)` | `std.path.extname(p, {"style": std.path.HOST})` |
| `std.fs.path_abs(p)` | `std.path.absolute(p, {"style": std.path.HOST, "cwd": std.fs.cwd()})` |
| `std.fs.path_normalize(p)` | `std.path.normalize(p, {"style": std.path.HOST})` |
| `std.path.AUTO` | `std.path.HOST` |
| `std.path.detect(text)` | 删除；由调用方显式选择 `POSIX` / `WINDOWS` |
| `std.path.join(a, b, c)` | `std.path.join([a, b, c])` |
| `std.path.join_list(parts)` | `std.path.join(parts)` |

### `std.kv`

| 旧 | 新 |
| --- | --- |
| `std.kv.open(path, OpenOptions {...})` | `std.kv.open(path, {"table": ..., "busy_timeout_ms": ...})` |
| `std.kv.open_options(table, timeout)` | `std.kv.open_options({"table": table, "busy_timeout_ms": timeout})` |

## 内部改动清单

### 类型系统

- `src/runtime/symbol.h`
  - 新增 `TYPE_FILE` 具体类型；
  - `TYPE_STREAM` 保持能力类型；
  - `TYPE_FILE` 匹配 userdata 名 `"file"`；
  - `TYPE_STREAM` 继续按 `stream_ops` 匹配。
- `src/runtime/symbol.cpp`
  - 注册类型名 `file`、`stream`；
  - `file` 可赋给 `stream`，但 `stream` 不可赋给 `file`。
- `src/runtime/valuetype.h`
  - `file_native_type` 继续挂 `stream_ops`；
  - userdata 名保持 `"file"`。
- `src/interpreter/static_type.cpp`
  - 显示名加入 `file`；
  - task 显示保持 `task[T]`。

### builtin 注册与分发

- `src/runtime/builtin_ids.h`
  - 删除所有旧 file/fs ID；
  - 新增统一后的 fs/io ID；
  - 新增所有 `*_task` ID。
- `src/builtins/builtins.cpp`
  - 调整分发范围；
  - 删除旧 ID case。
- `src/interpreter/std_namespace.cpp`
  - `std.fs` 只保留路径/目录/open API；
  - `std.fs` 不再注册任何 stream 操作；
  - `std.io` 注册完整 stream API 与 task 版本；
  - 删除 `std.fs.path_*`。

### 实现文件

- `src/builtins/builtins_file.cpp`
  - 整文件读写改为 options dict；
  - 文本/字节彻底分离；
  - 删除文件句柄 read/write 实现。
- `src/builtins/builtins_bytes.cpp`
  - 删除 `file_read_bytes` / `file_write_bytes`；
  - 保留并归一化 `read_bytes` / `write_bytes` / `append_bytes`。
- `src/builtins/fs_extra.cpp`
  - `mkdir` / `remove` / `rename` / `copy` / `stat` / `glob` / `which` / `temp` 改为 options dict；
  - 删除 `path_*`；
  - 所有路径统一经过 `thread_resolve_path`；
  - 错误改为结构化 error。
- `src/builtins/io.cpp`
  - 所有可选参数改为 options dict；
  - 新增 `read_text` / `read_line_text` / `write_text`；
  - 补齐 task 版本；
  - `copy` 改为 src-first。
- `src/builtins/filetype.cpp`
  - 保留 `stream_ops`；
  - 扩展 task ops 以覆盖新增 task API；
  - 保持“同一文件同时只允许一个异步操作”的约束。
- `src/builtins/db.cpp`
  - 路径解析规则与 `std.fs` 对齐；
  - options key 归一化。
- `lib/std/path.skein`
  - 改为 options dict；
  - 删除 `AUTO` / `detect` / `join_list`；
  - 删除隐式 `std.fs.cwd()`；
  - `join` 改为接收 list。
- `lib/std/kv.skein`
  - 删除 `OpenOptions` 重载；
  - 统一 dict options。

### 静态类型

- `src/interpreter/typecheck_builtins.cpp`
  - 为所有 file/fs/io builtin 补齐签名；
  - 谓词返回 `bool`；
  - stream 读返回 `bytes | null` / `string | null`；
  - task 返回 `task[T]`；
  - `std.fs.open` 返回 `file`；
  - 删除 `std.fs.exists` 返回 `int` 的错误声明。

### 文档与测试

- `docs/stdlib.md`
  - 函数列表全量替换；
  - 示例全量替换；
  - 修复缺少必填参数的 `std.fs.open` 示例；
  - 增加指向本方案的链接。
- `SYNTAX.md`
  - 文件操作语法段全量替换。
- `docs/tutorial.md`
  - 更新 defer、文件句柄、路径、cwd 示例。
- `README.md`、`examples/`
  - 全量替换旧 API。
- 测试：
  - `tests/cases/io_scripts.py`
  - `tests/cases/paths.py`
  - `tests/cases/stdlib_builtins.py`
  - `tests/cases/typecheck.py`
  - `tests/cases/db.py`
  - 新增静态类型负例和运行时语义测试。

## 建议提交拆分

```text
1. Add concrete file type and full static signatures for file/stream builtins
2. Normalize std.io API around options dict and complete task pairs
3. Remove std.fs handle APIs and normalize path-based file operations
4. Rewrite std.path with explicit style options and remove fs.path_* helpers
5. Normalize std.db/std.kv path resolution and options
6. Update docs, examples, and tests for file API breaking change
7. Remove legacy builtin IDs and registrations
```

每个提交后至少运行：

```text
cmake --build build-release -j"$(nproc)"
python3 tests/test_skein.py "$(pwd)/build-release/skein"
ctest --test-dir build-release -R "skein_tests|skein_vm_tests|docs_sync_test|lint_tests" --output-on-failure -j"$(nproc)"
python3 tools/check_docs_sync.py
git diff --check
```

最后运行全量：

```text
ctest --test-dir build-release --output-on-failure -j"$(nproc)"
```

## 验收标准

重构完成后，下列行为必须成立：

```text
let f = std.fs.open("a.bin", "r");   // f: file, 可作为 stream
let b = std.io.read(f, 16);          // bytes | null
let s = std.io.read_text(f, 16);     // string | null
std.io.close(f);                     // bool
```

静态检查必须拒绝：

```text
std.fs.read_file("a.txt");           // 旧名不存在
std.fs.path_join("a", "b");          // 旧名不存在
std.fs.read(f, 16);                  // 旧名不存在
std.io.copy(dst, src);               // 参数顺序错误，src 必须在前
std.path.join("a", "b");             // join 接收 list
std.fs.mkdir(path, true);            // bool 必须放进 options
std.fs.exists(path) + 1;             // bool 不能当 int
```

运行时必须成立：

```text
std.fs.which("definitely-missing") == null
std.fs.glob("no-match-*") == []
std.io.eof(f) is bool
std.io.close(f) is bool
std.fs.write_text(path, "x") 返回写入字节数
std.io.read_exact 遇到提前 EOF 抛 io.unexpected_eof
```

同时：

- 所有旧 builtin 名在注册表中完全消失；
- 所有旧 builtin ID 完全删除；
- `tools/check_docs_sync.py` 通过；
- 全量 `ctest` 通过；
- 文档中不再出现 `std.fs.read_file` / `std.fs.path_*` / `std.fs.read` 等旧形式。

## 本次重构完成后的后续计划

以下内容在本次重构中保持现状，避免范围失控；但它们不是永久豁免，需在本次重构稳定后作为独立专项继续推进。所有后续专项都以本次归一化后的模块边界、options 规则、错误模型和 task 契约为基线，不再重新讨论这些基础决策。

### 1. 全 std 文件型配置字段归一化（P1，已完成）

目标：把散落在 `std.tls` / `std.http` 等模块中的文件路径型配置字段纳入统一的路径解析与命名规则。

范围：

- `ca_file`、`client_ca_file`、`cert_file`、`key_file`、`ca_path` 等证书相关字段；
- `output = "file"` 等文件目标配置；
- 其他名字含 `file` / `path` 且实际接受本地路径的 options key。

计划：

1. 全量盘点所有接受本地路径的 options key；
2. 统一命名为 `*_path`，例如 `ca_file` → `ca_path`；
3. 所有本地路径统一经过 `thread_resolve_path`，URI 保持 URI 语义；
4. 复用本次重构引入的 `fs.invalid_path` / `fs.not_found` / `fs.permission` 错误类型；
5. 在 `docs/stdlib.md` 中补充“路径型 option”的统一规则。

交付物：迁移表 + 运行时 `fs.*` 错误 kind 负例测试。

本轮实施细节：

- 本地文件路径型 key 统一改名为 `*_path`：`ca_file` → `ca_path`、
  `cert_file` → `cert_path`、`key_file` → `key_path`、
  `client_ca_file` → `client_ca_path`；SNI `certs[]` 条目同步改名；
  HTTP server 的 `cert` / `key`（含 `tls` 子字典）改为 `cert_path` /
  `key_path`。`std.log.new` 的 `path`、`std.config` 的 `path` 与
  `shared_state_path` 已是路径名，保留原名但补齐解析与错误语义。
- 所有上述本地路径在读取选项时经 `thread_resolve_path` 解析；URI / URL /
  配置键路径（如 `std.config` 的 `key_path`、HTTP request `path`）保持原语义。
- 路径类型错误抛 `fs.invalid_path`，文件不存在抛 `fs.not_found`，
  权限不足抛 `fs.permission`；PEM 内容错误仍保留 TLS 错误文本。
- `std.cache` 的 `ca_file` 同步改为 `ca_path`，最终经 `std.tls.client`
  使用同一套解析与错误规则。
- 交付物包含 `docs/migration.md` 迁移表、TLS / HTTP / cache / log 测试更新，
  以及非字符串路径选项的运行时 `fs.invalid_path` / `fs.not_found` 负例。

### 2. 标准流异步能力补齐（P1，已完成）

目标：让 `stdin` / `stdout` / `stderr` 与文件 stream 的能力边界一致。

计划：

1. 为 `std.io.stdin` 补齐 `read_task` / `read_line_task` / `read_text_task`；
2. 为 `std.io.stdout` / `std.io.stderr` 补齐 `write_task` / `write_all_task` / `write_text_task`；
3. 对平台不支持异步的标准流明确抛 `io.async_unsupported`，不静默降级；
4. 明确 `close(stdin/stdout/stderr)` 的语义：默认禁止关闭，避免影响宿主进程；
5. 补齐 task 成功/失败/超时测试。

交付物：stream 能力补齐提交 + stdio 语义文档。

本轮实施细节：

- 标准流继续以 `stdio` userdata 暴露，复用现有 `std.io.*_task` 注册名与
  builtin ID，不新增 ID、不重编号；
- 在 `kStdioOps` 上补 `read_async` / `write_async`，以 libuv `uv_fs_read` /
  `uv_fs_write` 对 fd 0/1/2 做真正的异步读写，沿用文件 stream 的
  `skein_async::prepare_async` / task 完成与超时语义；
- 不引入静默降级：`read_task` / `write_task` 遇到无异步能力的流时抛出
  `io.async_unsupported`（原为 `io.error`）；TTY 等不适合 `uv_fs_*` 的标准流
  由 `stdio_stream.cpp` 明确返回该错误；
- 新增 `io.not_closable`：`stdio_close` 默认拒绝关闭 stdin / stdout / stderr，
  底层 `FILE*` 不 `fclose`，`std.console.write` / `write_line` / `read_line` 不受影响；
- 测试落在 `tests/cases/io_scripts.py`（成功、失败、超时与 close 负例）和
  `tests/harness.py`（真实 pipe 标准流）。

### 3. 控制台辅助 API 归属（P2）

状态：**已完成**（2026-11-30）。

目标：把打印和输入类辅助 API 与通用 stream API 分开。

最终归属：

- `std.console.write(value, ...)` ← 原 `std.io.print`，写 stdout，不追加换行；
- `std.console.write_line(value, ...)` ← 原 `std.io.println`，写 stdout 并追加换行；
- `std.console.read_line([prompt])` ← 原 `std.io.input`，从 stdin 读取一行；
- `format` 判定为**纯格式化助手**，唯一公开入口是 `std.string.format`；原
  `std.io.format` 镜像删除，不迁入 `std.console`，避免与字符串格式化重复；
- 原 `std.io.print` / `println` / `format` / `input` 全部删除，不保留兼容别名；
- 根作用域便捷绑定 `print` / `println` / `input` 保留，语义与对应的
  `std.console.*` 一致；
- builtin ID 不变：`B_print` / `B_println` / `B_format` / `B_input` 只更换注册名，
  不重编号；诊断文案保持原有 case。

`std.io` 此后只保留 stream 抽象与标准流句柄（`stdin` / `stdout` / `stderr`），
不再承担控制台辅助职责。教程、示例、REPL 文档与全量测试已同步迁移。

交付物：本设计记录、破坏性变更实现、迁移表与测试更新。

### 4. `std.kv` 对象方法协议补齐（P2）

状态：**已完成**（2026-11-30）。

目标：保留 store 对象方法式调用，但让它的类型与异步边界清晰。

最终决策：

1. `kv.StoreApi` 补齐全部同步方法与 `*_task` 变体的签名；返回语义在 API
   文档中明确：`put` / `delete` / `clear` / `count` → `int`，`get` → `bytes?`，
   `has` / `close` → `bool`，`scan` → `list`。key / value 仍接受 string 或
   bytes，保持渐进类型，不把 `any` 参数收紧为新警告；
2. 写操作统一为“影响行数”（`int`）：`put` 恒返回 `1`，`delete` 返回删除条数，
   `clear` 返回清空条数；不再返回 `bool`；
3. 每个阻塞方法补 `*_task` 变体：`put_task` / `get_task` / `delete_task` /
   `has_task` / `scan_task` / `count_task` / `clear_task` / `close_task`，
   通过 `launch` 包装同一实现，不复制业务逻辑；
4. `std.kv` 自身错误统一为 `kv.*` kind：`invalid_key` / `invalid_value` /
   `invalid_prefix` / `invalid_limit` / `invalid_table` / `invalid_option` /
   `invalid_path` / `backend_unavailable` / `backend_error`。`std.db` 底层错误
   由 `_db_exec` / `_db_query` 捕获后包装为 `kv.backend_error`，不再直接暴露；
5. 不新增模块函数式包装 `std.kv.get(store, key)`：方法式调用已经是唯一入口，
   额外包装会制造第二套 API。

交付物：协议签名、task 变体、错误 kind、文档与测试更新。

### 5. 文件监听 API（P2）

状态：**已定稿并完成实现，使用 OS 原生后端**。

目标：提供真正的运行时文件监听能力，替代当前仅有 CLI `--watch` 的现状。
不使用轮询作为后端；CLI `--watch` 的轮询逻辑保持原样，不复用为 std API。

API：

```text
std.fs.watch(path, options = {}) -> watcher
watcher.events([timeout_ms]) -> list[dict]
watcher.events_task([timeout_ms]) -> task[list[dict]]
watcher.close() -> bool
```

- `path` 必须是非空字符串；相对路径按当前线程工作目录解析为绝对路径；
- 监听文件与目录使用同一入口：文件监听内部改为监听其父目录并按目标文件名过滤，
  这样 delete / rename 在所有平台都能可靠上报；
- `events()` 阻塞直到至少有一个事件或超时，返回事件列表；超时返回空列表；
  `timeout_ms` 省略时使用 options 的 `timeout_ms`（默认 5000）；
- `events_task()` 是 `events()` 的异步版本：调用时立即返回 task 句柄，
  等待在 fiber 中挂起执行，不阻塞创建 task 的线程；超时与取事件逻辑复用
  `events()`；
- `close()` 停止后台监听线程并释放平台句柄，重复关闭返回 `true`。

options 只接受以下 key：

- `recursive`：默认 `false`；仅对目录有效，监听整个子树；
- `filter`：默认 `null`；glob 字符串，只保留匹配的相对路径；
- `timeout_ms`：默认 `5000`；`events()` / `events_task()` 的默认等待上限。

事件 dict 字段：

- `type`：`create` / `modify` / `delete` / `rename` / `overflow`；
- `path`：绝对路径（本地路径统一为 `path` 字段）；
- `old_path`：仅 `rename` 事件提供；
- `is_dir`：是否为目录事件。

平台后端直接使用各平台内核事件源，不自行轮询：Windows 使用
`ReadDirectoryChangesW`（`CreateFileW` 打开目录、overlapped I/O），Linux 使用
`inotify_init1` / `inotify_add_watch`，macOS 使用 `FSEvents`（GCD 串行队列）。
后端线程只负责把内核事件映射成统一结构，再经线程安全队列交给
`events()` / `events_task()`。递归模式下 Windows 使用内核 subtree 监听，
Linux 遍历子目录逐个添加 watch 并在新建子目录时补加，macOS 的 FSEvents
本身按子树上报并过滤掉超出监听根目录的事件。文件监听统一通过父目录过滤
实现，以支持 delete / rename。事件去重与 `overflow` 在各后端统一映射：
内核队列溢出时只上报一条 `overflow` 事件，调用方应重新扫描目录恢复状态。

错误映射：

- 非字符串 / 空路径 → `fs.invalid_path`；
- 路径不存在 → `fs.not_found`；
- 权限不足 → `fs.permission`；
- 未知 option / 非法类型 → `fs.invalid_option`；
- 平台不支持或内核 API 初始化失败 → `fs.watch_unsupported`；
- 其他运行时监听错误 → `fs.watch_error`。

不新增回调式 API，也不新增 `read_task()` 别名：`events_task()` 是唯一异步入口。

交付物：builtin ID 追加 + 三平台实现 + 文档 + 平台矩阵测试。

### 6. `std.config` 独立库（P3）

结论：**应该单独提供 `std.config`**，但它只负责“配置层”，不负责格式解析，也不替代各模块自己的 options 校验。

理由：

- 配置文件有独立关注点：多来源覆盖、层合并、默认值、环境变量注入、类型解码、重载；
- `std.fs` 只应负责读文件，`std.json` 等只应负责解析格式，`std.env` 只应负责环境变量；
- 若把配置逻辑散落在 `std.http`、`std.tls`、`std.cache`、用户脚本里，路径解析和错误语义会再次分裂；
- 但配置文件不是新的文件操作层，不能重新打开 `std.fs` / `std.io` 的边界。

职责边界：

- 负责：文件加载、格式分派、层合并、key path 访问、typed decode、保存、基于 `std.fs.watch` 的重载；
- 不负责：重新实现 JSON/TOML/YAML 解析器；格式由 `std.json` 等独立模块或注册式 format handler 提供；
- 不负责：替 `std.http.server`、`std.tls.client` 等模块定义专属 options；模块仍自己校验最终 options；
- 不做内容嗅探式 `format = "auto"`；格式必须来自显式参数或文件扩展名映射。

建议 API 形态：

```text
std.config.load(path, options = {}) -> dict
std.config.load_text(text, options = {"format": "json" | "toml" | "yaml"}) -> dict
std.config.layers(layers, options = {}) -> dict
std.config.get(config, key_path, default) -> any
std.config.set(config, key_path, value) -> dict
std.config.decode(value, schema) -> T
std.config.env(prefix, options = {}) -> dict
std.config.save(path, value, options = {}) -> int
std.config.watch(path, options = {}) -> config_watcher
config_watcher.config()                       -> dict
config_watcher.events([timeout_ms])           -> list[dict]
config_watcher.events_task([timeout_ms])      -> task[list[dict]]
config_watcher.close()                        -> bool
```

所有阻塞入口提供 `*_task` 版本，`options` 统一包含 `format` / `encoding` / `timeout_ms` / `overwrite` 等键。`config.watch` 复用 `create` 的层选项，并额外接受 `defaults` 与 `timeout_ms`：前者是文件层之下的默认 dict，后者是 `events()` / `events_task()` 的默认等待毫秒数。文件层之外仍按 `defaults -> JSON 文件 -> 环境变量 -> overrides` 合并；底层复用 `std.fs.watch`，不引入轮询。

监听器在创建时同步加载一次配置，之后每次原生文件事件都会重新加载完整配置。`events()` 返回的配置事件包含 `type` / `path` / `is_dir`（rename 另有 `old_path`）、`ok`、`config` 和 `error`；`ok == true` 时 `config` 是重载后的完整配置且 `error == null`，失败时 `config` 保留上一次成功值、`error` 是结构化错误对象。错误 kind 沿用底层 `config.*` / `fs.*`，不重新包装。

错误 `kind` 使用 `config.*` 命名空间，例如：

```text
config.invalid_format
config.parse_error
config.merge_conflict
config.missing_key
config.decode_error
```

实现状态：JSON 子集已落地为 `lib/std/config.skein`，提供 `load` /
`load_task` / `save` / `save_task` / `env` / `layers` / `merge` / `create` /
`watch` / `get` / `has` / `set` / `snapshot` / `decode` 与类型化读取。分层顺序为
`defaults -> JSON 文件 -> 环境变量 -> overrides`。由于 Skein 的 dict/list 是
值语义，`set` 返回更新后的新 dict，而不是原地修改。`watch` 基于
`std.fs.watch` 自动重载完整配置，当前仅待 TOML 和 YAML 格式处理器。

前置依赖：

1. 本次文件 API 重构完成；
2. `std.fs.watch` 已落地；
3. `std.struct.decode` 对配置常用类型覆盖充分。

交付物：独立 `std.config` 提案 + 实现提交 + 分层覆盖/重载/错误语义测试。

### 后续执行顺序

建议按依赖顺序推进：

```text
1. 全 std 文件型配置字段归一化（已完成）
2. 标准流异步能力补齐（已完成）
3. 控制台辅助 API 归属（已完成）
4. std.kv 对象方法协议补齐（已完成）
5. 文件监听 API（已完成）
6. std.config 独立库
```

第 1～5 项均已完成；第 6 项依赖 `std.fs.watch` 提供配置重载，该依赖现已就绪。

## 一句话总结

> `std.fs` 管路径，`std.io` 管 stream，`std.path` 管字符串；所有可选参数进 `options`，所有阻塞操作配 `*_task`，所有失败用结构化 error，所有旧名直接删除。

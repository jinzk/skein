# 破坏性变更迁移指南

## `std.net` 句柄类型与 API 命名

本次重构不考虑向后兼容：旧名全部删除，不保留别名。详细方案见
[`network-api-refactor.md`](network-api-refactor.md)。

### 类型

| 旧语义 | 新类型 | 说明 |
| --- | --- | --- |
| `socket` 表示 TCP 已连接 socket | `tcp_socket` | 具体类型，运行时 userdata 名同为 `tcp_socket` |
| `listener` 等价于 `tcp_listener` | `tcp_listener` | 具体类型；`listener` 改为能力类型 |
| UDP socket | `udp_socket` | 具体类型，属于 `socket` 能力但不属于 `stream` |
| WebSocket | `websocket` | 具体类型，不属于 `socket` 或 `stream` 能力 |

能力类型通过 `native_type` 上的能力表匹配：

- `socket`：`tcp_socket`、`tcp_listener`、`udp_socket`；
- `listener`：`tcp_listener`；
- `stream`：`tcp_socket` 及其他流式句柄，不包括 `udp_socket`。

具体类型可以赋给对应能力类型，反向不允许。例如：

```text
let tcp: tcp_socket = std.net.tcp_connect("127.0.0.1", 8080);
let handle: socket = tcp;          // OK
let again: tcp_socket = handle;    // 静态错误
```

### 函数

| 旧名 | 新名 |
| --- | --- |
| `accept` / `accept_task` | `tcp_accept` / `tcp_accept_task` |
| `send` / `send_task` | `tcp_send` / `tcp_send_task` |
| `recv` / `recv_task` | `tcp_recv` / `tcp_recv_task` |
| `shutdown` / `shutdown_task` | `tcp_shutdown` / `tcp_shutdown_task` |
| `peer_addr` | `tcp_peer_addr` |
| `sendto` / `sendto_task` | `udp_sendto` / `udp_sendto_task` |
| `recvfrom` / `recvfrom_task` | `udp_recvfrom` / `udp_recvfrom_task` |

`close`、`local_addr`、`resolve`、`resolve_task` 名字保持不变，但 `socket`
参数现在表示能力类型，而不是 TCP 已连接 socket。`local_addr` 不再需要
`socket | udp_socket` 联合类型。

### 迁移示例

旧代码：

```text
let s = std.net.tcp_connect("127.0.0.1", 8080);
let peer = std.net.peer_addr(s);
std.net.send(s, "hello");
let data = std.net.recv(s, 4096);
std.net.shutdown(s);
std.net.close(s);
```

新代码：

```text
let tcp = std.net.tcp_connect("127.0.0.1", 8080);
let peer = std.net.tcp_peer_addr(tcp);
std.net.tcp_send(tcp, "hello");
let data = std.net.tcp_recv(tcp, 4096);
std.net.tcp_shutdown(tcp);
std.net.close(tcp);
```

UDP 代码相应改为 `udp_sendto` / `udp_recvfrom` 及其 `*_task` 形式。

## HTTP 客户端统一入口

`std.http2.*` 已全部删除，不保留别名。HTTP/1.1 与 HTTP/2 客户端统一到
`std.http.*`，通过 `options.protocol` 选择协议。详细方案见
[`http-client-unification.md`](http-client-unification.md)。

| 旧名 | 新名 | 说明 |
| --- | --- | --- |
| `std.http2.request` | `std.http.request` | 增加 `options.protocol: "http2"` |
| `std.http2.get` | `std.http.get` | 增加 `options.protocol: "http2"` |
| `std.http2.post` | `std.http.post` | 增加 `options.protocol: "http2"` |
| `std.http2.request_task` | `std.http.request_task` | 增加 `options.protocol: "http2"` |
| `std.http2.get_task` | `std.http.get_task` | 增加 `options.protocol: "http2"` |
| `std.http2.post_task` | `std.http.post_task` | 增加 `options.protocol: "http2"` |
| `std.http2.request_many` | `std.http.request_many` | 增加 `options.protocol: "http2"` |
| `std.http2.request_many_task` | `std.http.request_many_task` | 增加 `options.protocol: "http2"` |
| `std.http2.close` | `std.http.close` | 语义不变 |

`std.http.get(url)` 默认使用 `protocol: "auto"`：HTTPS 通过 ALPN 协商
`h2` / `http/1.1`，明文先按 HTTP/1.1 请求，失败后再探测 h2c 并以 HTTP/2 重试。
需要强制协议时显式传 `"http1"` 或 `"http2"`；使用 `body_stream` 的 h2c 请求必须
显式传 `"http2"`。所有响应都带 `protocol` 字段，HTTP/1.1 为
`"http/1.1"`，HTTP/2 为 `"h2"`。

旧代码：

```text
let a = std.http2.get("https://example.com/", {"decompress": true});
let b = std.http2.post(url, "payload");
```

新代码：

```text
let a = std.http.get("https://example.com/", {
  "protocol": "http2",
  "decompress": true
});
let b = std.http.post(url, "payload", {"protocol": "http2"});
```

`http2` 下 `follow_redirects`、`max_redirects`、`upgrade` 会显式报错；
`http1` 下 `settings`、`max_connections` 会显式报错。`max_header_bytes`
在 HTTP/2 下映射为 `settings.max_header_list_size`。

## 文件型配置字段归一化

本地文件路径型配置 key 统一使用 `*_path` 命名，并按调用线程 cwd 解析；不保留旧名别名。URI、配置键路径和 HTTP request `path` 不在本次改名范围内。

| 旧名 | 新名 | 适用范围 |
| --- | --- | --- |
| `ca_file` | `ca_path` | `std.tls.client`、`std.http` 客户端 TLS、`std.cache.open` |
| `cert_file` | `cert_path` | mTLS 客户端选项、SNI `certs[]` 条目 |
| `key_file` | `key_path` | mTLS 客户端选项、SNI `certs[]` 条目 |
| `client_ca_file` | `client_ca_path` | `std.tls.server`、`std.http.listen_tls`、`std.http.server` |
| `cert` / `key` | `cert_path` / `key_path` | `std.http.server` 的顶层 `tls` 配置和 listener dict |

路径型 option 的错误统一为：非字符串 `fs.invalid_path`，文件不存在 `fs.not_found`，权限不足 `fs.permission`。本地路径相对调用线程 cwd 解析；`std.log.new` 的 `path` 与 `std.http.serve_threads` 的 `shared_state_path` 保留原 key，但也按同一 cwd 规则解析。PEM 内容错误仍报告 TLS 错误文本。

旧代码：

```text
let r = std.http.get("https://example.com/", {
  "tls": {"ca_file": "ca.pem", "cert_file": "client.pem",
          "key_file": "client-key.pem"}
});
```

新代码：

```text
let r = std.http.get("https://example.com/", {
  "tls": {"ca_path": "ca.pem", "cert_path": "client.pem",
          "key_path": "client-key.pem"}
});
```

## 控制台辅助 API 迁移

打印和输入辅助 API 从 `std.io` 迁到新增的 `std.console`，旧名全部删除，不保留兼容别名。

| 旧名 | 新名 | 说明 |
| --- | --- | --- |
| `std.io.print` | `std.console.write` | 写 stdout，不追加换行 |
| `std.io.println` | `std.console.write_line` | 写 stdout，追加换行 |
| `std.io.input` | `std.console.read_line` | 从 stdin 读一行 |
| `std.io.format` | `std.string.format` | 纯格式化助手，不再属于 `std.io` |

根作用域 `print` / `println` / `input` 保留，分别等价于对应的 `std.console.*`。
`std.io` 此后只提供 stream 抽象与 `stdin` / `stdout` / `stderr` 句柄。
builtin ID（`B_print` / `B_println` / `B_format` / `B_input`）不重编号，诊断文案
保持原有 case；本次只改注册名。

旧代码：

```text
std.io.print("name=");
std.io.println(std.io.input("Name: "));
let s = std.io.format("{} + {}", 1, 2);
```

新代码：

```text
std.console.write("name=");
std.console.write_line(std.console.read_line("Name: "));
let s = std.string.format("{} + {}", 1, 2);
```

## `std.kv` 写操作返回语义

写操作统一返回影响行数（`int`），不再混用 `bool`：

| 方法 | 旧返回 | 新返回 |
| --- | --- | --- |
| `store.put` | `bool`（恒 `true`） | `int`（恒 `1`） |
| `store.delete` | `bool` | `int`（`0` / `1`） |
| `store.clear` | `int` | `int`（不变） |

`std.kv` 自身的错误 `kind` 统一到 `kv.*`；底层 `std.db` 错误会包装成
`kv.backend_error`。原先直接看到的 `fail` / `db.*` kind 不再从这里暴露。
`StoreApi` 补齐了同步方法与 `*_task` 变体的签名，并新增 `put_task` /
`get_task` / `delete_task` / `has_task` / `scan_task` / `count_task` /
`clear_task` / `close_task`；调用写法和其他方法语义不变，也不新增模块函数式包装。

## 进程 / 线程 API 清理

详细方案见 [`process-api-refactor.md`](process-api-refactor.md)。旧名全部删除，
不保留别名；已删除名字的 builtin ID 和诊断 case 继续保留，不重编号。

### 函数与返回形状

| 旧名 / 旧形状 | 新名 / 新形状 | 说明 |
| --- | --- | --- |
| `std.process.status` | `std.process.command_status` | 冗余别名删除 |
| `std.process.spawn_pipe(...)` 返回 `process_io` | 返回 `{"process": <spawn dict>, "io": <process_io>}` | 生命周期只由 `process` 字段控制 |
| `process_io.wait()` / `kill()` / `pid()` / `process` | 改用返回的 `process` 字段 | `process_io` 只做字节 I/O，不属于 `stream` |
| `std.process.wait(p, timeout_ms)` 超时 SIGTERM | 超时只报错，默认不杀进程 | 需要旧行为时传第三个 options：`{"terminate_on_timeout": true}`；也可显式 `kill` 后 `wait` |
| `std.thread.capabilities()` | `std.sys.capabilities()` | 返回字段不变；只追加 key，不重命名、不删除 |
| `std.thread.spawn_script_with_channel(script, msg, capacity[, options])` | `std.thread.spawn_script(script, msg, {"channel": capacity[, "entry": ...]})` | 子端仍注入 `ctx.handles["channel"]`，父端仍是 `thread.channel` |
| `std.thread.Channel.unbounded()` | 同名保留 | 现在是注册式静态成员，等价于 `Channel(-1)` |

### 静态类型

- `process` / `process_io` / `process_pipe` 是具体类型，`process_handle` 是能力类型；
- `process` 可赋给 `process_handle`，反向不允许；
- `process_pipe` 属于 `stream`，`process_io` 不属于 `stream`；
- `thread_endpoint` 属于 `endpoint`；`thread_future` / `worker_job` 属于 `job`。

### 迁移示例

旧代码：

```text
let piped = std.process.spawn_pipe("/bin/cat");
piped.write("hello");
piped.wait();
let caps = std.thread.capabilities();
let t = std.thread.spawn_script_with_channel("worker.skein", msg, 1);
```

新代码：

```text
let piped = std.process.spawn_pipe("/bin/cat");
piped["io"].write("hello");
std.process.wait(piped["process"]);
let caps = std.sys.capabilities();
let t = std.thread.spawn_script("worker.skein", msg, {"channel": 1});
let reply = t.channel.recv(1000);
```

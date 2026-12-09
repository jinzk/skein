# std.http server 示例

这个目录展示统一后的 `std.server.new(config)` 服务端写法。配置顺序是
**模型 → 策略 → 协议**：先选 `model`，再选 `strategy`，最后选 `protocol`。
协议是模型下面的一层，同一个 worker 可以服务于 HTTP/1.1 和 HTTP/2。

## 文件

- `worker.skein`：所有池模型共用的 `handle(req)` 入口；
- `server_threads.skein`：`model: "threads"` + `strategy: "dispatch"`；
- `server_processes.skein`：`model: "processes"` + `strategy: "reuse_port"`；
- `example.skein`：默认入口，按 `std.sys.os_info()["reuse_port"]` 选择以上一种模型。

`example.skein` 使用绑定端口 0 后打印实际端口的方式启动，因此测试脚本无需猜端口或探测空闲端口。示例设置 `limits.max_requests = 1`，请求完成后自动退出；需要常驻服务时把它改成 `0`。

## 运行

```bash
./build/skein examples/http/example.skein
```

另一个终端请求打印出来的端口：

```bash
curl http://127.0.0.1:<port>/hello
```

直接查看某一种模型：

```bash
./build/skein examples/http/server_threads.skein
./build/skein examples/http/server_processes.skein   # 仅 Linux/BSD
```

## 配置模型

```skein
let srv = std.server.new({
  "model": std.server.Model.Threads,        // Fiber / Threads / Processes
  "strategy": std.server.Strategy.Dispatch, // Auto / Dispatch / ReusePort
  "protocol": "auto",        // auto / http1 / http2
  "listen": {"host": "127.0.0.1", "port": 0},
  "entry": {"script": "worker.skein", "func": "handle"},
  "workers": 4,
  "limits": {"max_requests": 0}
});
std.console.write_line(str(srv.listener["port"]));
srv.serve();
```

| 字段 | 含义 |
|---|---|
| `model` | `fiber` 单进程事件循环；`threads` 线程池；`processes` 进程池 |
| `strategy` | `auto` 按平台解析；`dispatch` 主循环解析后派发；`reuse_port` worker 独立 accept |
| `protocol` | `auto` 按连接协商 h2/h1；`http1` 强制 1.1；`http2` 强制 2（要求 `reuse_port`） |
| `listen` | 监听地址；也可以直接传 `socket` 复用已有 listener |
| `tls` | `cert_path` / `key_path` 以及可选 `client_ca_path`、`client_auth`、`alpn`、`certs` |
| `entry` | pool 模型的 `script` 和 `func`；`fiber` 模型改用 `handler` 函数 |
| `workers` | pool 模型的 worker 数 |
| `limits` | `max_requests` / `max_connections` / `max_body_bytes` / `handler_timeout_ms` 等 |
| `require` / `on_unsupported` | 启动前能力校验与不支持时的行为 |

`Server` 方法：`start()`、`serve()`（start + join）、`join()`、`stop()`、
`shutdown()`、`stats()`、`capabilities()`。字段：`model`、`strategy`、
`protocol`、`served`、`started`、`listener`、`config`。

## 平台选择建议

| 平台 | 推荐配置 |
|---|---|
| Linux / BSD | `model: "processes"` + `strategy: "reuse_port"` + `protocol: "auto"` |
| Windows | `model: "threads"` + `strategy: "dispatch"` + `protocol: "http1"` |
| macOS | `model: "threads"` + `strategy: "dispatch"` + `protocol: "auto"` |

`protocol: "auto"` 在 TLS 下通过 ALPN 选择 `h2` / `http/1.1`，明文下探测
h2c preface 后回退 HTTP/1.1。`reuse_port` 只在 Linux/BSD 等平台可用；
Windows/macOS 显式指定会报错，`strategy: "auto"` 会回退到 `dispatch`。

完整 API 见 [docs/stdlib.md](../../docs/stdlib.md) 的 `std.server` 小节。

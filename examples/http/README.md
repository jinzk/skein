# std.http server 示例

这个目录展示 `std.http` 服务端的最小可运行写法，并显式覆盖线程池和进程池两种模式。

## 文件

- `worker.skein`：两种池共用的 `handle(req)` 入口，返回纯文本响应；
- `server_threads.skein`：`serve_threads` + `strategy: "dispatch"`；
- `server_processes.skein`：`serve_processes` + `strategy: "reuse_port"`；
- `example.skein`：默认入口，按 `thread_capabilities` 自动选择上面的一种模式。

`example.skein` 使用绑定端口 0 后打印实际端口的方式启动，因此测试脚本无需猜端口或探测空闲端口。示例设置 `max_requests: 1`，请求完成后自动退出；需要常驻服务时把它改成 `0`。

## 运行

```bash
./build/skein examples/http/example.skein
```

另一个终端请求打印出来的端口：

```bash
curl http://127.0.0.1:<port>/hello
```

直接查看某一种模式：

```bash
./build/skein examples/http/server_threads.skein
./build/skein examples/http/server_processes.skein   # 仅 Linux/BSD
```

## 平台选择建议

五种运行模式全部保留，由调用方选择：

| 模式 | 入口 | 适用平台 |
|---|---|---|
| 单线程（fiber 事件循环） | `std.http.serve` | 所有平台，轻量服务 |
| 线程池 + dispatch | `serve_threads` + `strategy: "dispatch"` | 所有平台 |
| 线程池 + reuse_port | `serve_threads` + `strategy: "reuse_port"` | Linux / BSD |
| 进程池 + dispatch | `serve_processes` + `strategy: "dispatch"` | 所有平台（能力受限） |
| 进程池 + reuse_port | `serve_processes` + `strategy: "reuse_port"` | Linux / BSD |

推荐（只是推荐，不强制）：支持 `reuse_port` 的平台用进程池 +
`reuse_port`，每个 worker 独立 bind/accept，`max_requests` /
`max_connections` 用共享 atomic 全局计数；不支持的平台用线程池 +
`dispatch` 或单线程。`strategy: "auto"` 按此规则解析；显式请求
`reuse_port` 在不支持的平台报错。`dispatch` 不支持
`stream_request_body` / WebSocket / SSE。平台名可用
`std.sys.os_info()["reuse_port"]` 判断；`example.skein` 直接读取该字段后
自行决定用进程池还是线程池，五种模式的完整列表见上表。

完整 API 和行为边界见 [docs/stdlib.md](../../docs/stdlib.md) 的 `std.http.serve_threads` / `std.http.serve_processes` 小节。

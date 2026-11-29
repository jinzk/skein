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

| 平台 | 推荐模式 | 原因 |
|---|---|---|
| Linux / BSD | `serve_processes` + `reuse_port` | 每个 worker 独立 bind/accept，`max_requests` / `max_connections` 用共享 atomic 全局计数，隔离性更好 |
| Windows | `serve_threads` + `dispatch` | 没有 `reuse_port`；dispatch 在主 event loop 处理 accept/TLS/keep-alive，请求交给线程池，不需要进程 IPC |
| macOS | `serve_threads` + `dispatch` | 当前不支持 `reuse_port`；与 Windows 一样回退到 dispatch |

`strategy: "auto"` 会按平台选择，但示例显式写出策略，便于看清两种模式的差别。如果确实需要在 Windows/macOS 上做进程隔离，可以用 `serve_processes` + `dispatch`，但它不支持 `stream_request_body` / WebSocket / SSE。

完整 API 和行为边界见 [docs/stdlib.md](../../docs/stdlib.md) 的 `std.http.serve_threads` / `std.http.serve_processes` 小节。

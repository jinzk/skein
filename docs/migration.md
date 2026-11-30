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

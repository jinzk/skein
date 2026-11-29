# `std.net` 句柄类型与 API 命名破坏性重构方案

状态：**提案，未实施**。

本方案不考虑向后兼容性，只考虑类型语义和 API 命名的合理性。目标是彻底拆分“具体协议句柄”和“能力接口”，并把 `std.net` 的操作按协议前缀化。

## 背景

当前网络句柄体系存在几处不一致：

1. 运行时 userdata 名叫 `tcp_socket`，静态类型却叫 `socket`；
2. `socket` 实际只表示 TCP 已连接 socket，但它还会匹配 `tcp_listener`，导致 `send(socket, ...)` 在静态检查阶段也能接受监听句柄；
3. UDP 加入后，静态类型叫 `udp_socket`，与运行时名一致，反而暴露出 TCP 那一侧的命名错位；
4. `send` / `recv` / `accept` / `shutdown` 是无协议前缀的通用名，但只适用于 TCP；`sendto` / `recvfrom` 又只适用于 UDP；
5. `local_addr` 目前需要写成 `socket | udp_socket` 联合类型，因为 `socket` 本身不够通用。

这些问题不是功能错误，但会让类型签名误导用户。

## 目标

- 具体类型与运行时 userdata 名一一对应；
- `socket` 不再表示“TCP socket”，而表示网络句柄的通用能力；
- `listener` 不再等价于 `tcp_listener`，而表示可 `accept` 的能力；
- 所有协议相关操作使用协议前缀；
- 通用操作只依赖能力类型，不再写联合类型；
- 静态检查彻底阻断 TCP / UDP / listener / stream 之间的误用。

## 目标类型体系

### 具体类型

具体类型名与运行时 userdata 名完全一致：

| 静态类型 / userdata 名 | 含义 |
| --- | --- |
| `tcp_socket` | TCP 已连接 socket |
| `tcp_listener` | TCP 监听 socket |
| `udp_socket` | UDP socket |
| `websocket` | WebSocket 连接 |

`udp_socket` 不需要改名；`websocket` 也不是裸 socket，名字已经足够清楚。

### 能力类型

能力类型通过内部结构匹配，不通过 userdata 名字匹配：

| 能力类型 | 含义 | 当前实现者 |
| --- | --- | --- |
| `socket` | 具备 `close` / `local_addr` 的网络句柄 | `tcp_socket`、`tcp_listener`、`udp_socket` |
| `listener` | 具备 `accept` 能力的句柄 | `tcp_listener` |
| `stream` | 具备流式读写能力的句柄 | `tcp_socket`、`file`、`tls_stream`、`buffered_stream`、`process_pipe` |

UDP 不是字节流，不应自动成为 `stream`。WebSocket 有自己的 `std.websocket.close`，不加入 `socket` 能力。

### 能力表设计

`native_type` 增加类似 `stream_ops` 的可选能力表：

```text
socket_ops    → TYPE_SOCKET
listener_ops → TYPE_LISTENER
stream_ops   → TYPE_STREAM
```

匹配规则：

- 具体类型（`tcp_socket` / `tcp_listener` / `udp_socket` / `websocket`）继续按 userdata 名字匹配；
- 能力类型（`socket` / `listener` / `stream`）按 `native_type` 上是否存在对应 ops 表匹配；
- 删除当前 `TYPE_SOCKET` 按 `tcp_socket` / `tcp_listener` 字符串匹配的逻辑；
- 删除当前 `TYPE_LISTENER` 按 `tcp_listener` 字符串匹配的逻辑。

## API 重命名

旧名全部删除，不保留别名。

### 通用操作

```text
close(handle)
local_addr(socket)
```

`local_addr` 直接接受能力类型 `socket`，不再写成 `socket | udp_socket` 联合类型。

DNS 解析不属于 TCP，保持不变：

```text
resolve(...)
resolve_task(...)
```

### TCP

```text
tcp_connect(...)                         → tcp_socket
tcp_listen(...)                          → tcp_listener
tcp_accept(listener[, timeout_ms])       → tcp_socket
tcp_send(tcp, data[, timeout_ms])        → int
tcp_recv(tcp, size[, timeout_ms])        → bytes
tcp_shutdown(tcp[, timeout_ms])          → null
tcp_peer_addr(tcp)                       → dict
```

Task 版：

```text
tcp_connect_task(...)
tcp_listen_task(...)
tcp_accept_task(...)
tcp_send_task(...)
tcp_recv_task(...)
tcp_shutdown_task(...)
```

删除旧名：

```text
accept
send
recv
shutdown
peer_addr
accept_task
send_task
recv_task
shutdown_task
```

### UDP

```text
udp_open([family])                       → udp_socket
udp_bind(...)                            → udp_socket
udp_sendto(udp, data, host, port[, ...]) → int
udp_recvfrom(udp, size[, timeout_ms])    → dict
udp_set_broadcast(udp, bool)
udp_set_multicast_loop(udp, bool)
udp_set_ttl(udp, ttl)
udp_set_multicast_ttl(udp, ttl)
udp_set_membership(udp, multicast, interface, mode)
```

Task 版：

```text
udp_bind_task(...)
udp_sendto_task(...)
udp_recvfrom_task(...)
```

删除旧名：

```text
sendto
recvfrom
sendto_task
recvfrom_task
```

### WebSocket

WebSocket API 保持现状：

```text
std.websocket.connect / connect_task
std.websocket.accept
std.websocket.send / send_task
std.websocket.receive / receive_task
std.websocket.ping
std.websocket.close
```

`std.io.read` / `std.io.write_all` 等流式 API 继续接受 `stream`；`tcp_socket` 因带 `stream_ops` 仍然可用，`udp_socket` 不可用。

## 旧名 → 新名迁移表

| 旧名 / 旧语义 | 新名 / 新语义 |
| --- | --- |
| `socket` 表示 TCP 已连接 socket | `tcp_socket` |
| `listener` 表示 `tcp_listener` | `tcp_listener` 为具体类型，`listener` 为能力类型 |
| `accept` | `tcp_accept` |
| `send` | `tcp_send` |
| `recv` | `tcp_recv` |
| `shutdown` | `tcp_shutdown` |
| `peer_addr` | `tcp_peer_addr` |
| `accept_task` | `tcp_accept_task` |
| `send_task` | `tcp_send_task` |
| `recv_task` | `tcp_recv_task` |
| `shutdown_task` | `tcp_shutdown_task` |
| `sendto` | `udp_sendto` |
| `recvfrom` | `udp_recvfrom` |
| `sendto_task` | `udp_sendto_task` |
| `recvfrom_task` | `udp_recvfrom_task` |
| `local_addr(socket)` 中的联合类型 | `local_addr(socket)` 中的能力类型 |

`close` / `local_addr` / `resolve` 名字不变，但 `socket` 的含义从“TCP 具体类型”变为“网络句柄能力”。

## 内部改动清单

1. `src/runtime/symbol.h`
   - 新增 `TYPE_TCP_SOCKET`、`TYPE_TCP_LISTENER`；
   - `TYPE_SOCKET` / `TYPE_LISTENER` 改为能力类型；
   - `TYPE_UDP_SOCKET` / `TYPE_WEBSOCKET` 保持具体类型；
   - `TYPE_STREAM` 保持能力类型。

2. `src/runtime/symbol.cpp`
   - 类型名表调整为：
     ```text
     tcp_socket   → TYPE_TCP_SOCKET
     tcp_listener → TYPE_TCP_LISTENER
     udp_socket   → TYPE_UDP_SOCKET
     websocket    → TYPE_WEBSOCKET
     socket       → TYPE_SOCKET（能力）
     listener     → TYPE_LISTENER（能力）
     stream       → TYPE_STREAM（能力）
     ```
   - `TYPE_SOCKET` 不再检查 `tcp_socket` / `tcp_listener` 字符串；
   - `TYPE_LISTENER` 不再检查 `tcp_listener` 字符串；
   - `TYPE_SOCKET` / `TYPE_LISTENER` 改为检查能力表指针。

3. `src/runtime/valuetype.h`
   - `native_type` 增加 `socket_ops`、`listener_ops` 可选指针，沿用 `stream_ops` 模式。

4. `src/builtins/net.cpp`
   - userdata 名改为 `tcp_socket` / `tcp_listener` / `udp_socket`；
   - 对应 `native_type` 挂上 `socket_ops` / `listener_ops` / `stream_ops`；
   - builtin 分发按新 ID 组织；
   - `net_shutdown()` 内部仍同时清理 TCP / UDP handle。

5. `src/runtime/builtin_ids.h`
   - 所有旧 builtin ID 改为带协议前缀的新 ID；
   - task ID 同步改名。

6. `src/builtins/builtins.cpp`
   - 更新分发范围检查，例如 `>= B_net_tcp_connect && <= B_net_udp_recvfrom_task`。

7. `src/interpreter/std_namespace.cpp`
   - 注册新 builtin 名，移除旧名。

8. `src/interpreter/typecheck_builtins.cpp`
   - 所有 `std.net.*` 签名按新类型重写；
   - `local_addr` 收 `socket`，删除 union；
   - `tcp_send` / `tcp_recv` / `tcp_shutdown` / `tcp_peer_addr` 收 `tcp_socket`；
   - `tcp_accept` 收 `listener`；
   - `udp_sendto` / `udp_recvfrom` 收 `udp_socket`。

9. `src/interpreter/static_type.cpp`
   - display 名改为具体类型名；
   - 能力类型 display 保持 `socket` / `listener` / `stream`。

10. `docs/stdlib.md`
    - 函数列表、示例、参数名全量替换；
    - 增加本迁移表。

11. 测试
    - `tests/cases/net.py`
    - `tests/cases/typecheck.py`
    - `tests/cases/stdlib_builtins.py`
    - 新增静态类型负例：
      - `tcp_send(tcp_listener, ...)` 必须报错；
      - `tcp_send(udp_socket, ...)` 必须报错；
      - `udp_sendto(tcp_socket, ...)` 必须报错；
      - `local_addr(udp_socket)` 必须通过；
      - `std.io.write_all(udp_socket, ...)` 必须报错。

12. `CHANGELOG.md` 或新增 `docs/migration.md`
    - 记录破坏性变更和完整迁移表。

## 建议提交拆分

1. `Refactor network handle types into concrete and capability types`
2. `Rename std.net TCP and UDP APIs with protocol prefixes`
3. `Update docs and tests for network API breaking change`

每个提交后至少运行：

```text
cmake --build build-msys2-jit -j 16
ctest --test-dir build-msys2-jit -R "skein_tests|skein_vm_tests|docs_sync_test|lint_tests" --output-on-failure
```

最后运行全量：

```text
ctest --test-dir build-msys2-jit -j 16 --output-on-failure
```

## 验收标准

重构完成后，下列行为必须成立：

```text
let s: socket = std.net.tcp_connect(...);   // 静态错误：tcp_send 需要 tcp_socket
let l: listener = std.net.tcp_listen(...);
std.net.tcp_send(l, "x");                   // 静态错误
std.net.tcp_accept(l);                      // OK

let u = std.net.udp_bind(...);
std.net.tcp_send(u, "x");                   // 静态错误
std.net.local_addr(u);                      // OK
std.io.write_all(u, "x");                   // 静态错误：UDP 不是 stream
```

同时：

- `docs_sync_test` 必须通过；
- 全量 `ctest` 必须通过；
- 所有旧 builtin 名在注册表中完全消失；
- `TYPE_SOCKET` 不再按 userdata 名字匹配 `tcp_listener`。

## 一句话总结

> 具体类型用协议名，能力类型用通用名；所有协议操作加前缀，旧名全部删除。

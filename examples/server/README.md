# 自定义服务示例

这些示例只使用基础库，不依赖 `std.server`：

```text
std.net       TCP listener / accept
std.io        stream read / write / close
std.tls       TLS server handshake
std.http      HTTP/1.1 accept / respond
std.http      HTTP/2 h2_session
std.ipc       POSIX shared counters
```

示例都是**最小单连接/单请求**版本：先打印绑定端口到 stdout，然后处理一次，
最后退出。便于手工运行和自动化 smoke test。

## custom_tcp_echo.skein

自定义 TCP echo：

```bash
./build/skein examples/server/custom_tcp_echo.skein
```

## custom_tls_echo.skein

需要 PEM 证书：

```bash
SKEIN_TLS_CERT=cert.pem SKEIN_TLS_KEY=key.pem \
  ./build/skein examples/server/custom_tls_echo.skein
```

## custom_http1.skein

使用 `std.http.listen` / `accept` / `respond`：

```bash
./build/skein examples/server/custom_http1.skein
```

## custom_h2.skein

低层 HTTP/2 服务端，需要启用 HTTP/2 的构建：

```bash
./build/skein examples/server/custom_h2.skein
```

客户端可以用：

```skein
let response = std.http.get("http://127.0.0.1:<port>/hello");
```

## custom_line_protocol.skein

Fiber-only 自定义协议，通过 `std.server.register_protocol` 接入：

```bash
./build/skein examples/server/custom_line_protocol.skein
```

客户端发送一行文本，服务端返回 `reply:<line>`。

## shared_counter.skein

POSIX-only 跨进程共享计数：

```bash
SKEIN_SHARED_STATE=/tmp/demo.state \
  ./build/skein examples/server/shared_counter.skein
SKEIN_SHARED_STATE=/tmp/demo.state \
  ./build/skein examples/server/shared_counter.skein
```

输出依次为：

```text
count=1
count=2
```

Windows 上 `std.ipc.shared_state` 返回 `ipc.unsupported_platform`。

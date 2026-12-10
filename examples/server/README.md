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

## custom_tcp_echo.ski

自定义 TCP echo：

```bash
./build/ski examples/server/custom_tcp_echo.ski
```

## custom_tls_echo.ski

需要 PEM 证书：

```bash
SKEIN_TLS_CERT=cert.pem SKEIN_TLS_KEY=key.pem \
  ./build/ski examples/server/custom_tls_echo.ski
```

## custom_http1.ski

使用 `std.http.listen` / `accept` / `respond`：

```bash
./build/ski examples/server/custom_http1.ski
```

## custom_h2.ski

低层 HTTP/2 服务端，需要启用 HTTP/2 的构建：

```bash
./build/ski examples/server/custom_h2.ski
```

客户端可以用：

```ski
let response = std.http.get("http://127.0.0.1:<port>/hello");
```

## custom_line_protocol.ski

Fiber-only 自定义协议，通过 `std.server.register_protocol` 接入：

```bash
./build/ski examples/server/custom_line_protocol.ski
```

客户端发送一行文本，服务端返回 `reply:<line>`。

## shared_counter.ski

POSIX-only 跨进程共享计数：

```bash
SKEIN_SHARED_STATE=/tmp/demo.state \
  ./build/ski examples/server/shared_counter.ski
SKEIN_SHARED_STATE=/tmp/demo.state \
  ./build/ski examples/server/shared_counter.ski
```

输出依次为：

```text
count=1
count=2
```

Windows 上 `std.ipc.shared_state` 返回 `ipc.unsupported_platform`。

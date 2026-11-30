# HTTP 客户端统一入口方案

状态：**已实施**。统一入口、协议探测、选项归一化、HTTP/1.1 `request_many`
与旧名删除均已完成；保留本文档作为设计记录。

本方案只处理客户端公开 API 的分层，不考虑向后兼容。目标是把 HTTP/1.1 与
HTTP/2 客户端合并为一套入口，传输差异在调用层内部消化。服务端已经完成同等
程度的统一（`b5cb6a8`），本方案是那一决策在客户端的延续。

## 背景

- 服务端：`std.http.server(config)` 是唯一入口，用 `protocol: "auto" | "http1" |
  "http2"` 选协议；旧 `std.http2.listen` / `listen_tls` / `serve` 已删除。
  实现上通过 `http.cpp:3551-3563` 把统一配置映射成
  `h2_connection_config`，再调用 `http2.cpp` 的 `http2_serve_connection`。
- 客户端：仍然是两套公开 API。`std.http.request` / `get` / `post` 及
  `*_task` 只支持 HTTP/1.1（`std_namespace.cpp:686-692`）；
  `std.http2.request` / `get` / `post` / `request_many` 及 `*_task` 独立注册
  （`std_namespace.cpp:710-720`）。

客户端没有合并是历史演进顺序造成的，不是传输层无法统一。

## 已经具备的统一基础

1. **共享 C++ 层**：`src/builtins/http.h:31-45` 明确标注 "Request context
   shared by HTTP/1.1 and HTTP/2"——`header_values` 字典、request id、JSON
   error response 是共享的；`request_body` 抽象（`19-24`）和
   `http_shared_state`（`11-17`）也共享。`http2.h:4` include `http.h` 并复用这些结构。
2. **响应 dict 几乎一致**：`http.cpp:988-999` 与 `http2.cpp:1430-1443` 都返回
   `status` / `status_text` / `headers` / `body` / `http_major` / `http_minor` /
   `set_cookie`。HTTP/2 只多 `protocol: "h2"`。
3. **通用能力已经双向覆盖**：cookie jar、自动解压、流式 body、`*_task`
   在两边都存在（`docs/stdlib.md:1247-1268`、`1409-1415`）。
4. **协议选择已有先例**：`protocol` 选项在服务端已经定义了 `auto` / `http1` /
   `http2` 的语义，客户端可以直接沿用。

## 目标

- 一套 `std.http.*` 客户端入口同时覆盖 HTTP/1.1 与 HTTP/2；
- `std.http2.*` 全部删除，不保留别名；
- 调用方只在 `options.protocol` 中表达协议偏好，其余选项协议无关；
- 内部按协议分流到现有两个后端，不合并 nghttp2 与 HTTP/1.1 解析器；
- 连接池对调用方透明，但内部按实际协议隔离；
- `auto` 模式在 HTTPS 上按 ALPN 协商；明文先按 HTTP/1.1 请求，失败后用
  h2c preface 探测，确认 h2 后重试并缓存结果。

## 目标 API

```text
std.http.request(method, url[, options])          → response
std.http.get(url[, options])                      → response
std.http.post(url[, body[, options]])             → response
std.http.request_task(method, url[, options])     → task
std.http.get_task(url[, options])                 → task
std.http.post_task(url[, body[, options]])        → task
std.http.request_many(requests[, options])        → list
std.http.request_many_task(requests[, options])   → task
```

`options.protocol` 与服务端 config 同语义：

| `protocol` | 行为 |
| --- | --- |
| `auto`（默认） | HTTPS 用 ALPN 协商 `h2` / `http/1.1`；HTTP 先尝试 HTTP/1.1，失败后探测 h2c 并以 HTTP/2 重试 |
| `http1` | 强制 HTTP/1.1 |
| `http2` | 强制 HTTP/2；HTTPS 未协商出 `h2` 报错，HTTP 使用 h2c prior knowledge |

`std.http.close(handle)` 保持不变，仍是释放低层 handle 的统一入口。

## 协议分流与连接池

客户端连接池是跨请求复用的有状态资源，分流必须避免跨协议复用：

- HTTP/1.1 池 key：scheme + host + port；keep-alive 空闲 30 秒关闭
  （`docs/stdlib.md:1182`）；
- HTTP/2 池 key：scheme + host + port + TLS 参数 + `settings`
  （`docs/stdlib.md:1455`）；
- `auto` 模式下，HTTPS 首次通过 ALPN 探测确定协议；HTTP 首次先按 HTTP/1.1
  发送，失败后用 h2c preface 探测并按需重试，结果按 origin 缓存；
  之后按解析出的协议进入对应池；池 key 必须包含已解析协议，
  否则同一 URL 的第二次请求可能错误复用不同协议的连接；
- `http1` / `http2` 强制模式下，池 key 直接包含显式协议。

分流发生在统一入口内部，两个后端继续独立维护各自的池，不需要合并解析器。

## 选项归一化

现有选项的兼容性如下：

| 选项 | HTTP/1.1 | HTTP/2 | 统一后的处理 |
| --- | --- | --- | --- |
| `headers` / `body` / `body_stream` / `on_body` | 支持 | 支持（`request_many` 单项也支持，`stdlib.md:1357`） | 协议无关，直接透传 |
| `timeout_ms` / `max_body_bytes` / `tls` | 支持 | 支持（`stdlib.md:1399`） | 协议无关 |
| `cookie_jar` / `decompress` | 支持 | 支持（`stdlib.md:1249`、`1268`） | 协议无关 |
| `follow_redirects` / `max_redirects` | 支持（`stdlib.md:1194-1211`） | 当前未实现 | `http2` 下显式报错，不静默忽略 |
| `upgrade` | 支持（`stdlib.md:1187`） | HTTP/2 extended CONNECT 未实现（`stdlib.md:519`、`583`） | `http2` 下显式报错 |
| `max_header_bytes` / `max_headers` | 支持（`stdlib.md:1277-1280`） | 通过 `settings.max_header_list_size`（`stdlib.md:1299`） | 保留原名，HTTP/2 映射到 settings |
| `settings` / `enable_push` | 无意义 | 支持（`stdlib.md:1442-1450`） | 仅 HTTP/2 有效；`http1` 下显式报错 |
| `max_connections` | 客户端未使用 | 支持（`stdlib.md:1299`） | 仅作为 HTTP/2 池选项 |

`http2` 下遇到不支持的选项必须报错，避免"看似成功但选项被忽略"。

## 响应形状

统一后所有响应都带 `protocol` 字段：

- HTTP/1.1：`"http/1.1"`（从 `http_major` / `http_minor` 生成）；
- HTTP/2：`"h2"`（现有 `http2.cpp:1439` 已经设置）。

其余字段沿用现状。`request_many` 的返回仍是按输入顺序排列的 list。

## `request_many` 的语义

`std.http2.request_many` 当前要求所有请求属于同一 origin，并在单连接上并发提交
多个 stream（`docs/stdlib.md:1354-1356`）。统一后：

- HTTP/2 后端：行为不变；
- HTTP/1.1 后端：用多个连接并发实现，结果顺序仍与输入顺序一致；
- 文档明确说明两者的并发实现不同，但返回语义相同；
- 单连接复用等 HTTP/2 特有优势不作为跨协议承诺。

## 不做的变更

- 不合并 HTTP/1.1 解析器与 nghttp2 实现；
- 不改变 `std.http.server` 的服务端入口；
- 不改变 `std.tls.*` 和 `std.net.*` 的既有 API；
- 不实现 HTTP/2 extended CONNECT；
- 不为旧 `std.http2.*` 保留别名；
- 不改变 `std.http.close` 的语义。

## 分阶段实施

### 阶段 1：统一入口与分流层

在 `std.http` 模块注册统一入口，增加 `options.protocol` 解析、
ALPN / h2c 探测和后端选择；响应补 `protocol` 字段。
此阶段曾保留 `std.http2.*` 以对照验证；阶段 3 已删除旧名。

### 阶段 2：能力对齐

按"选项归一化"表补齐错误处理和字段映射；实现 HTTP/1.1 的
`request_many` / `request_many_task`；统一池 key 与协议隔离。

### 阶段 3：删除旧名

删除 `std.http2.*` 全部公开注册与旧 builtin ID 的 dispatch 分支；
保留 ID 编号不重排。更新 `docs/stdlib.md`、`SYNTAX.md`、
`docs/migration.md` 和 `tests/cases/stdlib_builtins.py` 的已删别名检查。

### 阶段 4：验证

全量构建与 `ctest`；补充 HTTP/1.1、h2c、TLS ALPN、`auto` 回退、
选项报错、池隔离的回归用例。

## 验收标准

- 同一段调用代码只改 `options.protocol` 就能在 HTTP/1.1 / h2c / TLS h2 之间切换：
  ```text
  let r = std.http.get(url, {"protocol": "auto", "decompress": true});
  ```
- `protocol: "http2"` 且 HTTPS 未协商出 `h2` 时报错；`auto` 下回退 HTTP/1.1；
- `protocol: "http1"` 下传 `settings` 报错；`protocol: "http2"` 下传 `upgrade` 报错；
- 同一 origin 的 `auto` 请求在协议探测后不会跨协议复用连接；
- `body_stream` 在 `auto` 失败后不重试，h2c 流式上传需显式指定 `"http2"`；
- `std.http2.get` 等旧名全部不再注册；
- 全量 `ctest` 通过，`git diff --check` 干净。

## 风险与约束

- 明文 `auto` 的 h2c 探测只在 HTTP/1.1 失败后发生，且不重发已被服务端处理的
  请求；`body_stream` 不可重放，因此不参与自动重试；
- HTTP/1.1 的 `request_many` 用多连接实现，连接数上限和失败重试语义
  需要单独定义；
- `follow_redirects` 在 HTTP/2 下当前缺失，统一入口必须在阶段 2 前决定
  是补齐还是明确拒绝；
- builtin ID 只追加不重编号；已删除的 `B_http2_listen` 等保留 ID 占位。

# 进程 / 线程 / 子进程 API 重构计划

状态：**实施中（阶段 1：线程 / Channel 优先切片）**。

本计划只处理类型语义、能力分层和 API 边界，不考虑向后兼容。它借鉴
[`network-api-refactor.md`](network-api-refactor.md) 的机制，但不照搬其命名规则。

## 背景

进程管理相关 API 分散在 `std.sys`、`std.env`、`std.process`、`std.worker`、
`std.thread` 和 `std.task` 中，横跨多种执行模型：

- shell 命令：`std.process.command` / `command_status` / `run_command`；
- 直接子进程：`spawn_command`、管道、`process` 句柄；
- 编码入口 RPC：`run_entry` / `spawn_entry` / `run_function` / `spawn_function`；
- 子进程池：`std.worker`；
- 进程内 OS 线程与消息：`std.thread`；
- fiber 任务：`std.task`。

仓库历史上已经做过多次无兼容别名的破坏性整理（`66a365f` 重命名、
`07d13c4` 拆分 command/entry/function 形式、`12a5f26` 与 `81b70de` 删除兼容别名），
之后又持续增量扩展（`5211be1` RSS/子进程枚举、`2087f31` Channel 方向端点、
`82574ca` / `55ab817` 进程 IO 与 RPC）。本次是延续，而不是另起一套命名体系。

## 与 `std.net` 重构的关系

**复制机制，不复制命名规则**：

- 复制：具体类型名与运行时 userdata 名一致；能力类型按 `native_type` 上的
  ops 表匹配；静态签名覆盖 builtin；旧名全部删除不保留别名；迁移表。
- 不复制：协议前缀。进程/线程没有 TCP/UDP 那样的协议族，
  `spawn` / `submit` / `run` / `wait` / `join` 表达的是不同执行与所有权语义，
  强行加统一前缀会掩盖差异。
- 不把非 `std.task` 句柄改名为 `*_task`。公共 `*_task` 命名已经统一，
  内部 ID 中的 `_async` 只是编号遗留，不影响公开接口。

## 本轮优先切片：线程 / Channel

全面盘点后，线程 / Channel 沿用本计划，不另起文档；本轮先做"类型层"，
再处理边界清理。已确认的实现事实与决策：

- Channel 的"有向端点对"模型（`parent_to_child` / `child_to_parent` 两条
  lane，`capacity == -1` / `0` / `> 0` 分别表示无界 / rendezvous / 有界）
  是稳定设计，保留 `Channel(capacity) -> (parent_endpoint, child_endpoint)`，
  不回退到共享队列，也不改端点命名。
- 优先补齐静态类型：`thread`、`thread_message`、`thread_endpoint`、
  `thread_pool`、`thread_future` 作为具体类型；`endpoint`、`job` 作为能力类型。
  `endpoint` 由 `thread_endpoint` 的 ops marker 匹配，`job` 同时覆盖
  `thread_future` 与 `worker_job`。
- 优先补齐 `std.thread.*` 手写签名、userdata → 静态类型映射、capability
  单向匹配、receiver / 字段方法类型与 `needs_static_check` / `key_contract`
  覆盖。逐步类型仍然有效：`any` 不应产生新警告。
- 本轮保留 `Channel.unbounded()`、`std.thread.capabilities()`、
  `spawn_script_with_channel` 的公开入口不变，只在文档中标注其归属问题；
  三项破坏性清理放到阶段 2 统一处理，避免类型层和 API 删除互相干扰。
- 文档同步范围先覆盖 `docs/stdlib.md`、`docs/tutorial.md`、`SYNTAX.md` 的
  线程 / Channel 函数清单与返回形状；`tools/check_docs_sync.py` 的旧名检查
  继续保留，静态覆盖改由 `tests/cases/typecheck.py` 的正负例验证。

## 目标

1. 为进程/线程/worker 句柄建立静态类型，消除全部退化为 `userdata` 的现状；
2. 建立与 `std.net` 同构的能力类型层，只允许具体类型 → 能力类型；
3. 删除冗余别名和错位 API；
4. 明确 `process_io` 的所有权边界与流能力归属；
5. 明确 `process.wait(timeout_ms)` 的超时语义；
6. 统一文档签名清单与测试覆盖；
7. 保持 builtin ID 编号稳定，不重排。

## 当前问题清单

### 高优先级

1. **整个区域没有静态类型覆盖**。`src/interpreter/typecheck_builtins.cpp`
   中没有 `std.process` / `std.thread` / `std.worker` 签名；
   `src/interpreter/typecheck_types.cpp:76-95` 只映射 task/generator、网络具体类型和
   `stream_ops`，其余全部退化为 `TYPE_USERDATA`。错误只能在运行时暴露。
2. **`std.process.status` 是冗余别名**。它与 `command_status` 映射到同一个
   `B_command_status`（`src/interpreter/std_namespace.cpp:399-400`），而
   `tests/cases/stdlib_builtins.py:2148` 的已删别名检查没有覆盖它。
3. **`process_io` 边界混乱**。头文件声称只借用流句柄、不 spawn/wait/kill
   （`src/builtins/process_io.h:14-22`），但 `spawn_pipe` 会 spawn
   （`process_io.cpp:598-613`），`wait` / `kill` / `pid` 又是公开委托方法
   （`process_io.cpp:485-529`）；`std.process.io(process)` 实际要求带
   `stdin` / `stdout` 的 dict（`process_io.cpp:125-149`），文档却说接受 process
   句柄（`docs/stdlib.md:4562-4563`）；它表现像流却没有 `stream_ops`
   （`process_io.cpp:573-584`）。
4. **`process.wait(timeout_ms)` 超时会隐式发送 SIGTERM**
   （`src/builtins/process_spawn.cpp:1367-1377` 与
   `src/interpreter/event_loop.cpp:92-115`）。这与 `std.task.wait` 的超时语义不一致，
   文档未说明。
5. **`std.thread.capabilities()` 放错命名空间**。它返回的是 HTTP/服务端/网络能力
   （`src/builtins/thread_channel.cpp:2428-2469`、`docs/tutorial.md:2844-2870`），
   不是线程能力。

### 中优先级

6. 并发 API 返回形状不统一：`process.wait` → int、`process.result` 与 thread join →
   envelope dict、worker `call` / `wait` → `result`、`map` → 解包后的 list、
   thread future `wait` → 裸值或运行时错误、`try_wait` → dict。部分差异有语义理由，
   但需要静态签名和统一文档来约束。
7. `Channel.unbounded()` 仍是运行时特殊字段查找（`value_runtime.cpp:1205-1210`、
   `thread_channel.cpp:4347-4352`），不是真正注册的静态成员；已删别名测试
   （`stdlib_builtins.py:2149-2150`）确认 `unbounded_channel` 别名已移除。
8. `spawn_script_with_channel` 仍然注册并文档化（`std_namespace.cpp:441`、
   `stdlib.md:4502`），而同类旧名已删除。需要有意识地保留或改名。
9. 文档漂移：`stdlib.md` 有两份进程函数列表（`4157-4168` 与 `4469-4484`）；
   `SYNTAX.md:3447-3480` 与 `5812-5843` 漏掉 `spawn_pipe` / `io` / `run_entry` /
   `spawn_entry` / `run_function` / `spawn_function` / `result`；
   `tools/check_docs_sync.py:92-104` 只检查模块与函数名是否存在，不检查签名、
   返回形状、类型覆盖或 SYNTAX 函数体。

### 不作为重构驱动

10. 遗留 builtin ID（`builtin_ids.h:432-453`）和删除名的诊断 case
    （`thread_channel.cpp:4409-4419`）是为序列化稳定性保留的，应继续保留。
11. `std.process.command`（stdout 字符串）与 `run_command`
    （status/stdout/stderr dict）语义可区分，可以保留。

## 目标类型体系

### 具体类型

具体类型名与运行时 userdata 名一致，不修改运行时名字：

| 静态类型 / userdata 名 | 含义 | 证据 |
| --- | --- | --- |
| `process` | 直接子进程句柄 | `process_spawn.cpp:271-273` |
| `process_io` | 绑定进程管道的字节 I/O 适配器 | `process_io.cpp:573-584` |
| `process_pipe` | `spawn_command` 返回的管道，已有 `stream_ops` | `process_spawn.cpp:753-768` |
| `worker_pool` | 子进程池 | `worker_pool.cpp:109-123` |
| `worker_job` | 子进程池作业 | `worker_pool.cpp:133-147` |
| `thread` | OS 线程句柄 | `thread_channel.cpp:3818-3825` |
| `thread_message` | 线程消息 | `thread_channel.cpp:690-697` |
| `thread_endpoint` | Channel 的单向端点 | `thread_channel.cpp:1387-1394` |
| `thread_pool` | 线程池 | `thread_channel.cpp:2281-2288` |
| `thread_future` | 线程池作业 | `thread_channel.cpp:2290-2297` |

### 能力类型

能力类型使用通用名，通过 `native_type` 上的 ops 表匹配，不通过 userdata 名字匹配：

| 能力类型 | 含义 | 计划实现者 |
| --- | --- | --- |
| `process_handle` | 具备 `wait` / `kill` / `pid` | `process` |
| `job` | 具备 `wait` / `done` / `cancel` | `worker_job`、`thread_future` |
| `endpoint` | 具备 `send` / `recv` / `close` 的消息端点 | `thread_endpoint` |
| `stream`（已有） | 流式字节读写 | `process_pipe`、`tcp_socket`、`file`、`tls_stream`、`buffered_stream`；`process_io` 见阶段 2 决策 |

匹配规则与 `std.net` 一致：

- 具体类型按 userdata 名字匹配；
- 能力类型按 `native_type` 上的能力表存在与否匹配；
- 只允许具体类型 → 能力类型，不允许能力类型 → 具体类型；
- `worker_pool` / `thread_pool` / `thread_message` 只作为具体类型，不加入能力类型。

## API 定向清理

旧名全部删除，不保留别名。

### 删除冗余名

- 删除 `std.process.status`，保留 `std.process.command_status`。
- 明定 `std.process.command` 是 shell 输出助手，`run_command` 是捕获结果的接口，
  两者都保留并在文档中明确区分。

### `process_io` 边界

二选一，实施前定案：

- **方案 A（推荐）**：把 `process_io` 加入 `stream` 能力并保留 `wait` / `kill` /
  `pid` 委托方法，把它定义为"绑定进程管道的字节流适配器"；同步修正
  `process_io.h:14-22` 的注释和 `docs/stdlib.md` 中"接受 process 句柄"的描述。
- **方案 B**：从 `process_io` 移除 `wait` / `kill` / `pid`，强制调用方回到
  `process` 句柄；`process_io` 只保留字节 I/O 方法，并按是否实现 `stream_ops`
  决定是否加入 `stream`。

`spawn_pipe` 与 `io` 两个入口的返回形状保持区分，但文档必须说明谁拥有进程。

### `std.thread.capabilities()`

迁出 `std.thread`，候选目标为 `std.sys.capabilities()` 或拆分到
`std.http.server_capabilities()`；旧名删除。迁移时保留现有返回字段
（`http1` / `http2` / `reuse_port` / `dispatch` 等），只改变入口。

### `process.wait(timeout_ms)`

当前超时会隐式终止子进程。建议增加显式选项（例如 `terminate_on_timeout`，
默认 `false`）：默认只报超时错误，显式开启时才发送 SIGTERM。若选择保持现状，
必须在 `docs/stdlib.md` 和 `SYNTAX.md` 中明确写出该行为。

### `Channel.unbounded()`

推荐把它正式注册为 `Channel.unbounded` 静态成员并纳入文档/类型检查，
消除 `value_runtime.cpp` 的特殊字段查找；备选是要求统一使用 `Channel(-1)`，
此时需同步删除特殊处理和文档中的旧写法。

### `spawn_script_with_channel`

保留则必须在文档中与 `spawn_script` 明确区分；否则改为 `spawn_script` 的
channel 选项并删除旧入口。两种做法都要求更新已删别名测试。

## 静态签名覆盖

在 `src/interpreter/typecheck_builtins.cpp` 中增加与 `std.task` / `std.net` 同层的
签名，至少覆盖：

```text
std.process.command(...)                  → string
std.process.command_status(...)           → int
std.process.run_command(...)              → dict
std.process.spawn_command(...)            → process
std.process.spawn_pipe(...)               → process_io
std.process.io(...)                       → process_io
std.process.wait(process_handle[, int])   → int
std.process.kill(process_handle[, int])   → null
std.process.close(process_handle)         → null
std.process.pid(process_handle)           → int
std.process.result(process[, int])        → dict
std.worker.pool(...)                      → worker_pool
std.worker.submit(...)                    → worker_job
std.worker.call(...)                      → result
std.worker.map(...)                       → list
std.thread.Channel(int)                   → (endpoint, endpoint)
std.thread.spawn_script(...)              → thread
std.thread.select(list[endpoint][, int])  → dict
```

配套修改：

- 扩展 `src/interpreter/typecheck_types.cpp:76-95` 的 userdata → 静态类型映射；
- 在 `src/runtime/symbol.cpp` 与 `src/interpreter/static_type.cpp` 增加类型名和
  display 名；
- 确保 `src/interpreter/typecheck.cpp` 的 builtin 检查入口对这些路径生效
  （参见当前 `allow_builtin_check` 条件）；
- 新增能力 ops 表时追加在 `native_type` 末尾，不改变现有字段顺序。

## 不做的变更

- 不统一 `spawn` / `submit` / `run` / `call` / `map` 的执行模型命名；
- 不把非 `std.task` 句柄改名为 `*_task`；
- 不重编号 builtin ID；保留已删除名字的保留 ID 和诊断 case；
- 不改变 `std.sys` / `std.env` 的基础查询 API；
- 不为了类型统一而改变 worker 与 thread 的返回形状（改文档和签名即可）。

## 分阶段实施

### 阶段 1：类型层

按"目标类型体系"增加具体类型、能力类型和静态签名；不改任何公开函数名。
当前已完成"线程 / Channel 优先切片"；worker 侧同步补齐了 `worker_pool` /
`worker_job` 类型与 `job` 能力，进程侧类型仍按同一机制后续补齐。
此阶段完成后，错误应能在编译期暴露。

### 阶段 2：定向破坏性清理

执行"API 定向清理"中的删除与边界修正：删除 `status`、迁移
`capabilities()`、定案 `process_io`、明确 `wait` 超时语义、
处理 `Channel.unbounded` 与 `spawn_script_with_channel`。

### 阶段 3：文档与测试

- 合并 `docs/stdlib.md` 重复列表，统一 `SYNTAX.md` 函数清单；
- 扩展 `tools/check_docs_sync.py` 或新增测试，检查签名、返回形状、
  静态类型覆盖、已删别名和 userdata 名 ↔ 静态类型名一致性；
- 扩展 `tests/cases/stdlib_builtins.py` 的已删别名检查；
- 新增 `docs/migration.md` 的进程部分迁移表。

### 阶段 4：保持执行模型命名

本阶段是明确的"不做"清单，用于 review 时防止范围蔓延。

## 验收标准

以下误用必须成为静态错误：

```text
let job = std.worker.submit("f", []);
std.thread.select([job]);              // 期望 endpoint，得到 worker_job

let t = std.thread.spawn_script("f", msg);
std.io.write_all(t, "x");              // 期望 stream，得到 thread

let p = std.process.spawn_command("x");
std.worker.call(p, "f", []);           // 期望 worker_pool，得到 process

let h: process = std.process.spawn_command("x");
let raw: process_handle = h;           // OK
let again: process = raw;              // 反向不允许
```

同时要求：

- `std.process.status` 与迁移后的旧 `std.thread.capabilities()` 不再注册；
- 全量 `ctest` 通过；
- `git diff --check` 干净；
- 全仓扫描旧名，仅允许迁移文档中的"旧代码"示例出现。

## 风险与约束

- `process.wait` 超时语义变化会改变现有程序行为，必须在阶段 2 前定案并写明；
- `process_io` 两个方案对现有调用方影响不同，方案 B 的破坏性更大；
- builtin ID 保留删除名占位，新增 ID 只能追加在末尾；
- 静态签名需要覆盖 gradual typing：`any` 值不应因此产生新的类型警告
  （参见 `std.io.write_all` 的经历）。

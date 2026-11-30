# 容器与 `std.iter` API 调整计划

状态：**阶段 1–4 均已完成**。`size` 为不推荐使用的兼容别名；`length()`、receiver
`.iter()` 与 `std.iter.*` 是长期主路径，不新增 `std.string.iter` /
`std.bytes.iter` / `std.generator.iter`。

阶段 1 实施记录：

- `std.iter.keys` 改为与 `values` / `items` 一样只接受 dict，静态检查同步 `require_kind`；
- pair / tuple 的 `.iter()` 运行时本来就可用（pair/tuple 是 frozen list），真正缺口是静态
  `iterable_element` 把它们降级为 `any`；现已用 `join_types` 合并元素位置类型；
- `deque.pop_front` / `deque.pop_back` / `heap.pop` 的静态返回改为 `dict[string, any]`，
  与运行时 `{ok, ...}` 结构一致，`peek` 仍保持 `T?`；
- 同步更新 `docs/stdlib.md` 与 `tests/cases/typecheck.py`，构建、文档同步检查与全量
  Python 测试（AST / VM，跳过已知的 `language_core` 基线失败）均通过。

阶段 2 范围：`std.iter.map/filter` 的一等函数值 poly 不再写死 `list[T]`，改用
`Iterable[T]` 协议绑定元素类型，无法判定时回退 `any` 渐进处理，结果改为 `generator[U]`；
补 `take/drop/enumerate/collect` 的 poly 模板；含 `any` 分支的 union 期望类型按渐进处理，避免 first-class 回退路径产生新警告；`Iterable[T]` 静态匹配对自定义 generator 型 `iter` 直接绑定元素类型，仍拒绝返回非 generator 的 `iter`；`for_each` 静态拒绝已知非 callable；heap 比较器静态检查 `(T,T) -> bool`；
`std.generator.next/done/close` 静态拒绝已知非 generator，`any` 与 `null` 初始化哨兵继续
按渐进类型放行，保留运行时错误路径。

阶段 2 实施记录：

- `std.iter.map/filter` 的 poly 输入改为 `Iterable[T] | any`，结果分别为
  `generator[U]` / `generator[T]`；`take/drop/enumerate/collect` 补齐 poly 条目；
- `bind_type` 支持从 `Iterable[T]` 协议绑定静态类型变量，`Iterable` 静态匹配直接检查
  自定义类型的 `iter(self): generator[T]`；运行时物化已在阶段 4 完成；
- 含 `any` 分支的 union 期望类型不再触发静态检查，避免 first-class 回退路径产生警告；
- `for_each` 拒绝已知非 callable，`heap.new/from_list` 检查比较器 `(T,T) -> bool`；
- `generator.next/done/close` 拒绝已知非 generator，`any` 与 `null` 哨兵保持渐进；
- `docs/stdlib.md`、`tests/cases/typecheck.py` 与 `tests/cases/task_errors.py` 已同步；
  构建、文档同步与全量 `ctest`（AST / VM，跳过已知的 `language_core` 基线失败）通过。

阶段 3 收敛策略：`length` 为唯一规范名，`size` 保留为兼容别名且本阶段不产生警告；
长期迭代主路径定为 receiver `.iter()`（直接迭代）与 `std.iter.*`（通用惰性变换），
`std.dict.iter_*` / 容器模块 `iter` 保留为兼容入口；不新增 `std.string.iter` /
`std.bytes.iter` / `std.generator.iter`，统一用 `.iter()` 或 `std.iter.elements`。

阶段 4 统一策略：唯一协议仍是 `Iterable[T] = { iter(self) -> generator[T] }`；
`std.iter.*` 的输入物化调用同一个 `iter()` 协议入口，支持自定义 struct/enum 与
pair/tuple；`is Iterable` 对自定义 generator 型 `iter` 返回真。

阶段 3 实施记录：

- `docs/stdlib.md` 明确 `length` 为规范名、`size` 为不推荐使用的兼容别名，且本阶段
  不产生类型警告；`std.dict.iter_*` 与容器模块 `iter` 保留为兼容入口；
- 修复 AST / VM / JIT 三条 member-call 路径，内置容器的 `.size()` 与 `.length()`
  走同一内置入口，静态表中的 `size` 别名不再在运行时变成字段访问；
- 明确不新增 `std.string.iter` / `std.bytes.iter` / `std.generator.iter`，这些类型
  统一使用 `.iter()` 或 `std.iter.elements`；
- `tests/cases/typecheck.py` 锁定 `size` 别名在 warn 模式下无警告。

阶段 4 实施记录：

- `iter_source` 对自定义 struct/enum 调用 `iter(self)` 并校验返回 generator；
  `std.iter.elements/map/filter/take/drop/enumerate/collect/for_each` 与 `for` 循环
  共用同一协议入口，pair/tuple 继续由 list 分支覆盖；
- `iterable_element` 支持 `Iterable[T]` 命名协议和自定义 struct/enum 的
  `iter(self): generator[T]`，因此一等函数值与直接调用都能推断元素类型；
- `iterable_protocol_match` 直接检查自定义 `iter` 方法，泛型约束与 `Iterable[T]`
  注解现在接受 generator 型 `iter`、拒绝返回非 generator 的 `iter`；
- 修正 `check_arity` 固定参数个数诊断把实参数字写成期望数字的问题；
- `tests/cases/stdlib_builtins.py` 与 `tests/cases/typecheck.py` 覆盖自定义 Iterable
  的运行时与静态路径；构建、文档同步检查、全量 `ctest`（AST / VM / JIT，40/40，
  不再跳过 `language_core`）、`git diff --check` 均通过。

结论：**需要调整，但重点是统一迭代协议、修齐静态/运行时/文档签名、收敛冗余命名，不是做 `std.net` 式的 concrete/capability 大重构。**

## 背景

`docs/network-api-refactor.md` 解决的是"多种不透明 native 句柄之间的能力误用"。容器是语言内建值类型，已经有静态 `Iterable[T]` proto（`lib/std/traits.skein:9-14`）和 receiver method 表，不需要新增 `socket_ops` 式的运行时能力表。

容器与迭代器 API 已经历过几轮统一：

- `df96fa1` / `54c7c3b`：把 iterable 约束统一到 `Iterable` proto，for-in 统一走该协议；
- `5213873`：`len` → `length`，裸 `len` / `iter!` 完全移除，迭代器统一为 `iter()` / `std.iter.*`（涉及 98 个文件）；
- `9de3d77`：容器 length API 统一并增加默认 tuple；
- `8d2be4e`：增加默认 pair 构造与 `std.pair`。

当前问题属于这些清理之后的残留不一致，不是全新设计缺口。

## 为什么不适合照搬 `std.net`

迭代协议目前有**四套并行定义且互相漂移**：

1. `std.iter.*` 运行时走自己的 `iter_source::materialize` switch（`src/interpreter/iter.cpp:19-29, 73-145`）；
2. 静态 receiver method 表把多种类型映射到 `B_iter_elements`（`src/interpreter/typecheck.cpp:1900-1990`，尤其 `1981-1989`）；
3. 手写 `check_builtin` 与 poly signature 又是另一套（`src/interpreter/typecheck_builtins.cpp:150-208, 998-1016`）；
4. `std.traits.Iterable` 是 proto 级协议，且 `for` 与 `std.iter.*` 没有完全共用同一入口（`lib/std/traits.skein:9-14`、`typecheck.cpp:4306-4392`、`jit/jit_helpers.cpp:1806-1844`）。

`std.net` 的 concrete/capability 分层适用于 `tcp_socket` / `udp_socket` 这类不透明句柄；对普通容器值，`Iterable` proto + `iter(self)` 方法已经足够作为协议层。新增 `TYPE_ITERABLE` 这类 runtime/static kind 没有必要。

## P0：三处硬不一致

### 1. `std.iter.keys` / `values` / `items` 语义分叉（已修复）

- `std.iter.keys` 对非 dict 回退成普通 elements（`src/interpreter/iter.cpp:377-402`）；
- `std.iter.values` / `items` 严格拒绝非 dict（`iter.cpp:404-453`）；
- `std.dict.iter_keys` / `iter_values` / `iter_items` 只接受 dict；
- 文档只描述 `iter_*` 版本，未说明 `std.iter.keys` 的回退（`docs/stdlib.md:3908-3918`）。

建议统一为"`keys` / `values` / `items` 只用于 dict"。若保留回退语义，必须换独立名字并文档化。

### 2. pair / tuple `.iter()` 静态与运行时冲突（已修复）

- receiver 表和 poly 签名都支持（`typecheck.cpp` 的 BuiltinMethod 表、`typecheck_builtins.cpp` 的 `std.iter.elements`）；
- 文档与测试也期望可用（`SYNTAX.md`、`tests/skein/macros_iter.skein`）；
- 运行时 pair / tuple 是 `frozen` 的 `T_list`，`iter_source::materialize` 的 `T_list` 分支已覆盖，
  并不存在独立的 `T_tuple` / `T_pair` runtime kind；
- 真正缺口是静态 `iterable_element` 对 `TYPE_PAIR` / `TYPE_TUPLE` 返回 `any`，导致
  `let xs: list[int] = std.iter.collect((1, 2).iter())` 被误报为 `implicit list[any]`。

已通过 `join_types` 合并 tuple/pair 各位置元素类型修复，无需改 runtime materialize。

### 3. `deque.pop_*` / `heap.pop` 静态签名错误（已修复）

- 运行时返回 `{ok, ...}` dict（`src/builtins/builtins_deque.cpp:80-98, 196-244`、`builtins_heap.cpp:72-90, 181-203`）；
- 文档也如此描述（`docs/stdlib.md:3259`）；
- 但 poly 签名写成 `T?`（`typecheck_builtins.cpp:1296-1300, 1313-1314`），手写分支直接落到 `any`（`770-771, 826-827`）。

建议修静态返回结构为 `{ok, deque/heap, value}`，不改运行时。

## P1：静态签名缺口

| 缺口 | 证据 |
| --- | --- |
| `std.iter.map` / `filter` 的 poly 输入写死 `list[T]`、返回 `any` | `typecheck_builtins.cpp:998-1003`；测试反而固化此行为：`tests/cases/typecheck.py:1015-1019` |
| `take` / `drop` / `enumerate` / `collect` 无 poly 条目 | `typecheck_builtins.cpp:904-1318` 中无这些路径 |
| `for_each` 静态回调是 `(any,any)->null`，不检查 callable | `typecheck_builtins.cpp:1014-1016`；运行时才检查：`iter.cpp:511-515` |
| `std.heap.new` / `from_list` 直接调用未检查比较器签名 | `typecheck_builtins.cpp:774-790`；运行时检查：`builtins_heap.cpp:103-121` |
| `std.generator.next` 手写分支对非 generator 走 gradual `any`，与 poly 不一致 | `typecheck_builtins.cpp:115-140` 与 `1086-1089` |

## P2：命名冗余

- **`size` 与 `length` 并存**：`std.deque` / `heap` / `set` 都注册两者（`std_namespace.cpp:512-513, 528-529, 544-545`），re-export 包也保留（`lib/std/set.skein:14-15` 等）。文档已把 `length` 定为规范、`size` 为兼容别名（`stdlib.md:4519`），但测试仍大量使用 `size()`。
- **三套迭代入口**：容器惰性方法（`std.list.iter`、`std.dict.iter_*`）、通用 `std.iter.elements/keys/values/items`、receiver `.iter()`。`std.dict.iter` 与 `iter_items` 完全同 ID `B_iter_items`（`std_namespace.cpp:98, 101`），`std.iter.elements` 与各容器 `iter` 同为 `B_iter_elements`（`std_namespace.cpp:37, 63, 68, 85, 511, 527, 540`）。
- **namespace 不对称**：`"ab".iter()` / bytes / generator / pair / tuple 的 receiver `.iter()` 可用（`typecheck.cpp:1983-1989`），但 `std.string.iter` / `std.bytes.iter` / `std.generator.iter` 不存在（`std_namespace.cpp:106-119, 160-180, 663-669`）。
- **`range`**：只有 `std.utils.range`（`std_namespace.cpp:467-471`），没有 `std.range` 模块；不需要新增。

## P3：类型能力层

不照搬 `std.net` 的 native ops/capability 拆分。理由：

- `type_constraint_kind` 只有 `TYPE_LIST` / `DICT` / `DEQUE` / `HEAP` / `SET` / `GENERATOR` 等具体 kind，无 `TYPE_ITERABLE` / `COLLECTION` / `SEQUENCE`（`src/runtime/symbol.h:9-56`）；
- `Iterable` 是 proto 级静态能力（`PROTOCOL_BUILTIN_ITERABLE`，`src/runtime/structtype.h:30-38, 51-56`），内建类型 conformance 在 `structtype.cpp:463-493`；
- `value_is_iterable` 包含 list/dict/set/deque/heap/string/bytes/generator，不包含 pair/tuple（`structtype.cpp:509-530`），但 name 级检查包含（`463-467`）——这是 P0 第 2 项的根源之一。

若未来要做通用算法库，可在 proto 层新增 `Collection`（`length()` / `contains()`）和 `Sequence`（`iter()` / `length()` / 可选 `slice()`），而不是新增 runtime kind。

## 不建议删除的 API

- `std.iter.*` 现有 11 个函数：部分是唯一惰性操作入口，删除会破坏测试与文档；
- `std.dict.iter_items`：与 `std.dict.iter` 同 ID，但已进文档与测试；
- `size()` 兼容别名：文档已定义为兼容名，测试大量使用；
- `std.raw.*` 与 adapter：是默认参数的实现细节（`std_namespace.cpp:800-810`、`lib/std/internal/container_adapter.skein:1-71`），不能删；
- `std.utils.range`：不新增 `std.range` 替代。

可先标记 deprecated、后续大版本再删：`std.set/deque/heap.size`、`std.dict.iter_items`、`std.iter.elements`、`std.iter.keys/values/items`、`std.iter.for_each`。

## 分阶段实施

### 阶段 1：修 P0 硬不一致

统一 `keys/values/items` 语义；修复 pair/tuple `.iter()`；修正 deque/heap `pop` 静态返回结构。同步更新文档与测试。

### 阶段 2：修 P1 静态签名

修 `map/filter` poly；补 `take/drop/enumerate/collect` 签名；检查 `for_each` 回调；补 heap 比较器检查；统一 `generator.next` 行为。新增静态正负例测试。

### 阶段 3：收敛命名（deprecated）

`length` 为规范、`size` deprecated；`iter_*` 与 `std.iter.*` 二选一为长期主路径；补齐或明确否定 `std.string.iter` / `std.bytes.iter` / `std.generator.iter`。不直接删除入口。

### 阶段 4：迭代协议统一

确立唯一协议 `Iterable[T] = { iter(self) -> generator[T] }`，让 `std.iter.*` 输入物化走同一协议（支持用户 Iterable 与 pair/tuple），使 `for` 与 `std.iter.*` 共用入口。

## 验收标准

- `std.iter.keys([1,2])` / `values([1,2])` / `items([1,2])` 行为一致（全部拒绝或全部有明确语义），且文档写明；
- `iter((1,2))` 与 `(1,2).iter()` 行为一致；
- `deque.pop_front()` / `heap.pop()` 的静态类型与运行时 `{ok, ...}` 结构一致；
- `std.iter.map` 对 list / dict / generator / 用户 Iterable 的一等函数值路径都有正确静态签名；
- 全量 `ctest` 通过，`git diff --check` 干净。

## 风险与约束

- `std.iter.keys` 的回退语义可能被现有代码依赖，删除前需全仓搜索调用点；
- `size()` 在测试中大量使用，deprecated 阶段不能触发类型警告；
- 静态签名收紧必须保留 gradual typing：`any` 值不应产生新警告（参见 `std.io.write_all` 的经历）；
- builtin ID 只追加不重编号；adapter 与 `std.raw.*` 属于实现细节，不纳入公开 API 调整。

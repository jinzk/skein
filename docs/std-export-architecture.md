# std 模块导出接口

状态：已实现。

## 唯一 manifest

```text
lib/std/modules.skein
```

只声明模块来源，不声明成员：

```text
module utils = native;
module list = native;
module ffi = native if SKEIN_ENABLE_FFI;
module complex = script;
```

## 两种模块

### native

```text
module <name> = native;
```

对应 C++ 私有模块：

```text
std._<name>
```

整个私有模块的导出成为公共 `std.<name>`。关键字成员（`yield` / `int` /
`match` / `struct` 等）不需要在 Skein 源码里声明，因此不需要 raw identifier。

### script

```text
module <name> = script;
```

对应内嵌脚本：

```text
lib/std/<name>.skein
```

脚本可以私有导入 native 模块：

```skein
import std._complex as native;
```

## Resolver

所有入口走同一条路径：

```text
import std.<name>
std.<name>
import std; std.<name>
```

resolver 负责：

1. 查 `modules.skein`；
2. native 模块直接把私有 `_<name>` 挂到公共 `std.<name>`；
3. script 模块首次访问时加载脚本并缓存；
4. 返回同一个 namespace payload。

## 目录

```text
lib/std/modules.skein         唯一公共模块声明
lib/std/complex.skein         真实脚本模块
lib/std/linalg.skein
lib/std/nn.skein
lib/std/path.skein
...
lib/std/internal/             私有 adapter
```

不存在“纯重导出 `.skein`”文件，也不存在 `export native let` 模板列表。

## 已删除

```text
std.meta.native
public std.raw
per-module native re-export files
C++ public -> private alias table
native func / optional params 专用导出语法
```

## 验证

```text
ctest 42/42
check_docs_sync.py
check_boundaries.py
thread benchmark gate
```

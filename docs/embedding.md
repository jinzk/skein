# 宿主嵌入 C API

`src/engine/skein_engine.h` 提供 v1 嵌入 API。它把解释器的全局作用域、
默认 `std`、解析器状态和运行时 hook 封装成一个不透明的 `skein_engine`。
宿主可以用 C 或 C++ 调用，不需要接触内部 `value_t` / AST / VM 结构。

```text
E0  src/interpreter/script_eval.*   内部解析执行 helper
E1  src/engine/skein_engine.*       宿主 C API
E2  std.eval                        可选脚本层封装，尚未实现
```

## 构建与链接

CMake 目标：

```text
skein_engine        静态库，依赖 skein_builtins
```

宿主包含：

```c
#include "skein_engine.h"
```

`src/engine` 是公开 include 目录；其余内部头文件不需要暴露给宿主。

## 生命周期

```c
skein_engine_config config;
skein_engine_config_init(&config);

skein_engine *engine = skein_engine_new(&config);
if (!engine)
    return 1;

/* ... eval / call ... */

skein_engine_free(engine);
```

v1 约束：

```text
单个线程同时只能有一个 engine
一个 engine 只能由创建它的线程使用
不提供沙箱；脚本拥有进程权限
不承诺跨版本二进制 ABI；config 用 size 字段版本化
```

`config.size` 必须等于当前头文件的 `sizeof(skein_engine_config)`。
`config.typecheck`：

```text
0 = off
1 = loose
2 = warn（默认）
3 = strict
```

`source_path` 设置入口源文件的诊断名与相对 import 的基准目录；
`package_paths` 追加包搜索根。两者都可以为 `NULL`。

## 求值

```c
skein_value *result = NULL;
if (skein_engine_eval(engine, "1 + 2", &result) != SKEIN_OK) {
    fprintf(stderr, "%s: %s\n",
            skein_engine_last_error_kind(engine),
            skein_engine_last_error_message(engine));
    return 1;
}
```

语义：

```text
在 engine 的全局作用域执行
定义和 import 对后续 eval 保留
返回最后一条顶层表达式的值；没有表达式时返回 null
允许 import std / 本地包
运行时错误通过返回状态报告，不跨 C ABI 抛异常
解析错误的消息包含 source:line:column 和类别
```

`result` 由调用方拥有，必须用 `skein_engine_value_free` 释放：

```c
skein_engine_value_free(engine, result);
```

## 调用脚本函数

```c
skein_value *fn = skein_engine_global(engine, "add");
skein_value *args[2] = {
    skein_engine_int(engine, 2),
    skein_engine_int(engine, 3),
};
skein_value *answer = NULL;

if (skein_engine_call(engine, fn, args, 2, &answer) == SKEIN_OK) {
    int64_t value = 0;
    if (skein_engine_as_int(answer, &value))
        printf("%lld\n", (long long)value);
    skein_engine_value_free(engine, answer);
}

skein_engine_value_free(engine, args[0]);
skein_engine_value_free(engine, args[1]);
skein_engine_value_free(engine, fn);
```

参数在调用期间借用，不需要转移所有权。返回值由调用方拥有。

## 值所有权

```text
skein_engine_* 构造和 eval/call/get 返回：owned
skein_engine_call 参数：borrowed
skein_engine_list_push：转移 item 所有权
skein_engine_dict_set：转移 value 所有权
skein_engine_value_dup：新增一个 owned 引用
skein_engine_value_free：释放一个 owned 引用
```

所有值操作都应在 engine 创建线程上进行。禁止把值传给另一个 engine，
也禁止在 engine 释放后继续使用其值。

## 错误

失败调用返回 `SKEIN_ERROR`，并记录：

```c
skein_engine_last_error_kind(engine);
skein_engine_last_error_message(engine);
```

两个字符串在下一次同一 engine 的调用前有效。错误回调可选：

```c
static void on_error(void *userdata, const char *kind, const char *message) {
    fprintf(stderr, "%s: %s\n", kind, message);
}

config.userdata = app;
config.error = on_error;
```

## 类型访问

基础构造：

```text
skein_engine_null / bool / int / float / string / bytes / list / dict
```

读取：

```text
skein_engine_as_bool / as_int / as_float / as_string / as_bytes
skein_engine_list_len / list_get
skein_engine_dict_len / dict_get
```

`as_*` 在类型不匹配时返回 0，不进行隐式转换。字符串和字节指针在
对应 `skein_value` 存活期间有效。

## 最小 C 示例

```c
#include "skein_engine.h"
#include <stdio.h>

int main(void) {
    skein_engine_config config;
    skein_engine_config_init(&config);

    skein_engine *engine = skein_engine_new(&config);
    if (!engine)
        return 1;

    skein_value *result = NULL;
    if (skein_engine_eval(engine, "40 + 2", &result) == SKEIN_OK) {
        int64_t value = 0;
        if (skein_engine_as_int(result, &value))
            printf("%lld\n", (long long)value);
    } else {
        fprintf(stderr, "%s\n", skein_engine_last_error_message(engine));
    }

    skein_engine_value_free(engine, result);
    skein_engine_free(engine);
    return 0;
}
```

## 当前不做

```text
多 engine 共享值
热更新 / 模块卸载
不可信代码沙箱
跨版本 C ABI 兼容
std.eval 公共脚本 API
```

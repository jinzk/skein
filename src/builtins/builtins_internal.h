#ifndef SKEIN_BUILTINS_INTERNAL_H
#define SKEIN_BUILTINS_INTERNAL_H

#include "builtins.h"
#include "builtin_ids.h"
#include "builtin_enum.h"
#include "dict.h"
#include "encoding.h"
#include "eval.h"
#include "eval_helpers.h"
#include "filetype.h"
#include "format.h"
#include "platform.h"
#include "runtime_context.h"
#include "runtime_state.h"
#include "structtype.h"
#include "symbol.h"
#include "unicode.h"
#include "valuetype.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

struct value_t;

const char *math_builtin_name(int functype);
const char *tensor_builtin_name(int functype);

struct value_t *call_fn_builtin(
    int functype, const std::vector<struct value_t *> &args);

struct value_t *call_math_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_meta_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_deque_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_heap_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_set_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_list_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_dict_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_string_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_convert_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_file_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_text_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_bytes_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_tensor_builtin(
    int functype, const std::vector<struct value_t *> &args);
struct value_t *call_linalg_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

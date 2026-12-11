#include "builtin_registry.h"

#include "builtin_ids.h"

#include <cstring>
#include <string>
#include <unordered_map>

namespace ski {
namespace builtins {

namespace {

constexpr builtin_signature kNumToNum{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Number};
constexpr builtin_signature kNumToInt{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kNumToBool{
    1, {builtin_kind::Number, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Bool};
constexpr builtin_signature kNum2ToNum{
    2, {builtin_kind::Number, builtin_kind::Number, builtin_kind::Any},
    builtin_kind::Number};
constexpr builtin_signature kNum3ToNum{
    3, {builtin_kind::Number, builtin_kind::Number, builtin_kind::Number},
    builtin_kind::Number};
constexpr builtin_signature kIntToInt{
    1, {builtin_kind::Int, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kInt2ToInt{
    2, {builtin_kind::Int, builtin_kind::Int, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kTextToText{
    1, {builtin_kind::String, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::String};
constexpr builtin_signature kText2ToBool{
    2, {builtin_kind::String, builtin_kind::String, builtin_kind::Any},
    builtin_kind::Bool};
constexpr builtin_signature kText3ToText{
    3, {builtin_kind::String, builtin_kind::String, builtin_kind::String},
    builtin_kind::String};
constexpr builtin_signature kTextIntToText{
    2, {builtin_kind::String, builtin_kind::Int, builtin_kind::Any},
    builtin_kind::String};
constexpr builtin_signature kText2ToInt{
    2, {builtin_kind::String, builtin_kind::String, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kBytesToInt{
    1, {builtin_kind::Bytes, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Int};
constexpr builtin_signature kBytesIntToByte{
    2, {builtin_kind::Bytes, builtin_kind::Int, builtin_kind::Any},
    builtin_kind::Byte};
constexpr builtin_signature kBytes2ToBytes{
    2, {builtin_kind::Bytes, builtin_kind::Bytes, builtin_kind::Any},
    builtin_kind::Bytes};
constexpr builtin_signature kBytesToText{
    1, {builtin_kind::Bytes, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::String};
constexpr builtin_signature kTextToBytes{
    1, {builtin_kind::String, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Bytes};
constexpr builtin_signature kCharToBytes{
    1, {builtin_kind::Char, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Bytes};
constexpr builtin_signature kBytesToChar{
    1, {builtin_kind::Bytes, builtin_kind::Any, builtin_kind::Any},
    builtin_kind::Char};

constexpr builtin_module_spec kModules[] = {
    {"_math", "std.math"},
    {"_string", "std.string"},
    {"_bytes", "std.bytes"},
    {"_list", "std.list"},
    {"_tuple", "std.tuple"},
    {"_pair", "std.pair"},
    {"_fn", "std.fn"},
    {"_iter", "std.iter"},
    {"_dict", "std.dict"},
    {"_deque", "std.deque"},
    {"_heap", "std.heap"},
    {"_set", "std.set"},
    {"_json", "std.json"},
    {"_encoding", "std.encoding"},
    {"_unicode", "std.unicode"},
    {"_regex", "std.regex"},
    {"_time", "std.time"},
    {"_random", "std.random"},
    {"_ffi", "std.ffi"},
    {"_db", "std.db"},
    {"_tls", "std.tls"},
    {"_console", "std.console"},
    {"_env", "std.env"},
    {"_sys", "std.sys"},
    {"_crypto", "std.crypto"},
    {"_password", "std.password"},
    {"_compress", "std.compress"},
    {"_worker", "std.worker"},
    {"_entry", "std.entry"},
    {"_kv_rocks", "std.kv"},
    {"_kv_leveldb", "std.kv"},
    {"_type", "std.type"},
    {"_utils", "std.utils"},
    {"_ref", "std.ref"},
    {"_meta", "std.meta"},
    {"_enum", "std.enum"},
    {"_struct", "std.struct"},
    {"_native", "std.native"},
    {"_module", "std.module"},
    {"_generator", "std.generator"},
    {"_result", "std.result"},
    {"_error", "std.error"},
    {"_assert", "std.assert"},
    {"_log", "std.log"},
    {"_task", "std.task"},
};

constexpr builtin_spec kSpecs[] = {
    {B_sqrt, "_math", "sqrt", &kNumToNum},
    {B_exp, "_math", "exp", &kNumToNum},
    {B_math_exp2, "_math", "exp2", &kNumToNum},
    {B_math_expm1, "_math", "expm1", &kNumToNum},
    {B_log, "_math", "log", &kNumToNum},
    {B_math_log1p, "_math", "log1p", &kNumToNum},
    {B_abs, "_math", "abs", &kNumToNum},
    {B_sin, "_math", "sin", &kNumToNum},
    {B_cos, "_math", "cos", &kNumToNum},
    {B_tan, "_math", "tan", &kNumToNum},
    {B_asin, "_math", "asin", &kNumToNum},
    {B_acos, "_math", "acos", &kNumToNum},
    {B_atan, "_math", "atan", &kNumToNum},
    {B_atan2, "_math", "atan2", &kNum2ToNum},
    {B_math_sinh, "_math", "sinh", &kNumToNum},
    {B_math_cosh, "_math", "cosh", &kNumToNum},
    {B_math_tanh, "_math", "tanh", &kNumToNum},
    {B_math_asinh, "_math", "asinh", &kNumToNum},
    {B_math_acosh, "_math", "acosh", &kNumToNum},
    {B_math_atanh, "_math", "atanh", &kNumToNum},
    {B_pow, "_math", "pow", &kNum2ToNum},
    {B_floor, "_math", "floor", &kNumToInt},
    {B_ceil, "_math", "ceil", &kNumToInt},
    {B_round, "_math", "round", &kNumToInt},
    {B_trunc, "_math", "trunc", &kNumToInt},
    {B_log2, "_math", "log2", &kNumToNum},
    {B_log10, "_math", "log10", &kNumToNum},
    {B_hypot, "_math", "hypot", &kNum2ToNum},
    {B_min, "_math", "min", nullptr},
    {B_max, "_math", "max", nullptr},
    {B_math_sign, "_math", "sign", &kNumToNum},
    {B_math_clamp, "_math", "clamp", &kNum3ToNum},
    {B_math_fmod, "_math", "fmod", &kNum2ToNum},
    {B_math_mod, "_math", "mod", &kNum2ToNum},
    {B_math_is_nan, "_math", "is_nan", &kNumToBool},
    {B_math_is_inf, "_math", "is_inf", &kNumToBool},
    {B_math_is_finite, "_math", "is_finite", &kNumToBool},
    {B_math_cbrt, "_math", "cbrt", &kNumToNum},
    {B_math_erf, "_math", "erf", &kNumToNum},
    {B_math_erfc, "_math", "erfc", &kNumToNum},
    {B_math_gamma, "_math", "gamma", &kNumToNum},
    {B_math_lgamma, "_math", "lgamma", &kNumToNum},
    {B_math_copysign, "_math", "copysign", &kNum2ToNum},
    {B_math_nextafter, "_math", "nextafter", &kNum2ToNum},
    {B_math_fma, "_math", "fma", &kNum3ToNum},
    {B_math_gcd, "_math", "gcd", &kInt2ToInt},
    {B_math_lcm, "_math", "lcm", &kInt2ToInt},
    {B_math_isqrt, "_math", "isqrt", &kIntToInt},
    {B_math_ipow, "_math", "ipow", &kInt2ToInt},
    {B_math_degrees, "_math", "degrees", &kNumToNum},
    {B_math_radians, "_math", "radians", &kNumToNum},

    {B_len, "_string", "length", nullptr},
    {B_find, "_string", "find", &kText2ToInt},
    {B_substr, "_string", "substr", nullptr},
    {B_split, "_string", "split", nullptr},
    {B_trim, "_string", "trim", &kTextToText},
    {B_string_join, "_string", "join", nullptr},
    {B_string_replace, "_string", "replace", &kText3ToText},
    {B_string_starts_with, "_string", "starts_with", &kText2ToBool},
    {B_string_ends_with, "_string", "ends_with", &kText2ToBool},
    {B_string_contains, "_string", "contains", &kText2ToBool},
    {B_string_repeat, "_string", "repeat", &kTextIntToText},
    {B_string_trim_start, "_string", "trim_start", &kTextToText},
    {B_string_trim_end, "_string", "trim_end", &kTextToText},
    {B_string_to_lower, "_string", "to_lower", &kTextToText},
    {B_string_to_upper, "_string", "to_upper", &kTextToText},
    {B_string_builder, "_string", "builder", nullptr},
    {B_format, "_string", "format", nullptr},

    {B_len, "_bytes", "length", nullptr},
    {B_bytes_get, "_bytes", "get", &kBytesIntToByte},
    {B_bytes_slice, "_bytes", "slice", nullptr},
    {B_bytes_concat, "_bytes", "concat", &kBytes2ToBytes},
    {B_bytes_find, "_bytes", "find", nullptr},
    {B_bytes_hex, "_bytes", "hex", &kBytesToText},
    {B_bytes_from_hex, "_bytes", "from_hex", &kTextToBytes},
    {B_bytes_to_int, "_bytes", "to_int", nullptr},
    {B_int_to_bytes, "_bytes", "from_int", nullptr},
    {B_bytes_byte_order, "_bytes", "byte_order", nullptr},
    {B_bytes_to_string, "_bytes", "to_string", &kBytesToText},
    {B_bytes_from_string, "_bytes", "from_string", &kTextToBytes},
    {B_bytes_from_char, "_bytes", "from_char", &kCharToBytes},
    {B_char_from_bytes, "_bytes", "to_char", &kBytesToChar},

    {B_list, "_list", "new", nullptr},
    {B_len, "_list", "length", nullptr},
    {B_iter_elements, "_list", "iter", nullptr},
    {B_list_slice, "_list", "slice", nullptr},
    {B_list_contains, "_list", "contains", nullptr},
    {B_list_index, "_list", "index", nullptr},
    {B_list_reverse, "_list", "reverse", nullptr},
    {B_list_sort, "_list", "sort", nullptr},
    {B_list_sort_by, "_list", "sort_by", nullptr},
    {B_list_sort_desc, "_list", "sort_desc", nullptr},
    {B_list_is_sorted, "_list", "is_sorted", nullptr},
    {B_list_append, "_list", "append", nullptr},
    {B_list_map, "_list", "map", nullptr},
    {B_list_filter, "_list", "filter", nullptr},
    {B_list_reduce, "_list", "reduce", nullptr},
    {B_list_unique, "_list", "unique", nullptr},
    {B_list_unique_by, "_list", "unique_by", nullptr},
    {B_list_group_by, "_list", "group_by", nullptr},
    {B_list_chunk, "_list", "chunk", nullptr},
    {B_list_window, "_list", "window", nullptr},
    {B_list_zip, "_list", "zip", nullptr},
    {B_list_top_k, "_list", "top_k", nullptr},
    {B_list_binary_search, "_list", "binary_search", nullptr},
    {B_list_builder, "_list", "builder", nullptr},

    {B_tuple, "_tuple", "new", nullptr},
    {B_len, "_tuple", "length", nullptr},
    {B_iter_elements, "_tuple", "iter", nullptr},

    {B_pair, "_pair", "new", nullptr},
    {B_len, "_pair", "length", nullptr},
    {B_iter_elements, "_pair", "iter", nullptr},

    {B_fn_compose, "_fn", "compose", nullptr},
    {B_fn_pipe, "_fn", "pipe", nullptr},
    {B_fn_partial, "_fn", "partial", nullptr},
    {B_fn_identity, "_fn", "identity", nullptr},
    {B_fn_always, "_fn", "always", nullptr},

    {B_iter_map, "_iter", "map", nullptr},
    {B_iter_filter, "_iter", "filter", nullptr},
    {B_iter_take, "_iter", "take", nullptr},
    {B_iter_drop, "_iter", "drop", nullptr},
    {B_iter_enumerate, "_iter", "enumerate", nullptr},
    {B_iter_collect, "_iter", "collect", nullptr},
    {B_iter_for_each, "_iter", "for_each", nullptr},
    {B_iter_elements, "_iter", "elements", nullptr},
    {B_iter_keys, "_iter", "keys", nullptr},
    {B_iter_values, "_iter", "values", nullptr},
    {B_iter_items, "_iter", "items", nullptr},

    {B_dict, "_dict", "new", nullptr},
    {B_len, "_dict", "length", nullptr},
    {B_dict_get, "_dict", "get", nullptr},
    {B_dict_has, "_dict", "has", nullptr},
    {B_dict_keys, "_dict", "keys", nullptr},
    {B_dict_values, "_dict", "values", nullptr},
    {B_dict_items, "_dict", "items", nullptr},
    {B_iter_items, "_dict", "iter", nullptr},
    {B_iter_keys, "_dict", "iter_keys", nullptr},
    {B_iter_values, "_dict", "iter_values", nullptr},
    {B_iter_items, "_dict", "iter_items", nullptr},
    {B_dict_delete, "_dict", "delete", nullptr},
    {B_dict_merge, "_dict", "merge", nullptr},
    {B_dict_index_by, "_dict", "index_by", nullptr},

    {B_deque_new, "_deque", "new", nullptr},
    {B_deque_from_list, "_deque", "from_list", nullptr},
    {B_iter_elements, "_deque", "iter", nullptr},
    {B_deque_size, "_deque", "size", nullptr},
    {B_len, "_deque", "length", nullptr},
    {B_deque_push_front, "_deque", "push_front", nullptr},
    {B_deque_push_back, "_deque", "push_back", nullptr},
    {B_deque_peek_front, "_deque", "peek_front", nullptr},
    {B_deque_peek_back, "_deque", "peek_back", nullptr},
    {B_deque_pop_front, "_deque", "pop_front", nullptr},
    {B_deque_pop_back, "_deque", "pop_back", nullptr},
    {B_deque_to_list, "_deque", "to_list", nullptr},

    {B_heap_new, "_heap", "new", nullptr},
    {B_heap_from_list, "_heap", "from_list", nullptr},
    {B_iter_elements, "_heap", "iter", nullptr},
    {B_heap_size, "_heap", "size", nullptr},
    {B_len, "_heap", "length", nullptr},
    {B_heap_peek, "_heap", "peek", nullptr},
    {B_heap_push, "_heap", "push", nullptr},
    {B_heap_pop, "_heap", "pop", nullptr},
    {B_heap_to_list, "_heap", "to_list", nullptr},

    {B_set_new, "_set", "new", nullptr},
    {B_set_from_list, "_set", "from_list", nullptr},
    {B_iter_elements, "_set", "iter", nullptr},
    {B_set_add, "_set", "add", nullptr},
    {B_set_remove, "_set", "remove", nullptr},
    {B_set_has, "_set", "has", nullptr},
    {B_set_size, "_set", "size", nullptr},
    {B_len, "_set", "length", nullptr},
    {B_set_values, "_set", "values", nullptr},
    {B_set_union, "_set", "union", nullptr},
    {B_set_intersect, "_set", "intersect", nullptr},
    {B_set_difference, "_set", "difference", nullptr},
    {B_set_is_subset, "_set", "is_subset", nullptr},

    {B_json_parse, "_json", "parse", nullptr},
    {B_json_try_parse, "_json", "try_parse", nullptr},
    {B_json_stringify, "_json", "stringify", nullptr},

    {B_encoding_decode, "_encoding", "decode", nullptr},
    {B_encoding_encode, "_encoding", "encode", nullptr},
    {B_encoding_supports, "_encoding", "supports", nullptr},
    {B_encoding_error_mode, "_encoding", "error_mode", nullptr},
    {B_encoding_base64_encode, "_encoding", "base64_encode", nullptr},
    {B_encoding_base64_decode, "_encoding", "base64_decode", nullptr},
    {B_encoding_url_encode, "_encoding", "url_encode", nullptr},
    {B_encoding_url_decode, "_encoding", "url_decode", nullptr},

    {B_unicode_normalize, "_unicode", "normalize", nullptr},
    {B_unicode_is_normalized, "_unicode", "is_normalized", nullptr},
    {B_unicode_normalization_form, "_unicode", "normalization_form", nullptr},
    {B_unicode_version, "_unicode", "version", nullptr},
    {B_unicode_casefold, "_unicode", "casefold", nullptr},

    {B_regex_match, "_regex", "match", nullptr},
    {B_regex_search, "_regex", "search", nullptr},
    {B_regex_find_all, "_regex", "find_all", nullptr},
    {B_regex_replace, "_regex", "replace", nullptr},
    {B_regex_split, "_regex", "split", nullptr},

    {B_time_now, "_time", "now", nullptr},
    {B_time_now_ms, "_time", "now_ms", nullptr},
    {B_time_monotonic_ms, "_time", "monotonic_ms", nullptr},
    {B_time_utc_offset, "_time", "utc_offset", nullptr},
    {B_time_format, "_time", "format", nullptr},
    {B_time_parse, "_time", "parse", nullptr},
    {B_time_sleep, "_time", "sleep", nullptr},

    {B_random_seed, "_random", "seed", nullptr},
    {B_random_int, "_random", "int", nullptr},
    {B_random_float, "_random", "float", nullptr},
    {B_random_bytes, "_random", "bytes", nullptr},
    {B_random_choice, "_random", "choice", nullptr},
    {B_random_shuffle, "_random", "shuffle", nullptr},
    {B_random_uuid, "_random", "uuid", nullptr},

    {B_ffi_open, "_ffi", "open", nullptr},
    {B_ffi_close, "_ffi", "close", nullptr},
    {B_ffi_call, "_ffi", "call", nullptr},
    {B_ffi_call_async, "_ffi", "call_async", nullptr},
    {B_ffi_call_address, "_ffi", "call_address", nullptr},
    {B_ffi_call_variadic, "_ffi", "call_variadic", nullptr},
    {B_ffi_buffer, "_ffi", "buffer", nullptr},
    {B_ffi_buffer_len, "_ffi", "buffer_len", nullptr},
    {B_ffi_buffer_bytes, "_ffi", "buffer_bytes", nullptr},
    {B_ffi_buffer_free, "_ffi", "buffer_free", nullptr},
    {B_ffi_struct, "_ffi", "struct", nullptr},
    {B_ffi_pointer, "_ffi", "pointer", nullptr},
    {B_ffi_array, "_ffi", "array", nullptr},
    {B_ffi_signature, "_ffi", "signature", nullptr},
    {B_ffi_new, "_ffi", "new", nullptr},
    {B_ffi_alloc, "_ffi", "alloc", nullptr},
    {B_ffi_ptr, "_ffi", "ptr", nullptr},
    {B_ffi_deref, "_ffi", "deref", nullptr},
    {B_ffi_offset, "_ffi", "offset", nullptr},
    {B_ffi_cast, "_ffi", "cast", nullptr},
    {B_ffi_get, "_ffi", "get", nullptr},
    {B_ffi_set, "_ffi", "set", nullptr},
    {B_ffi_to_dict, "_ffi", "to_dict", nullptr},
    {B_ffi_sizeof, "_ffi", "sizeof", nullptr},
    {B_ffi_alignof, "_ffi", "alignof", nullptr},
    {B_ffi_offsetof, "_ffi", "offsetof", nullptr},
    {B_ffi_address_of, "_ffi", "address_of", nullptr},
    {B_ffi_callback, "_ffi", "callback", nullptr},
    {B_ffi_manifest, "_ffi", "manifest", nullptr},
    {B_ffi_constant, "_ffi", "constant", nullptr},
    {B_ffi_symbol, "_ffi", "symbol", nullptr},
    {B_ffi_string, "_ffi", "string", nullptr},
    {B_ffi_variable, "_ffi", "variable", nullptr},
    {B_ffi_set_variable, "_ffi", "set_variable", nullptr},
    {B_ffi_retain, "_ffi", "retain", nullptr},
    {B_ffi_errno, "_ffi", "errno", nullptr},
    {B_ffi_set_errno, "_ffi", "set_errno", nullptr},
    {B_ffi_type_lookup, "_ffi", "type", nullptr},
    {B_ffi_function, "_ffi", "function", nullptr},
    {B_ffi_declare, "_ffi", "declare", nullptr},

    {B_db_open, "_db", "open", nullptr},
    {B_db_exec, "_db", "exec", nullptr},
    {B_db_query, "_db", "query", nullptr},
    {B_db_begin, "_db", "begin", nullptr},
    {B_db_commit, "_db", "commit", nullptr},
    {B_db_rollback, "_db", "rollback", nullptr},
    {B_db_close, "_db", "close", nullptr},
    {B_db_migrate, "_db", "migrate", nullptr},
    {B_db_pool, "_db", "pool", nullptr},
    {B_db_drivers, "_db", "drivers", nullptr},
    {B_db_available, "_db", "available", nullptr},

    {B_tls_client, "_tls", "client", nullptr},
    {B_tls_server, "_tls", "server", nullptr},
    {B_tls_alpn, "_tls", "alpn", nullptr},
    {B_tls_reused, "_tls", "reused", nullptr},
    {B_tls_peer_subject, "_tls", "peer_subject", nullptr},
    {B_tls_server_name, "_tls", "server_name", nullptr},
    {B_tls_client_auth, "_tls", "client_auth", nullptr},
    {B_console_write, "_console", "write", nullptr},
    {B_console_write_line, "_console", "write_line", nullptr},
    {B_print, "_console", "print", nullptr},
    {B_println, "_console", "print_line", nullptr},
    {B_console_read_line, "_console", "read_line", nullptr},
    {B_input, "_console", "input", nullptr},
    {B_env_get, "_env", "get", nullptr},
    {B_env_has, "_env", "has", nullptr},
    {B_env_set, "_env", "set", nullptr},
    {B_env_unset, "_env", "unset", nullptr},
    {B_env_all, "_env", "all", nullptr},
    {B_sys_args, "_sys", "args", nullptr},
    {B_sys_script, "_sys", "script", nullptr},
    {B_sys_executable, "_sys", "executable", nullptr},
    {B_sys_exit, "_sys", "exit", nullptr},
    {B_sys_is_main, "_sys", "is_main", nullptr},
    {B_sys_os_info, "_sys", "os_info", nullptr},
    {B_sys_capabilities, "_sys", "capabilities", nullptr},
    {B_sys_drain_requested, "_sys", "drain_requested", nullptr},
    {B_sys_drain_remaining_ms, "_sys", "drain_remaining_ms", nullptr},
    {B_sys_drain_expired, "_sys", "drain_expired", nullptr},
    {B_sys_drain_effective_timeout, "_sys", "drain_effective_timeout", nullptr},
    {B_crypto_sha256, "_crypto", "sha256", nullptr},
    {B_crypto_hmac_sha256, "_crypto", "hmac_sha256", nullptr},
    {B_crypto_sha256_bytes, "_crypto", "sha256_bytes", nullptr},
    {B_crypto_hmac_sha256_bytes, "_crypto", "hmac_sha256_bytes", nullptr},
    {B_password_hash, "_password", "hash", nullptr},
    {B_password_verify, "_password", "verify", nullptr},
    {B_compress_gzip, "_compress", "gzip", nullptr},
    {B_compress_gunzip, "_compress", "gunzip", nullptr},
    {B_compress_zlib, "_compress", "zlib", nullptr},
    {B_compress_unzlib, "_compress", "unzlib", nullptr},
    {B_compress_deflate, "_compress", "deflate", nullptr},
    {B_compress_inflate, "_compress", "inflate", nullptr},
    {B_worker_pool, "_worker", "pool", nullptr},
    {B_worker_call, "_worker", "call", nullptr},
    {B_worker_map, "_worker", "map", nullptr},
    {B_worker_submit, "_worker", "submit", nullptr},
    {B_worker_submit_bytes, "_worker", "submit_bytes", nullptr},
    {B_worker_call_bytes, "_worker", "call_bytes", nullptr},
    {B_worker_wait, "_worker", "wait", nullptr},
    {B_worker_shutdown, "_worker", "shutdown", nullptr},
    {B_worker_stats, "_worker", "stats", nullptr},
    {B_entry_encode, "_entry", "encode", nullptr},
    {B_kv_rocks_available, "_kv_rocks", "available", nullptr},
    {B_kv_rocks_open, "_kv_rocks", "open", nullptr},
    {B_kv_rocks_put, "_kv_rocks", "put", nullptr},
    {B_kv_rocks_get, "_kv_rocks", "get", nullptr},
    {B_kv_rocks_delete, "_kv_rocks", "delete", nullptr},
    {B_kv_rocks_has, "_kv_rocks", "has", nullptr},
    {B_kv_rocks_scan, "_kv_rocks", "scan", nullptr},
    {B_kv_rocks_count, "_kv_rocks", "count", nullptr},
    {B_kv_rocks_clear, "_kv_rocks", "clear", nullptr},
    {B_kv_rocks_close, "_kv_rocks", "close", nullptr},
    {B_kv_leveldb_available, "_kv_leveldb", "available", nullptr},
    {B_kv_leveldb_open, "_kv_leveldb", "open", nullptr},
    {B_kv_leveldb_put, "_kv_leveldb", "put", nullptr},
    {B_kv_leveldb_get, "_kv_leveldb", "get", nullptr},
    {B_kv_leveldb_delete, "_kv_leveldb", "delete", nullptr},
    {B_kv_leveldb_has, "_kv_leveldb", "has", nullptr},
    {B_kv_leveldb_scan, "_kv_leveldb", "scan", nullptr},
    {B_kv_leveldb_count, "_kv_leveldb", "count", nullptr},
    {B_kv_leveldb_clear, "_kv_leveldb", "clear", nullptr},
    {B_kv_leveldb_close, "_kv_leveldb", "close", nullptr},
    {B_kind_of, "_type", "kind_of", nullptr},
    {B_type_name, "_type", "name", nullptr},
    {B_type_package, "_type", "package_name", nullptr},
    {B_type_module_name, "_type", "module_name", nullptr},
    {B_type_source, "_type", "source", nullptr},
    {B_range, "_utils", "range", nullptr},
    {B_utils_die, "_utils", "die", nullptr},
    {B_ref_set, "_ref", "set", nullptr},
    {B_ref_upgrade, "_ref", "upgrade", nullptr},
    {B_ref_snapshot, "_ref", "snapshot", nullptr},
    {B_meta_type_info, "_meta", "type_info", nullptr},
    {B_meta_fields, "_meta", "fields", nullptr},
    {B_meta_variants, "_meta", "variants", nullptr},
    {B_meta_methods, "_meta", "methods", nullptr},
    {B_meta_protocols, "_meta", "protocols", nullptr},
    {B_meta_implements, "_meta", "implements", nullptr},
    {B_meta_has_type, "_meta", "has_type", nullptr},
    {B_meta_generic_info, "_meta", "generic_info", nullptr},
    {B_meta_type_args, "_meta", "type_args", nullptr},
    {B_meta_type_params, "_meta", "type_params", nullptr},
    {B_enum_decode, "_enum", "decode", nullptr},
    {B_enum_encode, "_enum", "encode", nullptr},
    {B_enum_tag, "_enum", "tag", nullptr},
    {B_struct_decode, "_struct", "decode", nullptr},
    {B_struct_encode, "_struct", "encode", nullptr},
    {B_module_load, "_native", "load", nullptr},
    {B_module_unload, "_native", "unload", nullptr},
    {B_module_dir, "_module", "dir", nullptr},
    {B_module_native, "_module", "native", nullptr},
    {B_generator_next, "_generator", "next", nullptr},
    {B_generator_done, "_generator", "done", nullptr},
    {B_generator_close, "_generator", "close", nullptr},
    {B_result_ok, "_result", "ok", nullptr},
    {B_result_err, "_result", "err", nullptr},
    {B_result_is_ok, "_result", "is_ok", nullptr},
    {B_result_is_err, "_result", "is_err", nullptr},
    {B_result_unwrap, "_result", "unwrap", nullptr},
    {B_result_unwrap_or, "_result", "unwrap_or", nullptr},
    {B_result_value, "_result", "value", nullptr},
    {B_result_error, "_result", "error", nullptr},
    {B_result_capture, "_result", "capture", nullptr},
    {B_error_new, "_error", "new", nullptr},
    {B_error_kind, "_error", "kind", nullptr},
    {B_error_message, "_error", "message", nullptr},
    {B_error_trace, "_error", "trace", nullptr},
    {B_error_location, "_error", "location", nullptr},
    {B_error_format_trace, "_error", "format_trace", nullptr},
    {B_assert_that, "_assert", "that", nullptr},
    {B_assert_schema, "_assert", "schema", nullptr},
    {B_log_new, "_log", "new", nullptr},
    {B_log_emit, "_log", "emit", nullptr},
    {B_log_enabled, "_log", "enabled", nullptr},
    {B_log_levels, "_log", "levels", nullptr},
    {B_log_flush, "_log", "flush", nullptr},
    {B_log_set_level, "_log", "set_level", nullptr},
    {B_log_format, "_log", "format", nullptr},
    {B_log_output, "_log", "output", nullptr},
    {B_log_timezone, "_log", "timezone", nullptr},
    {B_log_on_error, "_log", "on_error", nullptr},
    {B_task_sleep, "_task", "sleep", nullptr},
    {B_task_yield, "_task", "yield", nullptr},
    {B_task_scope, "_task", "scope", nullptr},
    {B_task_launch, "_task", "launch", nullptr},
    {B_task_wait, "_task", "wait", nullptr},
    {B_task_wait_all, "_task", "wait_all", nullptr},
    {B_task_cancel, "_task", "cancel", nullptr},
    {B_task_done, "_task", "done", nullptr},
    {B_task_detach, "_task", "detach", nullptr},
    {B_task_catch, "_task", "catch", nullptr},
    {B_task_try_wait, "_task", "try_wait", nullptr},
    {B_task_try_wait_all, "_task", "try_wait_all", nullptr},
    {B_task_retry, "_task", "retry", nullptr},
    {B_task_timeout, "_task", "timeout", nullptr},
    {B_task_rate_limit, "_task", "rate_limit", nullptr},
    {B_task_acquire, "_task", "acquire", nullptr},
    {B_task_bounded_parallel_map, "_task", "bounded_parallel_map", nullptr},
    {B_task_in_fiber, "_task", "in_fiber", nullptr},
};

} // namespace

const builtin_spec *builtin_specs(std::size_t &count) {
    count = sizeof(kSpecs) / sizeof(kSpecs[0]);
    return kSpecs;
}

const builtin_spec *find_builtin_spec(int id) {
    for (const builtin_spec &spec : kSpecs) {
        if (spec.id == id)
            return &spec;
    }
    return nullptr;
}

const builtin_module_spec *find_builtin_module(const char *name) {
    if (!name)
        return nullptr;
    for (const builtin_module_spec &module : kModules) {
        if (std::strcmp(module.name, name) == 0)
            return &module;
    }
    return nullptr;
}

const builtin_spec *find_builtin_spec_path(const char *path) {
    if (!path || std::strncmp(path, "std.", 4) != 0)
        return nullptr;
    const char *module = path + 4;
    const char *dot = std::strchr(module, '.');
    if (!dot || dot == module || dot[1] == '\0')
        return nullptr;
    const std::size_t module_length = (std::size_t)(dot - module);
    const char *name = dot + 1;
    for (const builtin_spec &spec : kSpecs) {
        if (!spec.module || spec.module[0] != '_')
            continue;
        if (std::strlen(spec.module) != module_length + 1)
            continue;
        if (std::strncmp(spec.module + 1, module, module_length) != 0)
            continue;
        if (std::strcmp(spec.name, name) == 0)
            return &spec;
    }
    return nullptr;
}

bool validate_builtin_specs(std::string &error) {
    std::unordered_map<int, const builtin_signature *> signatures;
    std::unordered_map<std::string, int> paths;
    for (const builtin_spec &spec : kSpecs) {
        std::string path = std::string(spec.module) + "." + spec.name;
        auto seen = paths.find(path);
        if (seen != paths.end() && seen->second != spec.id) {
            error = "duplicate builtin path " + path;
            return false;
        }
        paths[path] = spec.id;
        if (!spec.signature)
            continue;
        auto found = signatures.find(spec.id);
        if (found != signatures.end() && found->second != spec.signature) {
            error = "builtin id " + std::to_string(spec.id) +
                    " has conflicting signatures";
            return false;
        }
        signatures[spec.id] = spec.signature;
    }
    return true;
}

} // namespace builtins
} // namespace ski

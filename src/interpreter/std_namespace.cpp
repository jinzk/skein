#include "std_namespace.h"

#include "builtin_ids.h"
#include "dict.h"
#include "stdio_stream.h"
#include "valuetype.h"

#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>

namespace skein {
namespace stdlib {
namespace {

#include "std_container_adapter_source.inc"

value_t *builtin_module(
    std::initializer_list<std::pair<const char *, int>> functions) {
    struct dict_value_t *module = newdictval();
    module->payload->is_namespace = true;
    module->payload->items.reserve(functions.size());
    for (const auto &entry : functions) {
        module->payload->items.push_back(std::make_pair(
            newstrval(entry.first), newbuiltinval(entry.second)));
    }
    return (value_t *)module;
}

value_t *build_namespace_impl() {
    struct dict_value_t *root = newdictval();
    root->payload->is_namespace = true;
    root->payload->logical_package = "std";
    value_t *list_module = builtin_module({
        {"new", B_list},
        {"length", B_len},
        {"iter", B_iter_elements},
        {"slice", B_list_slice},
        {"contains", B_list_contains},
        {"index", B_list_index},
        {"reverse", B_list_reverse},
        {"sort", B_list_sort},
        {"sort_by", B_list_sort_by},
        {"sort_desc", B_list_sort_desc},
        {"is_sorted", B_list_is_sorted},
        {"append", B_list_append},
        {"map", B_list_map},
        {"filter", B_list_filter},
        {"reduce", B_list_reduce},
        {"unique", B_list_unique},
        {"unique_by", B_list_unique_by},
        {"group_by", B_list_group_by},
        {"chunk", B_list_chunk},
        {"window", B_list_window},
        {"zip", B_list_zip},
        {"top_k", B_list_top_k},
        {"binary_search", B_list_binary_search},
        {"builder", B_list_builder},
    });
    value_t *tuple_module = builtin_module({
        {"new", B_tuple},
        {"length", B_len},
        {"iter", B_iter_elements},
    });
    value_t *pair_module = builtin_module({
        {"new", B_pair},
        {"length", B_len},
        {"iter", B_iter_elements},
    });
    value_t *fn_module = builtin_module({
        {"compose", B_fn_compose},
        {"pipe", B_fn_pipe},
        {"partial", B_fn_partial},
        {"identity", B_fn_identity},
        {"always", B_fn_always},
    });
    value_t *iter_module = builtin_module({
        {"map", B_iter_map},
        {"filter", B_iter_filter},
        {"take", B_iter_take},
        {"drop", B_iter_drop},
        {"enumerate", B_iter_enumerate},
        {"collect", B_iter_collect},
        {"for_each", B_iter_for_each},
        {"elements", B_iter_elements},
        {"keys", B_iter_keys},
        {"values", B_iter_values},
        {"items", B_iter_items},
    });
    value_t *dict_module = builtin_module({
        {"new", B_dict},
        {"length", B_len},
        {"get", B_dict_get},
        {"has", B_dict_has},
        {"keys", B_dict_keys},
        {"values", B_dict_values},
        {"items", B_dict_items},
        {"iter", B_iter_items},
        {"iter_keys", B_iter_keys},
        {"iter_values", B_iter_values},
        {"iter_items", B_iter_items},
        {"delete", B_dict_delete},
        {"merge", B_dict_merge},
        {"index_by", B_dict_index_by},
    });
    value_t *bytes_module = builtin_module({
        {"length", B_bytes_len},
        {"get", B_bytes_get},
        {"slice", B_bytes_slice},
        {"concat", B_bytes_concat},
        {"find", B_bytes_find},
        {"hex", B_bytes_hex},
        {"from_hex", B_bytes_from_hex},
        {"to_int", B_bytes_to_int},
        {"from_int", B_int_to_bytes},
        {"byte_order", B_bytes_byte_order},
        {"to_string", B_bytes_to_string},
        {"from_string", B_bytes_from_string},
        {"from_char", B_bytes_from_char},
        {"to_char", B_char_from_bytes},
    });
    auto copy_module = [](value_t *module) -> value_t * {
        value_t *copy = (value_t *)newdictval();
        ((dict_value_t *)copy)->payload->is_namespace = true;
        for (const auto &entry : ((dict_value_t *)module)->payload->items) {
            dict_append_item((dict_value_t *)copy, dupval(entry.first),
                             dupval(entry.second));
        }
        return copy;
    };
    struct dict_value_t *raw = newdictval();
    raw->payload->is_namespace = true;
    raw->payload->items.push_back(std::make_pair(
        newstrval("list"), copy_module(list_module)));
    raw->payload->items.push_back(std::make_pair(
        newstrval("dict"), copy_module(dict_module)));
    raw->payload->items.push_back(std::make_pair(
        newstrval("bytes"), copy_module(bytes_module)));
    root->payload->items.push_back(std::make_pair(
        newstrval("_list"), list_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_tuple"), tuple_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_pair"), pair_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_fn"), fn_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_iter"), iter_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_dict"), dict_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_bytes"), bytes_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_raw"), (value_t *)raw));
    root->payload->items.push_back(std::make_pair(
        newstrval("_json"),
        builtin_module({
            {"parse", B_json_parse},
            {"try_parse", B_json_try_parse},
            {"stringify", B_json_stringify},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_string"),
        builtin_module({
            {"length", B_len},
            {"find", B_find},
            {"substr", B_substr},
            {"split", B_split},
            {"trim", B_trim},
            {"join", B_string_join},
            {"replace", B_string_replace},
            {"starts_with", B_string_starts_with},
            {"ends_with", B_string_ends_with},
            {"contains", B_string_contains},
            {"repeat", B_string_repeat},
            {"trim_start", B_string_trim_start},
            {"trim_end", B_string_trim_end},
            {"to_lower", B_string_to_lower},
            {"to_upper", B_string_to_upper},
            {"builder", B_string_builder},
            {"format", B_format},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_encoding"),
        builtin_module({
            {"decode", B_encoding_decode},
            {"encode", B_encoding_encode},
            {"supports", B_encoding_supports},
            {"error_mode", B_encoding_error_mode},
            {"base64_encode", B_encoding_base64_encode},
            {"base64_decode", B_encoding_base64_decode},
            {"url_encode", B_encoding_url_encode},
            {"url_decode", B_encoding_url_decode},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_unicode"),
        builtin_module({
            {"normalize", B_unicode_normalize},
            {"is_normalized", B_unicode_is_normalized},
            {"normalization_form", B_unicode_normalization_form},
            {"version", B_unicode_version},
            {"casefold", B_unicode_casefold},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_regex"),
        builtin_module({
            {"match", B_regex_match},
            {"search", B_regex_search},
            {"find_all", B_regex_find_all},
            {"replace", B_regex_replace},
            {"split", B_regex_split},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_time"),
        builtin_module({
            {"now", B_time_now},
            {"now_ms", B_time_now_ms},
            {"monotonic_ms", B_time_monotonic_ms},
            {"utc_offset", B_time_utc_offset},
            {"format", B_time_format},
            {"parse", B_time_parse},
            {"sleep", B_time_sleep},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_random"),
        builtin_module({
            {"seed", B_random_seed},
            {"int", B_random_int},
            {"float", B_random_float},
            {"bytes", B_random_bytes},
            {"choice", B_random_choice},
            {"shuffle", B_random_shuffle},
            {"uuid", B_random_uuid},
        })));
    value_t *math_module = builtin_module({
        {"sqrt", B_sqrt},
        {"exp", B_exp},
        {"exp2", B_math_exp2},
        {"expm1", B_math_expm1},
        {"log", B_log},
        {"log1p", B_math_log1p},
        {"abs", B_abs},
        {"sin", B_sin},
        {"cos", B_cos},
        {"tan", B_tan},
        {"asin", B_asin},
        {"acos", B_acos},
        {"atan", B_atan},
        {"atan2", B_atan2},
        {"sinh", B_math_sinh},
        {"cosh", B_math_cosh},
        {"tanh", B_math_tanh},
        {"asinh", B_math_asinh},
        {"acosh", B_math_acosh},
        {"atanh", B_math_atanh},
        {"pow", B_pow},
        {"floor", B_floor},
        {"ceil", B_ceil},
        {"round", B_round},
        {"trunc", B_trunc},
        {"log2", B_log2},
        {"log10", B_log10},
        {"hypot", B_hypot},
        {"min", B_min},
        {"max", B_max},
        {"sign", B_math_sign},
        {"clamp", B_math_clamp},
        {"fmod", B_math_fmod},
        {"mod", B_math_mod},
        {"is_nan", B_math_is_nan},
        {"is_inf", B_math_is_inf},
        {"is_finite", B_math_is_finite},
        {"cbrt", B_math_cbrt},
        {"erf", B_math_erf},
        {"erfc", B_math_erfc},
        {"gamma", B_math_gamma},
        {"lgamma", B_math_lgamma},
        {"copysign", B_math_copysign},
        {"nextafter", B_math_nextafter},
        {"fma", B_math_fma},
        {"gcd", B_math_gcd},
        {"lcm", B_math_lcm},
        {"isqrt", B_math_isqrt},
        {"ipow", B_math_ipow},
        {"degrees", B_math_degrees},
        {"radians", B_math_radians},
    });
    dict_value_t *math_dict = (dict_value_t *)math_module;
    math_dict->payload->items.push_back(std::make_pair(
        newstrval("pi"), newfloatval(3.14159265358979323846)));
    math_dict->payload->items.push_back(std::make_pair(
        newstrval("e"), newfloatval(2.71828182845904523536)));
    math_dict->payload->items.push_back(std::make_pair(
        newstrval("tau"), newfloatval(6.28318530717958647692)));
    root->payload->items.push_back(std::make_pair(
        newstrval("_math"), math_module));
    value_t *_complex_module = builtin_module({
        {"exp", B_complex_exp},
        {"log", B_complex_log},
        {"sqrt", B_complex_sqrt},
        {"sin", B_complex_sin},
        {"cos", B_complex_cos},
        {"tan", B_complex_tan},
        {"sinh", B_complex_sinh},
        {"cosh", B_complex_cosh},
        {"tanh", B_complex_tanh},
        {"pow", B_complex_pow},
    });
    root->payload->items.push_back(std::make_pair(
        newstrval("_complex"), _complex_module));
    value_t *tensor_module = builtin_module({
        {"zeros", B_tensor_zeros},
        {"full", B_tensor_full},
        {"from_list", B_tensor_from_list},
        {"copy", B_tensor_copy},
        {"shape", B_tensor_shape},
        {"rank", B_tensor_rank},
        {"dtype", B_tensor_dtype},
        {"dtype_name", B_tensor_dtype_name},
        {"dtype_from_string", B_tensor_dtype_from_string},
        {"strides", B_tensor_strides},
        {"numel", B_tensor_numel},
        {"is_contiguous", B_tensor_is_contiguous},
        {"get", B_tensor_get},
        {"set", B_tensor_set},
        {"set_many", B_tensor_set_many},
        {"set_slice", B_tensor_set_slice},
        {"set_at", B_tensor_set_at},
        {"set_many_at", B_tensor_set_many_at},
        {"get_pair", B_tensor_get_pair},
        {"set_pair", B_tensor_set_pair},
        {"real", B_tensor_real},
        {"imag", B_tensor_imag},
        {"conj", B_tensor_conj},
        {"from_parts", B_tensor_from_parts},
        {"bmm", B_tensor_bmm},
        {"broadcast_to", B_tensor_broadcast_to},
        {"concat", B_tensor_concat},
        {"split", B_tensor_split},
        {"gather", B_tensor_gather},
        {"quantize_symmetric", B_tensor_quantize_symmetric},
        {"quantize_symmetric_axis", B_tensor_quantize_symmetric_axis},
        {"dequantize_symmetric", B_tensor_dequantize_symmetric},
        {"unfold2d", B_tensor_unfold2d},
        {"matmul_i8_scaled", B_tensor_matmul_i8_scaled},
        {"to_list", B_tensor_to_list},
        {"slice", B_tensor_slice},
        {"transpose", B_tensor_transpose},
        {"reshape", B_tensor_reshape},
        {"contiguous", B_tensor_contiguous},
        {"astype", B_tensor_astype},
        {"add", B_tensor_add},
        {"sub", B_tensor_sub},
        {"mul", B_tensor_mul},
        {"div", B_tensor_div},
        {"neg", B_tensor_neg},
        {"scale", B_tensor_scale},
        {"sum", B_tensor_sum},
        {"mean", B_tensor_mean},
        {"min", B_tensor_min},
        {"max", B_tensor_max},
        {"sum_axis", B_tensor_sum_axis},
        {"mean_axis", B_tensor_mean_axis},
        {"min_axis", B_tensor_min_axis},
        {"max_axis", B_tensor_max_axis},
        {"argmax", B_tensor_argmax},
        {"argmin", B_tensor_argmin},
        {"argmax_axis", B_tensor_argmax_axis},
        {"argmin_axis", B_tensor_argmin_axis},
        {"permute", B_tensor_permute},
        {"squeeze", B_tensor_squeeze},
        {"unsqueeze", B_tensor_unsqueeze},
        {"slice_multi", B_tensor_slice_multi},
        {"at", B_tensor_at},
        {"take", B_tensor_take},
        {"abs", B_tensor_abs},
        {"sqrt", B_tensor_sqrt},
        {"exp", B_tensor_exp},
        {"log", B_tensor_log},
        {"pow", B_tensor_pow},
        {"where", B_tensor_where},
        {"clamp", B_tensor_clamp},
        {"to_bytes", B_tensor_to_bytes},
        {"from_bytes", B_tensor_from_bytes},
        {"rand", B_tensor_rand},
        {"randn", B_tensor_randn},
        {"randint", B_tensor_randint},
        {"seed", B_tensor_seed},
        {"sort", B_tensor_sort},
        {"argsort", B_tensor_argsort},
        {"top_k", B_tensor_top_k},
        {"matmul", B_tensor_matmul},
        {"equal", B_tensor_equal},
        {"all_close", B_tensor_all_close},
        {"call", B_tensor_call},
        {"has_op", B_tensor_has_op},
        {"ops", B_tensor_ops},
        {"plugin_load", B_tensor_plugin_load},
        {"plugin_unload", B_tensor_plugin_unload},
        {"plugin_list", B_tensor_plugin_list},
        {"bind", B_tensor_bind},
        {"call_bound", B_tensor_call_bound},
        {"op_close", B_tensor_op_close},
        {"set_backend", B_tensor_set_backend},
        {"clear_backend", B_tensor_clear_backend},
        {"backend", B_tensor_backend},
        {"backends", B_tensor_backends},
    });
    root->payload->items.push_back(std::make_pair(
        newstrval("_tensor"), tensor_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_linalg"),
        builtin_module({
            {"det", B_linalg_det},
            {"solve", B_linalg_solve},
            {"inverse", B_linalg_inverse},
            {"identity", B_linalg_identity},
            {"diag", B_linalg_diag},
            {"qr", B_linalg_qr},
            {"svd", B_linalg_svd},
            {"cholesky", B_linalg_cholesky},
            {"lstsq", B_linalg_lstsq},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_console"),
        builtin_module({
            {"write", B_console_write},
            {"write_line", B_console_write_line},
            {"print", B_print},
            {"print_line", B_println},
            {"read_line", B_console_read_line},
            {"input", B_input},
        })));
    value_t *io_module = (value_t *)builtin_module({
        {"read", B_io_read},
        {"write", B_io_write},
        {"write_all", B_io_write_all},
        {"flush", B_io_flush},
        {"close", B_io_close},
        {"eof", B_io_eof},
        {"readable", B_io_readable},
        {"writable", B_io_writable},
        {"seekable", B_io_seekable},
        {"seek", B_io_seek},
        {"seek_whence", B_io_seek_whence},
        {"tell", B_io_tell},
        {"read_exact", B_io_read_exact},
        {"read_all", B_io_read_all},
        {"read_line", B_io_read_line},
        {"read_text", B_io_read_text},
        {"read_line_text", B_io_read_line_text},
        {"write_text", B_io_write_text},
        {"copy", B_io_copy},
        {"buffered", B_io_buffered},
        {"read_async", B_io_read_async},
        {"read_exact_async", B_io_read_exact_async},
        {"read_all_async", B_io_read_all_async},
        {"read_line_async", B_io_read_line_async},
        {"read_text_async", B_io_read_text_async},
        {"read_line_text_async", B_io_read_line_text_async},
        {"write_async", B_io_write_async},
        {"write_all_async", B_io_write_all_async},
        {"write_text_async", B_io_write_text_async},
        {"copy_async", B_io_copy_async},
        {"flush_async", B_io_flush_async},
        {"close_async", B_io_close_async},
    });
    dict_value_t *io_dict = (dict_value_t *)io_module;
    io_dict->payload->items.push_back(std::make_pair(
        newstrval("stdin"),
        new_stdio_stream_value(stdin, "stdin", true, false)));
    io_dict->payload->items.push_back(std::make_pair(
        newstrval("stdout"),
        new_stdio_stream_value(stdout, "stdout", false, true)));
    io_dict->payload->items.push_back(std::make_pair(
        newstrval("stderr"),
        new_stdio_stream_value(stderr, "stderr", false, true)));
    root->payload->items.push_back(std::make_pair(
        newstrval("_io"), io_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_fs"),
        builtin_module({
            {"read_bytes", B_read_bytes},
            {"read_text", B_read_text},
            {"write_bytes", B_write_bytes},
            {"write_text", B_write_text},
            {"append_bytes", B_append_bytes},
            {"append_text", B_fs_append_text},
            {"exists", B_fs_exists},
            {"open", B_fs_open},
            {"open_mode", B_fs_open_mode},
            {"listdir", B_fs_listdir},
            {"mkdir", B_fs_mkdir},
            {"remove", B_fs_remove},
            {"rename", B_fs_rename},
            {"stat", B_fs_stat},
            {"cwd", B_fs_cwd},
            {"chdir", B_fs_chdir},
            {"copy", B_fs_copy},
            {"which", B_fs_which},
            {"glob", B_fs_glob},
            {"mkdtemp", B_fs_mkdtemp},
            {"read_bytes_async", B_fs_read_bytes_async},
            {"read_text_async", B_fs_read_text_async},
            {"write_bytes_async", B_fs_write_bytes_async},
            {"write_text_async", B_fs_write_text_async},
            {"append_bytes_async", B_fs_append_bytes_async},
            {"append_text_async", B_fs_append_text_async},
            {"exists_async", B_fs_exists_async},
            {"stat_async", B_fs_stat_async},
            {"listdir_async", B_fs_listdir_async},
            {"mkdir_async", B_fs_mkdir_async},
            {"remove_async", B_fs_remove_async},
            {"rename_async", B_fs_rename_async},
            {"copy_async", B_fs_copy_async},
            {"glob_async", B_fs_glob_async},
            {"which_async", B_fs_which_async},
            {"mkdtemp_async", B_fs_mkdtemp_async},
            {"watch", B_fs_watch},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_env"),
        builtin_module({
            {"get", B_env_get},
            {"has", B_env_has},
            {"set", B_env_set},
            {"unset", B_env_unset},
            {"all", B_env_all},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_sys"),
        builtin_module({
            {"args", B_sys_args},
            {"script", B_sys_script},
            {"executable", B_sys_executable},
            {"exit", B_sys_exit},
            {"is_main", B_sys_is_main},
            {"os_info", B_sys_os_info},
            {"capabilities", B_sys_capabilities},
            {"drain_requested", B_sys_drain_requested},
            {"drain_remaining_ms", B_sys_drain_remaining_ms},
            {"drain_expired", B_sys_drain_expired},
            {"drain_effective_timeout", B_sys_drain_effective_timeout},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_crypto"),
        builtin_module({
            {"sha256", B_crypto_sha256},
            {"hmac_sha256", B_crypto_hmac_sha256},
            {"sha256_bytes", B_crypto_sha256_bytes},
            {"hmac_sha256_bytes", B_crypto_hmac_sha256_bytes},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_password"),
        builtin_module({
            {"hash", B_password_hash},
            {"verify", B_password_verify},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_compress"),
        builtin_module({
            {"gzip", B_compress_gzip},
            {"gunzip", B_compress_gunzip},
            {"zlib", B_compress_zlib},
            {"unzlib", B_compress_unzlib},
            {"deflate", B_compress_deflate},
            {"inflate", B_compress_inflate},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_process"),
        builtin_module({
            {"command", B_command},
            {"command_status", B_command_status},
            {"run_command", B_process_run_command},
            {"spawn_command", B_process_spawn_command},
            {"spawn_pipe", B_process_spawn_pipe},
            {"io", B_process_io},
            {"run_entry", B_process_run_entry},
            {"spawn_entry", B_process_spawn_entry},
            {"run_function", B_process_run_function},
            {"spawn_function", B_process_spawn_function},
            {"result", B_process_result},
            {"wait", B_process_wait},
            {"kill", B_process_kill},
            {"close", B_process_close},
            {"pid", B_process_pid},
            {"rss", B_process_rss},
            {"children", B_process_children},
            {"tree_rss", B_process_tree_rss},
            {"stderr_mode", B_process_stderr_mode},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_ipc_shared"),
        builtin_module({
            {"open", B_ipc_shared_open},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_script"),
        builtin_module({
            {"eval", B_script_eval},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_worker"),
        builtin_module({            {"pool", B_worker_pool},
            {"call", B_worker_call},
            {"map", B_worker_map},
            {"submit", B_worker_submit},
            {"submit_bytes", B_worker_submit_bytes},
            {"call_bytes", B_worker_call_bytes},
            {"wait", B_worker_wait},
            {"shutdown", B_worker_shutdown},
            {"stats", B_worker_stats},
        })));
    value_t *message_namespace = builtin_module({
        {"from", B_thread_message_from},
    });
    value_t *thread_module = builtin_module({
        {"Channel", B_thread_channel},
        {"pool", B_thread_pool},
        {"spawn_script", B_thread_spawn_script},
        {"spawn_source", B_thread_spawn_source},
        {"spawn_function", B_thread_spawn_function},
        {"spawn_entry", B_thread_spawn_entry},
        {"debug_counts", B_thread_debug_counts},
        {"collect", B_thread_collect},
        {"select", B_thread_select},
        {"try_broadcast", B_thread_try_broadcast},
        {"broadcast", B_thread_broadcast},
    });
    dict_append_item((struct dict_value_t *)thread_module,
                     newstrval("Message"), message_namespace);
    root->payload->items.push_back(std::make_pair(
        newstrval("_thread"), thread_module));
    root->payload->items.push_back(std::make_pair(
        newstrval("_entry"),
        builtin_module({
            {"encode", B_entry_encode},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_type"),
        builtin_module({
            {"kind_of", B_kind_of},
            {"name", B_type_name},
            {"package_name", B_type_package},
            {"module_name", B_type_module_name},
            {"source", B_type_source},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_utils"),
        builtin_module({
            {"range", B_range},
            {"die", B_utils_die},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_ref"),
        builtin_module({
            {"set", B_ref_set},
            {"upgrade", B_ref_upgrade},
            {"snapshot", B_ref_snapshot},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_meta"),
        builtin_module({
            {"type_info", B_meta_type_info},
            {"fields", B_meta_fields},
            {"variants", B_meta_variants},
            {"methods", B_meta_methods},
            {"protocols", B_meta_protocols},
            {"implements", B_meta_implements},
            {"has_type", B_meta_has_type},
            {"generic_info", B_meta_generic_info},
            {"type_args", B_meta_type_args},
            {"type_params", B_meta_type_params},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_enum"),
        builtin_module({
            {"decode", B_enum_decode},
            {"encode", B_enum_encode},
            {"tag", B_enum_tag},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_struct"),
        builtin_module({
            {"decode", B_struct_decode},
            {"encode", B_struct_encode},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_deque"),
        builtin_module({
            {"new", B_deque_new},
            {"from_list", B_deque_from_list},
            {"iter", B_iter_elements},
            {"size", B_deque_size},
            {"length", B_len},
            {"push_front", B_deque_push_front},
            {"push_back", B_deque_push_back},
            {"peek_front", B_deque_peek_front},
            {"peek_back", B_deque_peek_back},
            {"pop_front", B_deque_pop_front},
            {"pop_back", B_deque_pop_back},
            {"to_list", B_deque_to_list},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_heap"),
        builtin_module({
            {"new", B_heap_new},
            {"from_list", B_heap_from_list},
            {"iter", B_iter_elements},
            {"size", B_heap_size},
            {"length", B_len},
            {"peek", B_heap_peek},
            {"push", B_heap_push},
            {"pop", B_heap_pop},
            {"to_list", B_heap_to_list},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_set"),
        builtin_module({
            {"new", B_set_new},
            {"from_list", B_set_from_list},
            {"iter", B_iter_elements},
            {"add", B_set_add},
            {"remove", B_set_remove},
            {"has", B_set_has},
            {"size", B_set_size},
            {"length", B_len},
            {"values", B_set_values},
            {"union", B_set_union},
            {"intersect", B_set_intersect},
            {"difference", B_set_difference},
            {"is_subset", B_set_is_subset},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_net"),
        builtin_module({
            {"tcp_connect", B_net_tcp_connect},
            {"tcp_listen", B_net_tcp_listen},
            {"tcp_accept", B_net_tcp_accept},
            {"tcp_send", B_net_tcp_send},
            {"tcp_recv", B_net_tcp_recv},
            {"close", B_net_close},
            {"resolve", B_net_resolve},
            {"address_family", B_net_address_family},
            {"tcp_shutdown", B_net_tcp_shutdown},
            {"local_addr", B_net_local_addr},
            {"tcp_peer_addr", B_net_tcp_peer_addr},
            {"tcp_connect_async", B_net_tcp_connect_async},
            {"tcp_listen_async", B_net_tcp_listen_async},
            {"tcp_accept_async", B_net_tcp_accept_async},
            {"tcp_send_async", B_net_tcp_send_async},
            {"tcp_recv_async", B_net_tcp_recv_async},
            {"resolve_async", B_net_resolve_async},
            {"tcp_shutdown_async", B_net_tcp_shutdown_async},
            {"udp_open", B_net_udp_open},
            {"udp_bind", B_net_udp_bind},
            {"udp_sendto", B_net_udp_sendto},
            {"udp_recvfrom", B_net_udp_recvfrom},
            {"udp_set_broadcast", B_net_udp_set_broadcast},
            {"udp_set_multicast_loop", B_net_udp_set_multicast_loop},
            {"udp_set_ttl", B_net_udp_set_ttl},
            {"udp_set_multicast_ttl", B_net_udp_set_multicast_ttl},
            {"udp_set_membership", B_net_udp_set_membership},
            {"udp_bind_async", B_net_udp_bind_async},
            {"udp_sendto_async", B_net_udp_sendto_async},
            {"udp_recvfrom_async", B_net_udp_recvfrom_async},
            {"connection_registry", B_net_connection_registry},
        })));
#ifdef SKEIN_ENABLE_FFI
    root->payload->items.push_back(std::make_pair(
        newstrval("_ffi"),
        builtin_module({
            {"open", B_ffi_open},
            {"close", B_ffi_close},
            {"call", B_ffi_call},
            {"call_async", B_ffi_call_async},
            {"call_address", B_ffi_call_address},
            {"call_variadic", B_ffi_call_variadic},
            {"buffer", B_ffi_buffer},
            {"buffer_len", B_ffi_buffer_len},
            {"buffer_bytes", B_ffi_buffer_bytes},
            {"buffer_free", B_ffi_buffer_free},
            {"struct", B_ffi_struct},
            {"pointer", B_ffi_pointer},
            {"array", B_ffi_array},
            {"signature", B_ffi_signature},
            {"new", B_ffi_new},
            {"alloc", B_ffi_alloc},
            {"ptr", B_ffi_ptr},
            {"deref", B_ffi_deref},
            {"offset", B_ffi_offset},
            {"cast", B_ffi_cast},
            {"get", B_ffi_get},
            {"set", B_ffi_set},
            {"to_dict", B_ffi_to_dict},
            {"sizeof", B_ffi_sizeof},
            {"alignof", B_ffi_alignof},
            {"offsetof", B_ffi_offsetof},
            {"address_of", B_ffi_address_of},
            {"callback", B_ffi_callback},
            {"manifest", B_ffi_manifest},
            {"constant", B_ffi_constant},
            {"symbol", B_ffi_symbol},
            {"string", B_ffi_string},
            {"variable", B_ffi_variable},
            {"set_variable", B_ffi_set_variable},
            {"retain", B_ffi_retain},
            {"errno", B_ffi_errno},
            {"set_errno", B_ffi_set_errno},
            {"type", B_ffi_type_lookup},
            {"function", B_ffi_function},
            {"declare", B_ffi_declare},
        })));
#endif
    root->payload->items.push_back(std::make_pair(
        newstrval("_native"),
        builtin_module({
            {"load", B_module_load},
            {"unload", B_module_unload},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_module"),
        builtin_module({
            {"dir", B_module_dir},
            {"native", B_module_native},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_task"),
        builtin_module({
            {"sleep", B_task_sleep},
            {"yield", B_task_yield},
            {"scope", B_task_scope},
            {"launch", B_task_launch},
            {"wait", B_task_wait},
            {"wait_all", B_task_wait_all},
            {"cancel", B_task_cancel},
            {"done", B_task_done},
            {"detach", B_task_detach},
            {"catch", B_task_catch},
            {"try_wait", B_task_try_wait},
            {"try_wait_all", B_task_try_wait_all},
            {"retry", B_task_retry},
            {"timeout", B_task_timeout},
            {"rate_limit", B_task_rate_limit},
            {"acquire", B_task_acquire},
            {"bounded_parallel_map", B_task_bounded_parallel_map},
            {"in_fiber", B_task_in_fiber},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_generator"),
        builtin_module({
            {"next", B_generator_next},
            {"done", B_generator_done},
            {"close", B_generator_close},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_result"),
        builtin_module({
            {"ok", B_result_ok},
            {"err", B_result_err},
            {"is_ok", B_result_is_ok},
            {"is_err", B_result_is_err},
            {"unwrap", B_result_unwrap},
            {"unwrap_or", B_result_unwrap_or},
            {"value", B_result_value},
            {"error", B_result_error},
            {"capture", B_result_capture},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_server"),
        builtin_module({
            {"new", B_http_server},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_http"),
        builtin_module({
            {"request", B_http_client_request},
            {"get", B_http_client_get},
            {"post", B_http_client_post},
            {"request_async", B_http_client_request_async},
            {"get_async", B_http_client_get_async},
            {"post_async", B_http_client_post_async},
            {"request_many", B_http_request_many},
            {"request_many_async", B_http_request_many_async},
            {"server", B_http_server},
            {"listen", B_http_listen},
            {"listen_tls", B_http_listen_tls},
            {"accept", B_http_accept},
            {"accept_async", B_http_accept_async},
            {"respond", B_http_respond},
            {"respond_async", B_http_respond_async},
            {"upgrade", B_http_upgrade},
            {"cookies", B_http_cookies},
            {"read_body", B_http_read_body},
            {"close", B_http_close},
            {"json_response", B_http_json_response},
            {"json_error", B_http_json_error},
            {"set_cookie", B_http_set_cookie},
            {"protocol", B_http_protocol},
            {"protocol_name", B_http_protocol_name},
            {"same_site", B_http_same_site},
            {"same_site_name", B_http_same_site_name},
            {"multipart", B_http_multipart},
#ifdef SKEIN_ENABLE_HTTP2
            {"h2_session", B_http2_h2_session},
#endif
        })));
#ifdef SKEIN_ENABLE_DB
    root->payload->items.push_back(std::make_pair(
        newstrval("_db"),
        builtin_module({
            {"open", B_db_open},
            {"exec", B_db_exec},
            {"query", B_db_query},
            {"begin", B_db_begin},
            {"commit", B_db_commit},
            {"rollback", B_db_rollback},
            {"close", B_db_close},
            {"migrate", B_db_migrate},
            {"pool", B_db_pool},
            {"drivers", B_db_drivers},
            {"available", B_db_available},
        })));
#endif
#ifdef SKEIN_ENABLE_TLS
    root->payload->items.push_back(std::make_pair(
        newstrval("_tls"),
        builtin_module({
            {"client", B_tls_client},
            {"server", B_tls_server},
            {"alpn", B_tls_alpn},
            {"reused", B_tls_reused},
            {"peer_subject", B_tls_peer_subject},
            {"server_name", B_tls_server_name},
            {"client_auth", B_tls_client_auth},
        })));
#endif
    root->payload->items.push_back(std::make_pair(
        newstrval("_websocket"),
        builtin_module({
            {"connect", B_ws_connect},
            {"connect_async", B_ws_connect_async},
            {"accept", B_ws_accept},
            {"send", B_ws_send},
            {"send_async", B_ws_send_async},
            {"receive", B_ws_receive},
            {"receive_async", B_ws_receive_async},
            {"ping", B_ws_ping},
            {"close", B_ws_close},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_error"),
        builtin_module({
            {"new", B_error_new},
            {"kind", B_error_kind},
            {"message", B_error_message},
            {"trace", B_error_trace},
            {"location", B_error_location},
            {"format_trace", B_error_format_trace},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_assert"),
        builtin_module({
            {"that", B_assert_that},
            {"schema", B_assert_schema},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_log"),
        builtin_module({
            {"new", B_log_new},
            {"emit", B_log_emit},
            {"enabled", B_log_enabled},
            {"levels", B_log_levels},
            {"flush", B_log_flush},
            {"set_level", B_log_set_level},
            {"format", B_log_format},
            {"output", B_log_output},
            {"timezone", B_log_timezone},
            {"on_error", B_log_on_error},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_kv_rocks"),
        builtin_module({
            {"available", B_kv_rocks_available},
            {"open", B_kv_rocks_open},
            {"put", B_kv_rocks_put},
            {"get", B_kv_rocks_get},
            {"delete", B_kv_rocks_delete},
            {"has", B_kv_rocks_has},
            {"scan", B_kv_rocks_scan},
            {"count", B_kv_rocks_count},
            {"clear", B_kv_rocks_clear},
            {"close", B_kv_rocks_close},
        })));
    root->payload->items.push_back(std::make_pair(
        newstrval("_kv_leveldb"),
        builtin_module({
            {"available", B_kv_leveldb_available},
            {"open", B_kv_leveldb_open},
            {"put", B_kv_leveldb_put},
            {"get", B_kv_leveldb_get},
            {"delete", B_kv_leveldb_delete},
            {"has", B_kv_leveldb_has},
            {"scan", B_kv_leveldb_scan},
            {"count", B_kv_leveldb_count},
            {"clear", B_kv_leveldb_clear},
            {"close", B_kv_leveldb_close},
        })));
    return (value_t *)root;
}

} // namespace

value_t *build_namespace() { return build_namespace_impl(); }

struct std_adapter_binding {
    const char *module;
    const char *name;
    const char *export_name;
};

const std_adapter_binding kStdAdapterBindings[] = {
    {"_list", "slice", "adapter_list_slice"},
    {"_list", "sort", "adapter_list_sort"},
    {"_list", "sort_by", "adapter_list_sort_by"},
    {"_list", "is_sorted", "adapter_list_is_sorted"},
    {"_list", "top_k", "adapter_list_top_k"},
    {"_list", "binary_search", "adapter_list_binary_search"},
    {"_list", "reduce", "adapter_list_reduce"},
    {"_dict", "get", "adapter_dict_get"},
    {"_bytes", "slice", "adapter_bytes_slice"},
};

value_t *take_adapter_export(dict_value_t *adapter, const char *name) {
    if (!adapter || !name)
        return NULL;
    for (const auto &entry : adapter->payload->items) {
        if (entry.first->type == T_string &&
            std::strcmp(((const string_value_t *)entry.first)->value,
                        name) == 0)
            return dupval(entry.second);
    }
    return NULL;
}

bool replace_module_function(dict_value_t *root, const char *module,
                             const char *name, value_t *wrapper) {
    if (!root || !module || !name || !wrapper)
        return false;
    for (auto &module_entry : root->payload->items) {
        if (module_entry.first->type != T_string ||
            std::strcmp(((const string_value_t *)module_entry.first)->value,
                        module) != 0)
            continue;
        if (module_entry.second->type != T_dict)
            return false;
        dict_value_t *functions = (dict_value_t *)module_entry.second;
        for (auto &entry : functions->payload->items) {
            if (entry.first->type == T_string &&
                std::strcmp(((const string_value_t *)entry.first)->value,
                            name) == 0) {
                freeval(entry.second);
                entry.second = wrapper;
                dict_invalidate_index(functions);
                return true;
            }
        }
        return false;
    }
    return false;
}

bool install_adapters(value_t *root, const adapter_parser &parse,
                      std::string &error) {
    value_t *adapter = NULL;
    if (!parse(kStdContainerAdapterSource, "<std.adapter>",
               "container_adapter", "std.adapter", adapter, error))
        return false;

    dict_value_t *adapter_dict = (dict_value_t *)adapter;
    for (const std_adapter_binding &binding : kStdAdapterBindings) {
        value_t *wrapper =
            take_adapter_export(adapter_dict, binding.export_name);
        if (!wrapper ||
            !replace_module_function((dict_value_t *)root, binding.module,
                                     binding.name, wrapper)) {
            if (wrapper)
                freeval(wrapper);
            freeval(adapter);
            error = std::string("std adapter could not install ") +
                    binding.module + "." + binding.name;
            return false;
        }
    }
    freeval(adapter);
    return true;
}

} // namespace stdlib
} // namespace skein

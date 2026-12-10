#include "ski_engine.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {

int failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,     \
                         #condition);                                        \
            ++failures;                                                      \
        }                                                                    \
    } while (0)

bool int_value(ski_value *value, int64_t expected) {
    int64_t actual = 0;
    const bool ok = ski_engine_as_int(value, &actual) && actual == expected;
    return ok;
}

} // namespace

extern "C" int ski_engine_header_compile_check(void);

int main() {
    CHECK(ski_engine_header_compile_check() == 0);

    ski_engine_config config;
    ski_engine_config_init(&config);
    CHECK(config.size == sizeof(config));
    CHECK(config.typecheck == 2);
    CHECK(config.source_path == nullptr);
    CHECK(config.package_paths == nullptr);
    CHECK(config.package_path_count == 0);

    ski_engine *engine = ski_engine_new(&config);
    CHECK(engine != nullptr);
    if (!engine)
        return 1;

    /* The v1 API allows one engine per thread. */
    CHECK(ski_engine_new(&config) == nullptr);

    ski_value *result = nullptr;
    CHECK(ski_engine_eval(engine, "1 + 2", &result) == SKI_OK);
    CHECK(int_value(result, 3));
    ski_engine_value_free(engine, result);

    CHECK(ski_engine_eval(engine, "let x = 4; x * 3", &result) == SKI_OK);
    CHECK(int_value(result, 12));
    ski_engine_value_free(engine, result);

    CHECK(ski_engine_eval(engine, "func add(a, b) { return a + b; }",
                            &result) == SKI_OK);
    ski_engine_value_free(engine, result);

    ski_value *add = ski_engine_global(engine, "add");
    CHECK(add != nullptr);
    ski_value *args[2] = {ski_engine_int(engine, 2),
                            ski_engine_int(engine, 3)};
    CHECK(args[0] != nullptr && args[1] != nullptr);
    result = nullptr;
    CHECK(ski_engine_call(engine, add, args, 2, &result) == SKI_OK);
    CHECK(int_value(result, 5));
    ski_engine_value_free(engine, result);
    ski_engine_value_free(engine, args[0]);
    ski_engine_value_free(engine, args[1]);
    ski_engine_value_free(engine, add);

    CHECK(ski_engine_eval(engine,
                            "import std; std.string.trim(\"  hi  \")",
                            &result) == SKI_OK);
    CHECK(result != nullptr && std::strcmp(ski_engine_as_string(result),
                                           "hi") == 0);
    ski_engine_value_free(engine, result);

    result = (ski_value *)1;
    CHECK(ski_engine_eval(engine, "let broken = ;", &result) == SKI_ERROR);
    CHECK(result == nullptr);
    CHECK(std::strlen(ski_engine_last_error_kind(engine)) > 0);
    CHECK(std::strstr(ski_engine_last_error_message(engine),
                      "syntax error") != nullptr);

    CHECK(ski_engine_eval(engine, "missing_symbol_value", &result) ==
          SKI_ERROR);
    CHECK(result == nullptr);
    CHECK(std::strlen(ski_engine_last_error_kind(engine)) > 0);
    CHECK(std::strlen(ski_engine_last_error_message(engine)) > 0);

    CHECK(ski_engine_global(engine, "missing_global") == nullptr);

    ski_value *list = ski_engine_list(engine);
    CHECK(list != nullptr);
    CHECK(ski_engine_list_push(engine, list, ski_engine_int(engine, 7)));
    CHECK(ski_engine_list_push(engine, list, ski_engine_int(engine, 8)));
    CHECK(ski_engine_list_len(list) == 2);
    ski_value *item = ski_engine_list_get(engine, list, 1);
    CHECK(int_value(item, 8));
    ski_engine_value_free(engine, item);
    CHECK(ski_engine_list_get(engine, list, 2) == nullptr);
    ski_engine_value_free(engine, list);

    ski_value *dict = ski_engine_dict(engine);
    CHECK(dict != nullptr);
    CHECK(ski_engine_dict_set(engine, dict, "answer",
                                ski_engine_int(engine, 41)));
    CHECK(ski_engine_dict_set(engine, dict, "answer",
                                ski_engine_int(engine, 42)));
    CHECK(ski_engine_dict_len(dict) == 1);
    ski_value *entry = ski_engine_dict_get(engine, dict, "answer");
    CHECK(int_value(entry, 42));
    ski_engine_value_free(engine, entry);
    CHECK(ski_engine_dict_get(engine, dict, "absent") == nullptr);
    ski_engine_value_free(engine, dict);

    ski_value *boolean = ski_engine_bool(engine, 1);
    int bool_out = 0;
    CHECK(ski_engine_as_bool(boolean, &bool_out) && bool_out == 1);
    ski_engine_value_free(engine, boolean);

    ski_value *floating = ski_engine_float(engine, 2.5);
    double float_out = 0;
    CHECK(ski_engine_as_float(floating, &float_out) &&
          std::fabs(float_out - 2.5) < 1e-9);
    ski_engine_value_free(engine, floating);

    const char payload[] = {'a', '\0', 'b'};
    ski_value *bytes = ski_engine_bytes(engine, payload, sizeof payload);
    size_t bytes_len = 0;
    const void *bytes_data = ski_engine_as_bytes(bytes, &bytes_len);
    CHECK(bytes_data != nullptr && bytes_len == sizeof payload &&
          std::memcmp(bytes_data, payload, sizeof payload) == 0);
    ski_engine_value_free(engine, bytes);

    ski_value *null_value = ski_engine_null(engine);
    CHECK(ski_engine_is_null(null_value));
    ski_engine_value_free(engine, null_value);

    /* Calls from a non-owner thread must be rejected, not executed. */
    ski_status thread_status = SKI_OK;
    std::thread other([&]() {
        ski_value *bad = nullptr;
        thread_status = ski_engine_eval(engine, "1 + 1", &bad);
        CHECK(bad == nullptr);
    });
    other.join();
    CHECK(thread_status == SKI_ERROR);
    CHECK(std::strstr(ski_engine_last_error_message(engine),
                      "owner thread") != nullptr);

    ski_engine_free(engine);

    /* A fresh engine in the same thread can reuse the process setup. */
    engine = ski_engine_new(&config);
    CHECK(engine != nullptr);
    if (engine) {
        CHECK(ski_engine_eval(engine, "\"again\"", &result) == SKI_OK);
        CHECK(result != nullptr &&
              std::strcmp(ski_engine_as_string(result), "again") == 0);
        ski_engine_value_free(engine, result);
        ski_engine_free(engine);
    }

    if (failures) {
        std::fprintf(stderr, "engine C API: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("engine C API: all checks passed\n");
    return 0;
}

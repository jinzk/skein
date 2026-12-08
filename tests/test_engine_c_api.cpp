#include "skein_engine.h"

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

bool int_value(skein_value *value, int64_t expected) {
    int64_t actual = 0;
    const bool ok = skein_engine_as_int(value, &actual) && actual == expected;
    return ok;
}

} // namespace

extern "C" int skein_engine_header_compile_check(void);

int main() {
    CHECK(skein_engine_header_compile_check() == 0);

    skein_engine_config config;
    skein_engine_config_init(&config);
    CHECK(config.size == sizeof(config));
    CHECK(config.typecheck == 2);
    CHECK(config.source_path == nullptr);
    CHECK(config.package_paths == nullptr);
    CHECK(config.package_path_count == 0);

    skein_engine *engine = skein_engine_new(&config);
    CHECK(engine != nullptr);
    if (!engine)
        return 1;

    /* The v1 API allows one engine per thread. */
    CHECK(skein_engine_new(&config) == nullptr);

    skein_value *result = nullptr;
    CHECK(skein_engine_eval(engine, "1 + 2", &result) == SKEIN_OK);
    CHECK(int_value(result, 3));
    skein_engine_value_free(engine, result);

    CHECK(skein_engine_eval(engine, "let x = 4; x * 3", &result) == SKEIN_OK);
    CHECK(int_value(result, 12));
    skein_engine_value_free(engine, result);

    CHECK(skein_engine_eval(engine, "func add(a, b) { return a + b; }",
                            &result) == SKEIN_OK);
    skein_engine_value_free(engine, result);

    skein_value *add = skein_engine_global(engine, "add");
    CHECK(add != nullptr);
    skein_value *args[2] = {skein_engine_int(engine, 2),
                            skein_engine_int(engine, 3)};
    CHECK(args[0] != nullptr && args[1] != nullptr);
    result = nullptr;
    CHECK(skein_engine_call(engine, add, args, 2, &result) == SKEIN_OK);
    CHECK(int_value(result, 5));
    skein_engine_value_free(engine, result);
    skein_engine_value_free(engine, args[0]);
    skein_engine_value_free(engine, args[1]);
    skein_engine_value_free(engine, add);

    CHECK(skein_engine_eval(engine,
                            "import std; std.string.trim(\"  hi  \")",
                            &result) == SKEIN_OK);
    CHECK(result != nullptr && std::strcmp(skein_engine_as_string(result),
                                           "hi") == 0);
    skein_engine_value_free(engine, result);

    result = (skein_value *)1;
    CHECK(skein_engine_eval(engine, "let broken = ;", &result) == SKEIN_ERROR);
    CHECK(result == nullptr);
    CHECK(std::strlen(skein_engine_last_error_kind(engine)) > 0);
    CHECK(std::strstr(skein_engine_last_error_message(engine),
                      "syntax error") != nullptr);

    CHECK(skein_engine_eval(engine, "missing_symbol_value", &result) ==
          SKEIN_ERROR);
    CHECK(result == nullptr);
    CHECK(std::strlen(skein_engine_last_error_kind(engine)) > 0);
    CHECK(std::strlen(skein_engine_last_error_message(engine)) > 0);

    CHECK(skein_engine_global(engine, "missing_global") == nullptr);

    skein_value *list = skein_engine_list(engine);
    CHECK(list != nullptr);
    CHECK(skein_engine_list_push(engine, list, skein_engine_int(engine, 7)));
    CHECK(skein_engine_list_push(engine, list, skein_engine_int(engine, 8)));
    CHECK(skein_engine_list_len(list) == 2);
    skein_value *item = skein_engine_list_get(engine, list, 1);
    CHECK(int_value(item, 8));
    skein_engine_value_free(engine, item);
    CHECK(skein_engine_list_get(engine, list, 2) == nullptr);
    skein_engine_value_free(engine, list);

    skein_value *dict = skein_engine_dict(engine);
    CHECK(dict != nullptr);
    CHECK(skein_engine_dict_set(engine, dict, "answer",
                                skein_engine_int(engine, 41)));
    CHECK(skein_engine_dict_set(engine, dict, "answer",
                                skein_engine_int(engine, 42)));
    CHECK(skein_engine_dict_len(dict) == 1);
    skein_value *entry = skein_engine_dict_get(engine, dict, "answer");
    CHECK(int_value(entry, 42));
    skein_engine_value_free(engine, entry);
    CHECK(skein_engine_dict_get(engine, dict, "absent") == nullptr);
    skein_engine_value_free(engine, dict);

    skein_value *boolean = skein_engine_bool(engine, 1);
    int bool_out = 0;
    CHECK(skein_engine_as_bool(boolean, &bool_out) && bool_out == 1);
    skein_engine_value_free(engine, boolean);

    skein_value *floating = skein_engine_float(engine, 2.5);
    double float_out = 0;
    CHECK(skein_engine_as_float(floating, &float_out) &&
          std::fabs(float_out - 2.5) < 1e-9);
    skein_engine_value_free(engine, floating);

    const char payload[] = {'a', '\0', 'b'};
    skein_value *bytes = skein_engine_bytes(engine, payload, sizeof payload);
    size_t bytes_len = 0;
    const void *bytes_data = skein_engine_as_bytes(bytes, &bytes_len);
    CHECK(bytes_data != nullptr && bytes_len == sizeof payload &&
          std::memcmp(bytes_data, payload, sizeof payload) == 0);
    skein_engine_value_free(engine, bytes);

    skein_value *null_value = skein_engine_null(engine);
    CHECK(skein_engine_is_null(null_value));
    skein_engine_value_free(engine, null_value);

    /* Calls from a non-owner thread must be rejected, not executed. */
    skein_status thread_status = SKEIN_OK;
    std::thread other([&]() {
        skein_value *bad = nullptr;
        thread_status = skein_engine_eval(engine, "1 + 1", &bad);
        CHECK(bad == nullptr);
    });
    other.join();
    CHECK(thread_status == SKEIN_ERROR);
    CHECK(std::strstr(skein_engine_last_error_message(engine),
                      "owner thread") != nullptr);

    skein_engine_free(engine);

    /* A fresh engine in the same thread can reuse the process setup. */
    engine = skein_engine_new(&config);
    CHECK(engine != nullptr);
    if (engine) {
        CHECK(skein_engine_eval(engine, "\"again\"", &result) == SKEIN_OK);
        CHECK(result != nullptr &&
              std::strcmp(skein_engine_as_string(result), "again") == 0);
        skein_engine_value_free(engine, result);
        skein_engine_free(engine);
    }

    if (failures) {
        std::fprintf(stderr, "engine C API: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("engine C API: all checks passed\n");
    return 0;
}

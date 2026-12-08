#include "skein_engine.h"

#include "ast.h"
#include "builtins.h"
#include "dict.h"
#include "error_report.h"
#include "eval.h"
#include "eval_context.h"
#include "event_loop.h"
#include "fiber.h"
#include "http.h"
#include "http2.h"
#include "native_async.h"
#include "net.h"
#include "package.h"
#include "platform.h"
#include "process_spawn.h"
#include "refvalue.h"
#include "runtime_context.h"
#include "runtime_state.h"
#include "scopestack.h"
#include "script_eval.h"
#include "structtype.h"
#include "task.h"
#include "typecheck.h"
#include "valuetype.h"
#include "vm.h"

#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

struct skein_engine {
    skein_context hooks;
    eval_context context;
    std::thread::id owner;
    std::string last_error_kind;
    std::string last_error_message;
    void (*error_callback)(void *, const char *, const char *);
    void *userdata;
    std::string source_name;
    std::string source_path;
    std::vector<std::string> package_paths;
};

namespace {

/* v1 supports one live engine per thread. */
thread_local bool engine_active = false;

std::mutex module_mutex;
bool modules_ready = false;

struct value_t *engine_call(struct value_t *callee,
                            std::vector<struct value_t *> args) {
    return call_value_args(callee, std::move(args));
}

struct value_t *engine_call_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    return call_builtin(functype, args);
}

struct value_t *engine_call_builtin_raw(
    int functype, const std::vector<struct value_t *> &args) {
    return call_builtin_raw(functype, args);
}

void set_error(skein_engine *engine, const std::string &kind,
               const std::string &message) {
    if (!engine)
        return;
    engine->last_error_kind = kind;
    engine->last_error_message = message;
    if (engine->error_callback)
        engine->error_callback(engine->userdata, kind.c_str(),
                               message.c_str());
}

void set_error_from_value(skein_engine *engine, struct value_t *error) {
    if (!engine)
        return;
    if (error && error->type == T_error) {
        const error_value_t *value = (const error_value_t *)error;
        set_error(engine, value->kind, value->message);
    } else {
        set_error(engine, "script.eval", "script evaluation failed");
    }
}

bool check_engine(skein_engine *engine, const char *operation) {
    if (!engine)
        return false;
    if (engine->owner != std::this_thread::get_id()) {
        set_error(engine, "engine.thread",
                  std::string(operation) +
                      " must be called from the engine owner thread");
        return false;
    }
    return true;
}

bool ensure_modules(std::string &error) {
    std::lock_guard<std::mutex> lock(module_mutex);
    if (modules_ready)
        return true;
    if (!builtins_register_modules(error))
        return false;
    modules_ready = true;
    return true;
}

skein::typecheck::Mode typecheck_mode(int configured) {
    switch (configured) {
        case 0:
            return skein::typecheck::Mode::Off;
        case 1:
            return skein::typecheck::Mode::Loose;
        case 3:
            return skein::typecheck::Mode::Strict;
        case 2:
        default:
            return skein::typecheck::Mode::Warn;
    }
}

void shutdown_engine() {
    eval_run_root_defers();
    fiber_disable_generator_warnings();
    task_shutdown();
    fiber_shutdown();
    http_shutdown();
#ifdef SKEIN_ENABLE_HTTP2
    http2_shutdown();
#endif
    net_shutdown();
    donescope();
    package_clear_import_seeds();
    ref_shutdown();
    ast_thread_shutdown();
    process_spawn_shutdown();
    skein_vm_shutdown();
    structtype_shutdown();
    event_loop_shutdown();
    process_spawn_finish();
    set_active_eval_context(nullptr);
    skein_context_set(nullptr);
}

} // namespace

extern "C" {

void skein_engine_config_init(skein_engine_config *config) {
    if (!config)
        return;
    std::memset(config, 0, sizeof(*config));
    config->size = sizeof(*config);
    config->typecheck = 2;
}

skein_engine *skein_engine_new(const skein_engine_config *config) {
    if (config && config->size != 0 &&
        config->size < sizeof(skein_engine_config))
        return nullptr;
    if (config && config->package_path_count > 0 && !config->package_paths)
        return nullptr;

    if (engine_active)
        return nullptr;

    skein_engine *engine = new (std::nothrow) skein_engine();
    if (!engine)
        return nullptr;
    if (config) {
        engine->error_callback = config->error;
        engine->userdata = config->userdata;
        engine->source_name =
            config->source_name ? config->source_name : "<engine>";
        engine->source_path = config->source_path ? config->source_path : "";
        if (config->package_paths) {
            engine->package_paths.reserve(config->package_path_count);
            for (size_t i = 0; i < config->package_path_count; ++i) {
                if (config->package_paths[i])
                    engine->package_paths.emplace_back(config->package_paths[i]);
            }
        }
    } else {
        engine->source_name = "<engine>";
    }

    platform_init();
    g_interactive = false;
    skein::typecheck::set_mode(
        typecheck_mode(config ? config->typecheck : 2));

    engine->hooks = {engine_call, engine_call_builtin,
                     engine_call_builtin_raw, runtime_error_report};
    skein::native_async::install(&engine->hooks);
    skein_context_set(&engine->hooks);

    std::string module_error;
    if (!ensure_modules(module_error)) {
        set_error(engine, "engine.setup", module_error);
        skein_context_set(nullptr);
        delete engine;
        return nullptr;
    }

    package_configure(engine->source_path, engine->package_paths);
    set_active_eval_context(&engine->context);
    eval_begin_root_defers();
    initscope();
    package_install_default_std();
    engine->owner = std::this_thread::get_id();
    engine_active = true;
    return engine;
}

void skein_engine_free(skein_engine *engine) {
    if (!engine)
        return;
    if (engine->owner != std::this_thread::get_id()) {
        set_error(engine, "engine.thread",
                  "skein_engine_free must be called from the owner thread");
        return;
    }
    shutdown_engine();
    engine_active = false;
    delete engine;
}

const char *skein_engine_last_error_kind(const skein_engine *engine) {
    return engine ? engine->last_error_kind.c_str() : "";
}

const char *skein_engine_last_error_message(const skein_engine *engine) {
    return engine ? engine->last_error_message.c_str() : "";
}

skein_status skein_engine_eval(skein_engine *engine, const char *source,
                               skein_value **result) {
    if (result)
        *result = nullptr;
    if (!check_engine(engine, "skein_engine_eval"))
        return SKEIN_ERROR;
    if (!source) {
        set_error(engine, "engine.argument", "source must not be null");
        return SKEIN_ERROR;
    }

    script_eval_options options;
    options.source_name = engine->source_name;
    options.package_name = "engine";
    options.module_name = engine->source_name;
    options.isolated_scope = false;
    options.typecheck = true;
    options.collect_diagnostics = true;

    eval_capture_snapshot snapshot;
    eval_capture_begin(snapshot);
    struct value_t *value = nullptr;
    std::string error;
    const bool ok = script_eval(source, options, value, error);
    eval_capture_result captured = eval_capture_end(snapshot);

    if (!ok || captured.failed) {
        if (captured.failed)
            set_error_from_value(engine, captured.error);
        else
            set_error(engine, "script.eval", error);
        freeval(value);
        freeval(captured.error);
        return SKEIN_ERROR;
    }
    freeval(captured.error);
    if (result)
        *result = (skein_value *)value;
    else
        freeval(value);
    return SKEIN_OK;
}

skein_status skein_engine_call(skein_engine *engine,
                               const skein_value *callee,
                               const skein_value *const *args, size_t argc,
                               skein_value **result) {
    if (result)
        *result = nullptr;
    if (!check_engine(engine, "skein_engine_call"))
        return SKEIN_ERROR;
    if (!callee || (argc > 0 && !args)) {
        set_error(engine, "engine.argument",
                  "callee and arguments must not be null");
        return SKEIN_ERROR;
    }

    std::vector<struct value_t *> call_args;
    call_args.reserve(argc);
    for (size_t i = 0; i < argc; ++i)
        call_args.push_back(dupval((struct value_t *)args[i]));

    eval_capture_snapshot snapshot;
    eval_capture_begin(snapshot);
    struct value_t *value =
        call_value_args((struct value_t *)callee, std::move(call_args));
    eval_capture_result captured = eval_capture_end(snapshot);
    if (captured.failed) {
        set_error_from_value(engine, captured.error);
        freeval(captured.error);
        freeval(value);
        return SKEIN_ERROR;
    }
    freeval(captured.error);
    if (!value) {
        set_error(engine, "script.call", "call failed");
        return SKEIN_ERROR;
    }
    if (result)
        *result = (skein_value *)value;
    else
        freeval(value);
    return SKEIN_OK;
}

skein_value *skein_engine_global(skein_engine *engine, const char *name) {
    if (!check_engine(engine, "skein_engine_global") || !name)
        return nullptr;
    struct value_t *value = lookup_global_symbol(name);
    return value ? (skein_value *)dupval(value) : nullptr;
}

void skein_engine_value_free(skein_engine *engine, skein_value *value) {
    (void)engine;
    freeval((struct value_t *)value);
}

skein_value *skein_engine_value_dup(skein_engine *engine,
                                    const skein_value *value) {
    (void)engine;
    return value ? (skein_value *)dupval((struct value_t *)value) : nullptr;
}

skein_value *skein_engine_null(skein_engine *engine) {
    return check_engine(engine, "skein_engine_null")
               ? (skein_value *)newnull()
               : nullptr;
}

skein_value *skein_engine_bool(skein_engine *engine, int value) {
    return check_engine(engine, "skein_engine_bool")
               ? (skein_value *)newboolval(value != 0)
               : nullptr;
}

skein_value *skein_engine_int(skein_engine *engine, int64_t value) {
    return check_engine(engine, "skein_engine_int")
               ? (skein_value *)newintval((long long)value)
               : nullptr;
}

skein_value *skein_engine_float(skein_engine *engine, double value) {
    return check_engine(engine, "skein_engine_float")
               ? (skein_value *)newfloatval(value)
               : nullptr;
}

skein_value *skein_engine_string(skein_engine *engine, const char *value) {
    if (!check_engine(engine, "skein_engine_string") || !value)
        return nullptr;
    return (skein_value *)newstrval(value);
}

skein_value *skein_engine_string_len(skein_engine *engine, const char *value,
                                     size_t len) {
    if (!check_engine(engine, "skein_engine_string_len") || !value)
        return nullptr;
    return (skein_value *)newstrval(value, len);
}

skein_value *skein_engine_bytes(skein_engine *engine, const void *data,
                                size_t len) {
    if (!check_engine(engine, "skein_engine_bytes") || (len > 0 && !data))
        return nullptr;
    return (skein_value *)newbytesval(
        std::string((const char *)data ? (const char *)data : "", len));
}

skein_value *skein_engine_list(skein_engine *engine) {
    return check_engine(engine, "skein_engine_list")
               ? (skein_value *)newlistval()
               : nullptr;
}

skein_value *skein_engine_dict(skein_engine *engine) {
    return check_engine(engine, "skein_engine_dict")
               ? (skein_value *)newdictval()
               : nullptr;
}

int skein_engine_is_null(const skein_value *value) {
    return !value || ((const struct value_t *)value)->type == T_null;
}

int skein_engine_as_bool(const skein_value *value, int *out) {
    if (!value || ((const struct value_t *)value)->type != T_bool)
        return 0;
    if (out)
        *out = ((const bool_value_t *)value)->value ? 1 : 0;
    return 1;
}

int skein_engine_as_int(const skein_value *value, int64_t *out) {
    if (!value || ((const struct value_t *)value)->type != T_int)
        return 0;
    if (out)
        *out = (int64_t)((const int_value_t *)value)->value;
    return 1;
}

int skein_engine_as_float(const skein_value *value, double *out) {
    if (!value || ((const struct value_t *)value)->type != T_float)
        return 0;
    if (out)
        *out = ((const float_value_t *)value)->value;
    return 1;
}

const char *skein_engine_as_string(const skein_value *value) {
    if (!value || ((const struct value_t *)value)->type != T_string)
        return nullptr;
    return ((const string_value_t *)value)->value;
}

const void *skein_engine_as_bytes(const skein_value *value, size_t *len) {
    if (!value || ((const struct value_t *)value)->type != T_bytes)
        return nullptr;
    const bytes_value_t *bytes = (const bytes_value_t *)value;
    if (len)
        *len = bytes->value.size();
    return bytes->value.data();
}

size_t skein_engine_list_len(const skein_value *value) {
    if (!value || ((const struct value_t *)value)->type != T_list)
        return 0;
    return ((const list_value_t *)value)->payload->items.size();
}

skein_value *skein_engine_list_get(skein_engine *engine,
                                   const skein_value *list, size_t index) {
    if (!check_engine(engine, "skein_engine_list_get"))
        return nullptr;
    if (!list || ((const struct value_t *)list)->type != T_list)
        return nullptr;
    const list_value_t *items = (const list_value_t *)list;
    if (index >= items->payload->items.size())
        return nullptr;
    return (skein_value *)dupval(items->payload->items[index]);
}

int skein_engine_list_push(skein_engine *engine, skein_value *list,
                           skein_value *item) {
    if (!check_engine(engine, "skein_engine_list_push"))
        return 0;
    if (!list || ((struct value_t *)list)->type != T_list || !item)
        return 0;
    list_value_t *items = (list_value_t *)list;
    if (items->payload->frozen)
        return 0;
    items->payload->items.push_back((struct value_t *)item);
    return 1;
}

size_t skein_engine_dict_len(const skein_value *value) {
    if (!value || ((const struct value_t *)value)->type != T_dict)
        return 0;
    return ((const dict_value_t *)value)->payload->items.size();
}

static struct value_t *dict_find(struct dict_value_t *dict, const char *key) {
    for (auto &entry : dict->payload->items) {
        if (entry.first && entry.first->type == T_string &&
            std::strcmp(((string_value_t *)entry.first)->value, key) == 0)
            return entry.second;
    }
    return nullptr;
}

skein_value *skein_engine_dict_get(skein_engine *engine,
                                   const skein_value *dict,
                                   const char *key) {
    if (!check_engine(engine, "skein_engine_dict_get") || !dict || !key)
        return nullptr;
    if (((const struct value_t *)dict)->type != T_dict)
        return nullptr;
    struct value_t *value = dict_find((dict_value_t *)dict, key);
    return value ? (skein_value *)dupval(value) : nullptr;
}

int skein_engine_dict_set(skein_engine *engine, skein_value *dict,
                          const char *key, skein_value *value) {
    if (!check_engine(engine, "skein_engine_dict_set") || !dict || !key ||
        !value)
        return 0;
    if (((struct value_t *)dict)->type != T_dict)
        return 0;
    dict_value_t *object = (dict_value_t *)dict;
    for (auto &entry : object->payload->items) {
        if (entry.first && entry.first->type == T_string &&
            std::strcmp(((string_value_t *)entry.first)->value, key) == 0) {
            freeval(entry.second);
            entry.second = (struct value_t *)value;
            return 1;
        }
    }
    dict_append_item(object, newstrval(key), (struct value_t *)value);
    return 1;
}

} // extern "C"

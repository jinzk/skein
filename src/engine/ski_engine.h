#ifndef SKI_ENGINE_H
#define SKI_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#include "ski_module.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Embedding API v1.
 *
 * An engine owns one interpreter instance: a global scope, the default `std`
 * namespace, parser state and runtime hooks.  Create it, evaluate or call
 * script values, then free it.  v1 is single-threaded: all calls for one
 * engine must happen on the thread that created it.  A process may create one
 * engine at a time per thread.
 *
 * Values returned by this API are owned by the caller and must be released
 * with ski_engine_value_free() before the engine is freed.  Argument values
 * are borrowed for the duration of the call.  Do not mix values between
 * engines.
 */

typedef struct ski_engine ski_engine;

typedef struct ski_engine_config {
    /* Must be sizeof(ski_engine_config) for this build. */
    size_t size;
    void *userdata;
    /* Optional error observer, called on the thread that reports the error. */
    void (*error)(void *userdata, const char *kind, const char *message);
    /* 0 = off, 1 = loose, 2 = warn, 3 = strict; other values use warn. */
    int typecheck;
    /* Source name used for diagnostics; NULL means "<engine>". */
    const char *source_name;
    /* Entry source path.  Relative imports resolve from its directory.
     * NULL or "" uses the current working directory. */
    const char *source_path;
    /* Extra package search roots, in addition to the source directory. */
    const char *const *package_paths;
    size_t package_path_count;
} ski_engine_config;

/* Fill a config with defaults.  Call this before overriding fields. */
void ski_engine_config_init(ski_engine_config *config);

/* Create an engine.  Returns NULL when the configuration is invalid, another
 * engine already exists on this thread, or setup fails. */
ski_engine *ski_engine_new(const ski_engine_config *config);
void ski_engine_free(ski_engine *engine);

/* Last error recorded by a failed call.  Kind and message stay valid until
 * the next call on the same engine. */
const char *ski_engine_last_error_kind(const ski_engine *engine);
const char *ski_engine_last_error_message(const ski_engine *engine);

/* Evaluate source in the engine's global scope.  Definitions persist for
 * later calls.  On success `*result` receives an owned value (possibly null);
 * on failure it is set to NULL. */
ski_status ski_engine_eval(ski_engine *engine, const char *source,
                               ski_value **result);

/* Call a callable value with borrowed arguments.  The result is owned. */
ski_status ski_engine_call(ski_engine *engine,
                               const ski_value *callee,
                               const ski_value *const *args, size_t argc,
                               ski_value **result);

/* Return an owned copy of a global, or NULL when it does not exist. */
ski_value *ski_engine_global(ski_engine *engine, const char *name);

void ski_engine_value_free(ski_engine *engine, ski_value *value);
ski_value *ski_engine_value_dup(ski_engine *engine,
                                    const ski_value *value);

ski_value *ski_engine_null(ski_engine *engine);
ski_value *ski_engine_bool(ski_engine *engine, int value);
ski_value *ski_engine_int(ski_engine *engine, int64_t value);
ski_value *ski_engine_float(ski_engine *engine, double value);
ski_value *ski_engine_string(ski_engine *engine, const char *value);
ski_value *ski_engine_string_len(ski_engine *engine, const char *value,
                                     size_t len);
ski_value *ski_engine_bytes(ski_engine *engine, const void *data,
                                size_t len);
ski_value *ski_engine_list(ski_engine *engine);
ski_value *ski_engine_dict(ski_engine *engine);

int ski_engine_is_null(const ski_value *value);
int ski_engine_as_bool(const ski_value *value, int *out);
int ski_engine_as_int(const ski_value *value, int64_t *out);
int ski_engine_as_float(const ski_value *value, double *out);
/* Returned strings stay valid while `value` is alive. */
const char *ski_engine_as_string(const ski_value *value);
const void *ski_engine_as_bytes(const ski_value *value, size_t *len);

size_t ski_engine_list_len(const ski_value *value);
ski_value *ski_engine_list_get(ski_engine *engine,
                                   const ski_value *list, size_t index);
/* Transfers ownership of `item` to the list. */
int ski_engine_list_push(ski_engine *engine, ski_value *list,
                           ski_value *item);

size_t ski_engine_dict_len(const ski_value *value);
ski_value *ski_engine_dict_get(ski_engine *engine,
                                   const ski_value *dict, const char *key);
/* Transfers ownership of `value` to the dict. */
int ski_engine_dict_set(ski_engine *engine, ski_value *dict,
                          const char *key, ski_value *value);

#ifdef __cplusplus
}
#endif

#endif

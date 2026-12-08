#ifndef SKEIN_ENGINE_H
#define SKEIN_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#include "skein_module.h"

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
 * with skein_engine_value_free() before the engine is freed.  Argument values
 * are borrowed for the duration of the call.  Do not mix values between
 * engines.
 */

typedef struct skein_engine skein_engine;

typedef struct skein_engine_config {
    /* Must be sizeof(skein_engine_config) for this build. */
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
} skein_engine_config;

/* Fill a config with defaults.  Call this before overriding fields. */
void skein_engine_config_init(skein_engine_config *config);

/* Create an engine.  Returns NULL when the configuration is invalid, another
 * engine already exists on this thread, or setup fails. */
skein_engine *skein_engine_new(const skein_engine_config *config);
void skein_engine_free(skein_engine *engine);

/* Last error recorded by a failed call.  Kind and message stay valid until
 * the next call on the same engine. */
const char *skein_engine_last_error_kind(const skein_engine *engine);
const char *skein_engine_last_error_message(const skein_engine *engine);

/* Evaluate source in the engine's global scope.  Definitions persist for
 * later calls.  On success `*result` receives an owned value (possibly null);
 * on failure it is set to NULL. */
skein_status skein_engine_eval(skein_engine *engine, const char *source,
                               skein_value **result);

/* Call a callable value with borrowed arguments.  The result is owned. */
skein_status skein_engine_call(skein_engine *engine,
                               const skein_value *callee,
                               const skein_value *const *args, size_t argc,
                               skein_value **result);

/* Return an owned copy of a global, or NULL when it does not exist. */
skein_value *skein_engine_global(skein_engine *engine, const char *name);

void skein_engine_value_free(skein_engine *engine, skein_value *value);
skein_value *skein_engine_value_dup(skein_engine *engine,
                                    const skein_value *value);

skein_value *skein_engine_null(skein_engine *engine);
skein_value *skein_engine_bool(skein_engine *engine, int value);
skein_value *skein_engine_int(skein_engine *engine, int64_t value);
skein_value *skein_engine_float(skein_engine *engine, double value);
skein_value *skein_engine_string(skein_engine *engine, const char *value);
skein_value *skein_engine_string_len(skein_engine *engine, const char *value,
                                     size_t len);
skein_value *skein_engine_bytes(skein_engine *engine, const void *data,
                                size_t len);
skein_value *skein_engine_list(skein_engine *engine);
skein_value *skein_engine_dict(skein_engine *engine);

int skein_engine_is_null(const skein_value *value);
int skein_engine_as_bool(const skein_value *value, int *out);
int skein_engine_as_int(const skein_value *value, int64_t *out);
int skein_engine_as_float(const skein_value *value, double *out);
/* Returned strings stay valid while `value` is alive. */
const char *skein_engine_as_string(const skein_value *value);
const void *skein_engine_as_bytes(const skein_value *value, size_t *len);

size_t skein_engine_list_len(const skein_value *value);
skein_value *skein_engine_list_get(skein_engine *engine,
                                   const skein_value *list, size_t index);
/* Transfers ownership of `item` to the list. */
int skein_engine_list_push(skein_engine *engine, skein_value *list,
                           skein_value *item);

size_t skein_engine_dict_len(const skein_value *value);
skein_value *skein_engine_dict_get(skein_engine *engine,
                                   const skein_value *dict, const char *key);
/* Transfers ownership of `value` to the dict. */
int skein_engine_dict_set(skein_engine *engine, skein_value *dict,
                          const char *key, skein_value *value);

#ifdef __cplusplus
}
#endif

#endif

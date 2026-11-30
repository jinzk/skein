#ifndef SKEIN_IO_OPTIONS_H
#define SKEIN_IO_OPTIONS_H

#include "dict.h"
#include "valuetype.h"

/* Small helper for C++ builtins that call std.io through call_io_builtin.
 * std.io takes its optional arguments as a final options dict. */
inline struct value_t *io_timeout_options(long long timeout_ms) {
    dict_value_t *options = newdictval();
    dict_append_item(options, newstrval("timeout_ms"),
                     newintval(timeout_ms));
    return (struct value_t *)options;
}

inline struct value_t *io_limit_options(std::size_t limit) {
    dict_value_t *options = newdictval();
    dict_append_item(options, newstrval("limit"),
                     newintval((long long)limit));
    return (struct value_t *)options;
}

#endif

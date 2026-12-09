#ifndef SKEIN_KV_ROCKS_H
#define SKEIN_KV_ROCKS_H

#include "valuetype.h"

#include <vector>

struct value_t *call_kv_rocks_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

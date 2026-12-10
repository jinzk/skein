#ifndef SKI_KV_LEVELDB_H
#define SKI_KV_LEVELDB_H

#include "valuetype.h"

#include <vector>

struct value_t *call_kv_leveldb_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

#ifndef SKI_RANDOM_BUILTIN_H
#define SKI_RANDOM_BUILTIN_H

#include "valuetype.h"

#include <vector>

struct value_t *call_random_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

#ifndef SKI_GENERATOR_H
#define SKI_GENERATOR_H

#include "valuetype.h"

#include <vector>

struct value_t *call_generator_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

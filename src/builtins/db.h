#ifndef SKI_DB_H
#define SKI_DB_H

#include "valuetype.h"

#include <vector>

struct value_t *call_db_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

#ifndef SKEIN_WEB_BODY_H
#define SKEIN_WEB_BODY_H

#include "valuetype.h"

#include <vector>

struct value_t *call_web_body_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

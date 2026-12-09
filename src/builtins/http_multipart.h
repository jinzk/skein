#ifndef SKEIN_HTTP_MULTIPART_H
#define SKEIN_HTTP_MULTIPART_H

#include "valuetype.h"

#include <vector>

struct value_t *call_http_multipart_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

#ifndef SKEIN_BUILTINS_SCRIPT_H
#define SKEIN_BUILTINS_SCRIPT_H

#include <vector>

struct value_t;

struct value_t *call_script_eval_builtin(
    const std::vector<struct value_t *> &args);

#endif

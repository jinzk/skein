#ifndef SKEIN_IPC_SHARED_H
#define SKEIN_IPC_SHARED_H

#include <vector>

struct value_t;

/* Private std._ipc_shared entry points.  Public API lives in lib/std/ipc.skein. */
struct value_t *call_ipc_shared_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

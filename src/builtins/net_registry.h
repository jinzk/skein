#ifndef SKEIN_NET_REGISTRY_H
#define SKEIN_NET_REGISTRY_H

#include <vector>

struct value_t;

/* Private std._net.connection_registry entry point. */
struct value_t *call_net_registry_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

#include "net_registry.h"

#include "builtins_internal.h"
#include "builtin_ids.h"
#include "net_internal.h"
#include "valuetype.h"

#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

struct connection_registry_value
    : std::enable_shared_from_this<connection_registry_value> {
    mutable std::mutex mutex;
    std::vector<value_t *> connections;

    ~connection_registry_value() { close_all(); }

    int close_all() {
        std::vector<value_t *> snapshot;
        {
            std::lock_guard<std::mutex> lock(mutex);
            snapshot.swap(connections);
        }
        for (value_t *connection : snapshot) {
            skein::builtins_internal::close_socket(connection);
            freeval(connection);
        }
        return (int)snapshot.size();
    }
};

bool same_connection(const value_t *left, const value_t *right) {
    if (left == right)
        return true;
    if (!left || !right || left->type != right->type)
        return false;
    if (left->type == T_userdata) {
        const userdata_value_t *a =
            reinterpret_cast<const userdata_value_t *>(left);
        const userdata_value_t *b =
            reinterpret_cast<const userdata_value_t *>(right);
        return a->meta == b->meta && a->data == b->data;
    }
    return false;
}

std::string registry_describe(const void *data) {
    const connection_registry_value *registry =
        static_cast<const connection_registry_value *>(data);
    if (!registry)
        return "<connection_registry>";
    std::lock_guard<std::mutex> lock(registry->mutex);
    return "<connection_registry: " +
           std::to_string(registry->connections.size()) + ">";
}

void registry_for_each_child(
    const void *data,
    const std::function<void(const struct value_t *child)> &visit) {
    const connection_registry_value *registry =
        static_cast<const connection_registry_value *>(data);
    if (!registry)
        return;
    std::lock_guard<std::mutex> lock(registry->mutex);
    for (const value_t *connection : registry->connections)
        visit(connection);
}

value_t *registry_get_field(value_t *self, void *data, const char *name);

value_t *registry_get_field_plain(void *data, const char *name) {
    return registry_get_field(nullptr, data, name);
}

const native_type kConnectionRegistryType = {
    "connection_registry",
    registry_describe,
    nullptr,
    registry_get_field_plain,
    nullptr,
    registry_for_each_child,
    registry_get_field,
};

value_t *registry_add(const std::shared_ptr<connection_registry_value> &registry,
                      const std::vector<value_t *> &args) {
    if (args.size() != 1 || !args[0] || args[0]->type == T_null) {
        yyerror("std.net.connection_registry.add expects a connection");
        return nullptr;
    }
    value_t *stored = dupval(args[0]);
    std::lock_guard<std::mutex> lock(registry->mutex);
    registry->connections.push_back(stored);
    return newnull();
}

value_t *registry_get_field(value_t *self, void *data, const char *name) {
    connection_registry_value *raw =
        static_cast<connection_registry_value *>(data);
    if (!raw || !name) {
        yyerror("std.net.connection_registry has no such field");
        return nullptr;
    }
    std::shared_ptr<connection_registry_value> registry =
        raw->shared_from_this();
    auto method = [registry, self](
        std::function<value_t *(const std::vector<value_t *> &)> call) {
        value_t *fn = newnativeval(std::move(call), registry);
        native_add_child(fn, self);
        return fn;
    };
    if (std::strcmp(name, "add") == 0) {
        return method([registry](const std::vector<value_t *> &args) {
            return registry_add(registry, args);
        });
    }
    if (std::strcmp(name, "remove") == 0) {
        return method([registry](const std::vector<value_t *> &args) {
            if (args.size() != 1) {
                yyerror("std.net.connection_registry.remove expects a "
                        "connection");
                return (value_t *)nullptr;
            }
            std::lock_guard<std::mutex> lock(registry->mutex);
            for (std::size_t i = 0; i < registry->connections.size(); ++i) {
                if (!same_connection(registry->connections[i], args[0]))
                    continue;
                freeval(registry->connections[i]);
                registry->connections.erase(
                    registry->connections.begin() + (std::ptrdiff_t)i);
                return newboolval(true);
            }
            return newboolval(false);
        });
    }
    if (std::strcmp(name, "contains") == 0) {
        return method([registry](const std::vector<value_t *> &args) {
            if (args.size() != 1) {
                yyerror("std.net.connection_registry.contains expects a "
                        "connection");
                return (value_t *)nullptr;
            }
            std::lock_guard<std::mutex> lock(registry->mutex);
            for (const value_t *connection : registry->connections) {
                if (same_connection(connection, args[0]))
                    return newboolval(true);
            }
            return newboolval(false);
        });
    }
    if (std::strcmp(name, "size") == 0) {
        return method([registry](const std::vector<value_t *> &args) {
            if (!args.empty()) {
                yyerror("std.net.connection_registry.size expects no "
                        "arguments");
                return (value_t *)nullptr;
            }
            std::lock_guard<std::mutex> lock(registry->mutex);
            return newintval((long long)registry->connections.size());
        });
    }
    if (std::strcmp(name, "close_all") == 0) {
        return method([registry](const std::vector<value_t *> &args) {
            if (!args.empty()) {
                yyerror("std.net.connection_registry.close_all expects no "
                        "arguments");
                return (value_t *)nullptr;
            }
            return newintval((long long)registry->close_all());
        });
    }
    yyerror("std.net.connection_registry has no field %s", name);
    return nullptr;
}

}  // namespace

value_t *call_net_registry_builtin(
    int functype, const std::vector<struct value_t *> &args) {
    if (functype == B_net_connection_registry) {
        if (!args.empty()) {
            yyerror("std.net.connection_registry expects no arguments");
            return nullptr;
        }
        auto registry = std::make_shared<connection_registry_value>();
        return newuserdataval(&kConnectionRegistryType, std::move(registry));
    }
    yyerror("unknown net registry function");
    return nullptr;
}

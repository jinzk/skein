#include "import_runtime.h"

#include "diagnostics.h"
#include "dict.h"
#include "structtype.h"
#include "valuetype.h"
#include "value_runtime.h"

#include <cstring>
#include <cctype>
#include <string>
#include <unordered_set>

namespace skein::import_runtime {
namespace {

std::string strip_import_marker(const std::string &path) {
    if (!path.empty() && path[0] == '\x02')
        return path.substr(1);
    return path;
}

void fail(import_runtime::result &out) {
    release(out);
    diag_mark_script_failure();
}

} // namespace

value_t *selection_value(value_t *ns, const std::string &name) {
    if (!ns || ns->type != T_dict || name.empty())
        return NULL;
    struct string_value_t key;
    key.type = T_string;
    key.value = const_cast<char *>(name.c_str());
    int found = dict_find_index((struct dict_value_t *)ns,
                                (struct value_t *)&key);
    if (found < 0)
        return NULL;
    return dupval(((struct dict_value_t *)ns)->payload->items[(size_t)found]
                      .second);
}

bool selection_is_type(const std::string &package, const std::string &name) {
    if (package.empty() || name.empty())
        return false;
    return structtype_is_exported_type(package.c_str(), name.c_str());
}

bool prepare(const request &request, package_loader load, result &out) {
    out = result();
    out.display_path = strip_import_marker(request.path);
    if (!load) {
        yyerror("import support is not installed");
        diag_mark_script_failure();
        return false;
    }

    std::string error;
    int errors_before = diag_error_count();
    out.ns = load(request.path.c_str(),
                  request.base.empty() ? NULL : request.base.c_str(),
                  &out.imported_package, error);
    if (!out.ns) {
        if (diag_error_count() == errors_before) {
            yyerror("import %s: %s", out.display_path.c_str(),
                    error.c_str());
        }
        diag_mark_script_failure();
        return false;
    }

    const std::string &path = request.path;
    out.target = strip_import_marker(
        out.imported_package.empty() ? path : out.imported_package);

    if (!request.selections.empty()) {
        for (const selection &item : request.selections) {
            value_t *value = selection_value(out.ns, item.name);
            bool type_only = false;
            if (!value) {
                type_only = selection_is_type(out.target, item.name);
                if (!type_only) {
                    yyerror("import name not found: %s", item.name.c_str());
                    fail(out);
                    return false;
                }
                value = newnull();
            }
            binding bound;
            bound.source_name = item.name;
            bound.name = item.alias.empty() ? item.name : item.alias;
            bound.value = value;
            bound.type_only = type_only;
            bound.slot = item.slot;
            out.bindings.push_back(std::move(bound));
        }
        freeval(out.ns);
        out.ns = nullptr;
        return true;
    }

    out.package_binding = request.alias.empty()
                              ? import_binding_name(request.path.c_str())
                              : request.alias;
    return true;
}

void release(result &out) {
    freeval(out.ns);
    out.ns = nullptr;
    for (binding &bound : out.bindings) {
        freeval(bound.value);
        bound.value = nullptr;
    }
    out.bindings.clear();
}

void register_selection_aliases(const result &resolved) {
    if (resolved.target.empty())
        return;
    for (const binding &bound : resolved.bindings) {
        structtype_register_type_alias(
            diag_current_source_name().c_str(), bound.name.c_str(),
            resolved.target.c_str(), bound.source_name.c_str());
    }
}

namespace {

bool valid_type_path(const std::string &path) {
    if (path.empty() || path[0] == '.' || path[0] == '@' ||
        path[0] == '\x02')
        return false;
    for (char c : path) {
        if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.'))
            return false;
    }
    return true;
}

void register_child_type_paths(const char *importer,
                               const std::string &visible,
                               const std::string &alias_path,
                               const value_t *namespace_value,
                               std::unordered_set<const dict_payload *> &visited) {
    if (!namespace_value || namespace_value->type != T_dict)
        return;
    const dict_value_t *dict = (const dict_value_t *)namespace_value;
    if (!dict->payload || !visited.insert(dict->payload.get()).second)
        return;
    for (const auto &entry : dict->payload->items) {
        if (!entry.first || entry.first->type != T_string ||
            !entry.second || entry.second->type != T_dict)
            continue;
        const dict_value_t *child = (const dict_value_t *)entry.second;
        if (!child->payload || !child->payload->is_namespace ||
            child->payload->logical_package.empty())
            continue;
        const std::string name =
            ((const string_value_t *)entry.first)->value;
        const std::string child_visible = visible + "." + name;
        const std::string child_alias = alias_path + "." + name;
        const std::string &target = child->payload->logical_package;
        structtype_register_alias(importer, child_visible.c_str(),
                                  target.c_str());
        if (child_alias != child_visible)
            structtype_register_alias(importer, child_alias.c_str(),
                                      target.c_str());
        register_child_type_paths(importer, child_visible, child_alias,
                                  entry.second, visited);
    }
}

} // namespace

void register_package_alias(const request &request, const result &resolved,
                            const value_t *namespace_value) {
    const std::string &path = request.path;
    if (path.empty() || path[0] == '.' || path[0] == '@')
        return;
    std::string alias = request.alias;
    if (alias.empty()) {
        size_t dot = path.rfind('.');
        alias = dot == std::string::npos ? path : path.substr(dot + 1);
    }
    const std::string target = resolved.imported_package.empty()
                                   ? path
                                   : resolved.imported_package;
    structtype_register_alias(
        diag_current_source_name().c_str(), alias.c_str(), target.c_str());
    if (valid_type_path(path) && path != alias) {
        structtype_register_alias(
            diag_current_source_name().c_str(), path.c_str(),
            target.c_str());
    }
    const value_t *ns = namespace_value ? namespace_value : resolved.ns;
    if (ns && valid_type_path(path)) {
        std::unordered_set<const dict_payload *> visited;
        register_child_type_paths(diag_current_source_name().c_str(), path,
                                  alias, ns, visited);
    }
}

} // namespace skein::import_runtime

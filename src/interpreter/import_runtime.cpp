#include "import_runtime.h"

#include "diagnostics.h"
#include "dict.h"
#include "structtype.h"
#include "valuetype.h"
#include "value_runtime.h"

#include <cstring>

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

void register_package_alias(const request &request, const result &resolved) {
    const std::string &path = request.path;
    if (path.empty() || path[0] == '.' || path[0] == '@')
        return;
    std::string alias = request.alias;
    if (alias.empty()) {
        size_t dot = path.rfind('.');
        alias = dot == std::string::npos ? path : path.substr(dot + 1);
    }
    structtype_register_alias(
        diag_current_source_name().c_str(), alias.c_str(),
        resolved.imported_package.empty() ? path.c_str()
                                          : resolved.imported_package.c_str());
}

} // namespace skein::import_runtime

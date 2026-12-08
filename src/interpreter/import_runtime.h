#ifndef SKEIN_IMPORT_RUNTIME_H
#define SKEIN_IMPORT_RUNTIME_H

#include <cstdint>
#include <string>
#include <vector>

struct value_t;

namespace skein::import_runtime {

/* Backend-neutral description of one runtime import statement.  AST, VM and
 * JIT descriptors are converted into this form before resolution. */
struct selection {
    std::string name;
    std::string alias;
    int32_t slot = -1;
};

struct request {
    std::string path;
    std::string base;
    std::string alias;
    std::vector<selection> selections;
};

/* One resolved selective binding.  `value` is owned by the result until the
 * caller transfers it into a symbol, direct slot, or release(). */
struct binding {
    std::string source_name;
    std::string name;
    value_t *value = nullptr;
    bool type_only = false;
    int32_t slot = -1;
};

struct result {
    /* Owned package namespace for a plain package import.  Null for selective
     * imports because their values are already duplicated into `bindings`. */
    value_t *ns = nullptr;
    std::string imported_package;
    std::string target;
    std::string display_path;
    std::string package_binding;
    std::vector<binding> bindings;
};

/* Package loader callback so this shared layer can live below both the
 * interpreter and the JIT.  Must have package_import semantics. */
using package_loader = value_t *(*)(const char *path, const char *base,
                                    std::string *package_out,
                                    std::string &error);

/* Load the package, validate selections, and build owned bindings.  Reports
 * diagnostics and returns false on failure. */
bool prepare(const request &request, package_loader load, result &out);

/* Free anything still owned by the result after a failed or partial bind. */
void release(result &out);

/* Register the type aliases implied by selective imports.  Call only after
 * every binding was installed successfully. */
void register_selection_aliases(const result &resolved);

/* Register the package-name -> logical-package alias after a successful plain
 * import. */
void register_package_alias(const request &request, const result &resolved,
                            const value_t *namespace_value = nullptr);

/* Shared low-level lookup used by the AST, VM and JIT import paths. */
value_t *selection_value(value_t *ns, const std::string &name);
bool selection_is_type(const std::string &package, const std::string &name);

} // namespace skein::import_runtime

#endif

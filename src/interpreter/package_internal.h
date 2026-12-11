#ifndef SKI_PACKAGE_INTERNAL_H
#define SKI_PACKAGE_INTERNAL_H

#include "package.h"

#include <filesystem>
#include <string>
#include <vector>

namespace ski {
namespace package_internal {

namespace fs = std::filesystem;

fs::path path_from_utf8(const std::string &text);
std::string path_to_utf8(const fs::path &path);
std::string normalize_dir(const std::string &dir);
std::string absolute_dir(const std::string &dir);
std::string canonical_file(const fs::path &file);

bool is_source_extension(const fs::path &path);
fs::path module_manifest_path(const fs::path &root);
bool has_module_manifest(const fs::path &root);
bool is_module_manifest_name(const fs::path &path);

struct resolved_package {
    fs::path directory;
    fs::path file;
    std::string key;
    std::string package;
    std::string module;
};

bool is_identifier(const std::string &name);
bool is_reserved_main_package(const std::string &dotted);
std::vector<std::string> split_dotted(const std::string &path);
bool validate_package_parts(const std::string &dotted,
                            std::vector<std::string> &parts,
                            std::string &error);
bool resolve_package_file(const fs::path &parent, const std::string &last,
                          resolved_package &resolved);
bool resolve_package_at(const fs::path &base, const std::string &dotted,
                        resolved_package &resolved, std::string &error);
bool path_relative_dotted(const fs::path &root, const fs::path &file,
                          std::string &dotted);
bool path_within_root(const fs::path &root, const fs::path &path);
bool find_enclosing_module(const fs::path &file, fs::path &root,
                           std::string &module_name, bool &found,
                           std::string &error);
bool relative_import_allowed(const fs::path &base, std::string &error);

struct module_export_spec {
    bool is_package = false;
    std::string path;
    std::string alias;
};

struct module_manifest {
    std::string name;
    fs::path root;
    std::string source_path;
    std::vector<module_export_spec> exports;
    module_native_spec native;
};

/* Load and validate module.ski for `root`.  Results are cached per thread. */
const module_manifest *load_module_manifest(const fs::path &root,
                                            std::string &error);

} // namespace package_internal
} // namespace ski

#endif

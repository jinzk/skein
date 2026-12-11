#include "package_internal.h"

#include "path.h"

#include <system_error>

namespace ski {
namespace package_internal {

fs::path path_from_utf8(const std::string &text) {
    return ski::path_from_utf8(text);
}

std::string path_to_utf8(const fs::path &path) {
    return ski::path_to_utf8(path);
}

std::string normalize_dir(const std::string &dir) {
    std::error_code ec;
    fs::path path = path_from_utf8(dir);
    if (path.is_relative())
        path = fs::absolute(path, ec);
    if (ec)
        return dir;
    fs::path canonical = fs::weakly_canonical(path, ec);
    if (!ec)
        return path_to_utf8(canonical);
    return path_to_utf8(path.lexically_normal());
}

/* Like normalize_dir, but without touching the filesystem.  Used for the
 * entry script's directory so a run that never resolves a project module does
 * not pay for the first weakly_canonical call. */
std::string absolute_dir(const std::string &dir) {
    std::error_code ec;
    fs::path path = path_from_utf8(dir);
    if (path.is_relative())
        path = fs::absolute(path, ec);
    if (ec)
        return dir;
    return path_to_utf8(path.lexically_normal());
}

std::string canonical_file(const fs::path &file) {
    std::error_code ec;
    fs::path canonical = fs::weakly_canonical(file, ec);
    return ec ? path_to_utf8(file.lexically_normal())
              : path_to_utf8(canonical);
}

bool is_source_extension(const fs::path &path) {
    return path_to_utf8(path.extension()) == ".ski";
}

fs::path module_manifest_path(const fs::path &root) {
    return root / "module.ski";
}

bool has_module_manifest(const fs::path &root) {
    std::error_code ec;
    return fs::is_regular_file(module_manifest_path(root), ec);
}

bool is_module_manifest_name(const fs::path &path) {
    return path_to_utf8(path.filename()) == "module.ski";
}

} // namespace package_internal
} // namespace ski

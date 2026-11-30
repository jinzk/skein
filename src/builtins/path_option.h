#ifndef SKEIN_PATH_OPTION_H
#define SKEIN_PATH_OPTION_H

#include "dict.h"
#include "fs_api.h"
#include "path.h"
#include "runtime_state.h"
#include "valuetype.h"

#include <filesystem>
#include <string>
#include <system_error>

/* Shared helpers for local-file options across std.tls / std.http / std.log.
 * All local paths are resolved against the calling thread's cwd and report
 * structured fs.* errors instead of plain runtime errors. */
namespace skein_path {

inline bool option_string(value_t *options, const char *key,
                          std::string &out) {
    value_t *value = skein_fs::dict_get(options, key);
    if (!value) {
        out.clear();
        return true;
    }
    if (value->type != T_string) {
        skein_fs::raise_error(
            "fs.invalid_path",
            std::string(key) + " must be a string local path");
        return false;
    }
    out = ((string_value_t *)value)->value;
    return true;
}

inline std::string resolve(const std::string &path) {
    return thread_resolve_path(path);
}

inline bool require_existing_file(const std::string &path, const char *who) {
    std::error_code error;
    std::filesystem::file_status status =
        std::filesystem::status(skein::path_from_utf8(path), error);
    if (error == std::errc::permission_denied ||
        error == std::errc::operation_not_permitted) {
        skein_fs::raise_error(
            "fs.permission",
            std::string(who) + ": permission denied: " + path);
        return false;
    }
    if (error) {
        skein_fs::raise_error("fs.invalid_path",
                              std::string(who) + ": invalid path: " + path);
        return false;
    }
    if (!std::filesystem::exists(status)) {
        skein_fs::raise_error("fs.not_found",
                              std::string(who) + ": file not found: " + path);
        return false;
    }
    return true;
}

/* Read an optional local-file path: resolve it and require an existing file
 * when non-empty. */
inline bool option_file(value_t *options, const char *key, const char *who,
                        std::string &out) {
    std::string raw;
    if (!option_string(options, key, raw))
        return false;
    if (raw.empty()) {
        out.clear();
        return true;
    }
    out = resolve(raw);
    return require_existing_file(out, who);
}

/* Resolve and validate a path supplied as a positional argument. */
inline bool value_file(const std::string &raw, const char *who,
                       std::string &out) {
    out = resolve(raw);
    return require_existing_file(out, who);
}

/* Read an output path: missing targets are allowed, but relative paths are
 * still resolved against the thread cwd. */
inline bool option_output_path(value_t *options, const char *key,
                               const char *who, std::string &out) {
    std::string raw;
    if (!option_string(options, key, raw))
        return false;
    out = raw.empty() ? std::string() : resolve(raw);
    (void)who;
    return true;
}

/* TLS server certificate/key pairs must be supplied together. */
inline bool option_file_pair(value_t *options, const char *cert_key,
                             const char *key_key, const char *who,
                             std::string &cert, std::string &key) {
    if (!option_file(options, cert_key, who, cert) ||
        !option_file(options, key_key, who, key))
        return false;
    if (cert.empty() != key.empty()) {
        skein_fs::raise_error(
            "fs.invalid_path",
            std::string(who) + ": " + cert_key + " and " + key_key +
                " must be provided together");
        return false;
    }
    return true;
}

/* Common local-file options accepted by all std.http server entry points. */
inline bool option_server_tls_paths(value_t *options, const char *who,
                                    std::string &cert, std::string &key,
                                    std::string &client_ca) {
    return option_file_pair(options, "cert_path", "key_path", who, cert, key) &&
           option_file(options, "client_ca_path", who, client_ca);
}

} // namespace skein_path

#endif

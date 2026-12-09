#ifndef SKEIN_TLS_SERVER_OPTIONS_H
#define SKEIN_TLS_SERVER_OPTIONS_H

#include "fs_api.h"
#include "path_option.h"
#include "valuetype.h"

#include "builtin_enum.h"

#include <string>
#include <vector>

/* Shared TLS server option parsing for std.tls.server, std.http.listen_tls,
 * std.server and the thread/process server pools.  Path failures raise
 * structured fs.* errors; semantic option failures return a message. */
namespace skein_tls_server_options {

struct sni_cert {
    std::string server_name;
    std::string cert_file;
    std::string key_file;
};

struct options {
    std::string cert_path;
    std::string key_path;
    std::string client_ca_path;
    std::string client_auth = "none";
    std::vector<std::string> alpn;
    std::vector<sni_cert> certs;
};

inline std::string lower_ascii(std::string value) {
    for (char &ch : value) {
        if (ch >= 'A' && ch <= 'Z')
            ch = (char)(ch - 'A' + 'a');
    }
    return value;
}

inline bool read_optional_string(value_t *dict, const char *key,
                                 std::string &out, std::string &error,
                                 const char *who) {
    value_t *value = skein_fs::dict_get(dict, key);
    if (!value) {
        out.clear();
        return true;
    }
    if (value->type != T_string) {
        error = std::string(who) + ": " + key + " must be a string";
        return false;
    }
    out = ((string_value_t *)value)->value;
    return true;
}

/* Public TLS options carry std.tls.ClientAuth; the server internals keep the
 * lower-case spelling used by the OpenSSL configuration. */
inline bool client_auth_string(value_t *value, std::string &out) {
    out = "none";
    if (!value || value->type == T_null)
        return true;
    int variant = -1;
    if (!builtin_enum_arg(value, "std.tls", "ClientAuth", variant))
        return false;
    const std::string name = builtin_enum_variant_name(value);
    if (name == "None") {
        out = "none";
        return true;
    }
    if (name == "Optional") {
        out = "optional";
        return true;
    }
    if (name == "Required") {
        out = "required";
        return true;
    }
    return false;
}

inline bool option_client_auth(value_t *dict, std::string &out,
                               std::string &error, const char *who) {
    if (!client_auth_string(skein_fs::dict_get(dict, "client_auth"), out)) {
        error = std::string(who) + ": client_auth must be std.tls.ClientAuth";
        return false;
    }
    return true;
}

/* S-expression spelling used when a worker source is generated. */
inline const char *client_auth_literal(const std::string &name) {
    if (name == "optional")
        return "std.tls.ClientAuth.Optional";
    if (name == "required")
        return "std.tls.ClientAuth.Required";
    return "std.tls.ClientAuth.None";
}

inline value_t *client_auth_value(const std::string &name) {
    const char *variant = name == "optional"   ? "Optional"
                          : name == "required" ? "Required"
                                               : "None";
    return builtin_enum_value("std.tls", "ClientAuth", variant);
}

inline bool parse(value_t *dict, const char *who, options &out,
                  std::string &error) {
    if (!dict)
        return true;
    if (dict->type != T_dict) {
        error = std::string(who) + ": tls options must be a dict";
        return false;
    }

    /* Path validation intentionally uses skein_path so failures preserve the
     * structured fs.invalid_path / fs.not_found / fs.permission errors. */
    if (!skein_path::option_file_pair(dict, "cert_path", "key_path", who,
                                      out.cert_path, out.key_path) ||
        !skein_path::option_file(dict, "client_ca_path", who,
                                 out.client_ca_path))
        return false;

    if (!option_client_auth(dict, out.client_auth, error, who))
        return false;
    if (out.client_auth != "none" && out.client_ca_path.empty()) {
        error = std::string(who) +
                ": client_ca_path is required when client_auth is " +
                out.client_auth;
        return false;
    }

    out.alpn.clear();
    value_t *alpn = skein_fs::dict_get(dict, "alpn");
    if (alpn && alpn->type != T_null) {
        if (alpn->type != T_list) {
            error = std::string(who) + ": alpn must be a list of strings";
            return false;
        }
        list_value_t *list = (list_value_t *)alpn;
        for (value_t *item : list->payload->items) {
            if (!item || item->type != T_string) {
                error = std::string(who) + ": alpn entries must be strings";
                return false;
            }
            std::string protocol = ((string_value_t *)item)->value;
            if (protocol.empty() || protocol.size() > 255) {
                error = std::string(who) + ": invalid ALPN protocol";
                return false;
            }
            out.alpn.push_back(protocol);
        }
    }

    out.certs.clear();
    value_t *certs = skein_fs::dict_get(dict, "certs");
    if (certs && certs->type != T_null) {
        if (certs->type != T_list) {
            error = std::string(who) + ": certs must be a list";
            return false;
        }
        list_value_t *list = (list_value_t *)certs;
        for (value_t *item : list->payload->items) {
            if (!item || item->type != T_dict) {
                error = std::string(who) + ": certs entries must be dicts";
                return false;
            }
            sni_cert spec;
            if (!read_optional_string(item, "server_name", spec.server_name,
                                      error, who) ||
                !skein_path::option_file_pair(
                    item, "cert_path", "key_path", who, spec.cert_file,
                    spec.key_file))
                return false;
            spec.server_name = lower_ascii(spec.server_name);
            if (spec.server_name.empty() || spec.cert_file.empty() ||
                spec.key_file.empty()) {
                error = std::string(who) +
                        ": certs entries require server_name, cert_path and "
                        "key_path";
                return false;
            }
            if (spec.server_name.find('*') != std::string::npos &&
                spec.server_name.rfind("*.", 0) != 0) {
                error = std::string(who) +
                        ": wildcard server_name must start with \"*.\"";
                return false;
            }
            for (const sni_cert &existing : out.certs) {
                if (existing.server_name == spec.server_name) {
                    error = std::string(who) +
                            ": duplicate server_name in certs";
                    return false;
                }
            }
            out.certs.push_back(std::move(spec));
        }
    }
    return true;
}

} // namespace skein_tls_server_options

#endif

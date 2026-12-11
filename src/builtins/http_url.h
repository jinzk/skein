#ifndef SKI_HTTP_URL_H
#define SKI_HTTP_URL_H

#include <string>

namespace ski {
namespace http_internal {

struct url_parts {
    std::string host;
    int port = 80;
    std::string path = "/";
    bool tls = false;
};

std::string connection_key(const url_parts &url, bool verify,
                           const std::string &ca_file,
                           const std::string &cert_file,
                           const std::string &key_file);

bool parse_url(const std::string &url, url_parts &parts, std::string &error);

void split_request_target(const std::string &target, std::string &path,
                          std::string &query);

bool same_http_origin(const std::string &left, const std::string &right);

std::string resolve_redirect_url(const std::string &base,
                                 const std::string &location);

} // namespace http_internal
} // namespace ski

#endif

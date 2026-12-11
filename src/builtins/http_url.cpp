#include "http_url.h"

#include <cerrno>
#include <cstdlib>
#include <string>
#include <vector>

namespace ski {
namespace http_internal {

std::string connection_key(const url_parts &url, bool verify,
                           const std::string &ca_file,
                           const std::string &cert_file,
                           const std::string &key_file) {
    /* The protocol tag is part of the key so a unified client can never reuse
     * an HTTP/1.1 connection after protocol negotiation selected HTTP/2. */
    std::string key = url.tls ? "http1:https://" : "http1:http://";
    key += url.host;
    key += ":";
    key += std::to_string(url.port);
    if (url.tls) {
        key += verify ? "|verify" : "|noverify";
        key += "|";
        key += ca_file;
        key += "|";
        key += cert_file;
        key += "|";
        key += key_file;
    }
    return key;
}

bool parse_url(const std::string &url, url_parts &parts, std::string &error) {
    size_t scheme_length = 0;
    if (url.starts_with("http://")) {
        parts.tls = false;
        parts.port = 80;
        scheme_length = 7;
    } else if (url.starts_with("https://")) {
        parts.tls = true;
        parts.port = 443;
        scheme_length = 8;
    } else {
        error = "only http:// and https:// URLs are supported";
        return false;
    }
    std::string rest = url.substr(scheme_length);
    if (rest.empty()) {
        error = "URL is missing a host";
        return false;
    }

    size_t slash = rest.find('/');
    std::string authority =
        slash == std::string::npos ? rest : rest.substr(0, slash);
    parts.path = slash == std::string::npos ? "/" : rest.substr(slash);
    if (parts.path.empty())
        parts.path = "/";

    if (authority.empty()) {
        error = "URL is missing a host";
        return false;
    }
    if (authority.find('@') != std::string::npos) {
        error = "userinfo in URLs is not supported";
        return false;
    }

    std::string port_text;
    if (authority[0] == '[') {
        size_t close = authority.find(']');
        if (close == std::string::npos) {
            error = "invalid IPv6 host";
            return false;
        }
        parts.host = authority.substr(1, close - 1);
        if (close + 1 < authority.size()) {
            if (authority[close + 1] != ':') {
                error = "invalid URL authority";
                return false;
            }
            port_text = authority.substr(close + 2);
        }
    } else {
        size_t colon = authority.rfind(':');
        if (colon != std::string::npos) {
            if (authority.find(':') != colon) {
                error = "IPv6 hosts must use brackets";
                return false;
            }
            parts.host = authority.substr(0, colon);
            port_text = authority.substr(colon + 1);
        } else {
            parts.host = authority;
        }
    }

    if (parts.host.empty()) {
        error = "URL is missing a host";
        return false;
    }
    if (!port_text.empty()) {
        char *end = NULL;
        errno = 0;
        long value = std::strtol(port_text.c_str(), &end, 10);
        if (errno != 0 || !end || *end != '\0' || value <= 0 ||
            value > 65535) {
            error = "invalid URL port";
            return false;
        }
        parts.port = (int)value;
    }
    return true;
}

void split_request_target(const std::string &target, std::string &path,
                          std::string &query) {
    std::string value = target;
    if (value.starts_with("http://") || value.starts_with("https://")) {
        size_t scheme = value.find("://");
        size_t slash = value.find('/', scheme + 3);
        value = slash == std::string::npos ? "/" : value.substr(slash);
    }
    size_t question = value.find('?');
    if (question == std::string::npos) {
        path = value;
        query.clear();
    } else {
        path = value.substr(0, question);
        query = value.substr(question + 1);
    }
    if (path.empty())
        path = "/";
}

bool same_http_origin(const std::string &left, const std::string &right) {
    url_parts a, b;
    std::string error;
    if (!parse_url(left, a, error) || !parse_url(right, b, error))
        return false;
    return a.tls == b.tls && a.host == b.host && a.port == b.port;
}

std::string resolve_redirect_url(const std::string &base,
                                 const std::string &location) {
    std::string target = location;
    size_t fragment = target.find('#');
    if (fragment != std::string::npos)
        target = target.substr(0, fragment);
    if (target.empty())
        return base;
    if (target.starts_with("http://") || target.starts_with("https://"))
        return target;

    url_parts parts;
    std::string error;
    if (!parse_url(base, parts, error))
        return target;
    std::string scheme = parts.tls ? "https" : "http";
    std::string authority = parts.host;
    bool default_port = (parts.tls && parts.port == 443) ||
                        (!parts.tls && parts.port == 80);
    if (!default_port)
        authority += ":" + std::to_string(parts.port);
    if (target.starts_with("//"))
        return scheme + ":" + target;
    if (target[0] == '/')
        return scheme + "://" + authority + target;
    if (target[0] == '?')
        return scheme + "://" + authority + parts.path + target;

    std::string directory = parts.path;
    size_t slash = directory.rfind('/');
    directory = slash == std::string::npos
                    ? "/"
                    : directory.substr(0, slash + 1);
    std::string path = directory + target;
    std::vector<std::string> segments;
    size_t i = 0;
    while (i <= path.size()) {
        size_t next = path.find('/', i);
        std::string segment =
            path.substr(i, next == std::string::npos ? std::string::npos
                                                     : next - i);
        if (segment == "..") {
            if (!segments.empty())
                segments.pop_back();
        } else if (!segment.empty() && segment != ".") {
            segments.push_back(segment);
        }
        if (next == std::string::npos)
            break;
        i = next + 1;
    }
    std::string normalized = "/";
    for (size_t j = 0; j < segments.size(); ++j) {
        if (j > 0)
            normalized += "/";
        normalized += segments[j];
    }
    if (!segments.empty() && !path.empty() && path.back() == '/')
        normalized += "/";
    return scheme + "://" + authority + normalized;
}

} // namespace http_internal
} // namespace ski

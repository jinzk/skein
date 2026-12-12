#ifndef SKI_HTTP1_SERVER_IO_H
#define SKI_HTTP1_SERVER_IO_H

#include "tls_server_options.h"
#include "valuetype.h"

#include <vector>

namespace ski {
namespace http_internal {

value_t *http_listen(const std::vector<value_t *> &args);
value_t *http_listen_tls(const std::vector<value_t *> &args);
value_t *http_accept(const std::vector<value_t *> &args);
value_t *http_accept_async(const std::vector<value_t *> &args);
value_t *http_respond(const std::vector<value_t *> &args);
value_t *http_respond_async(const std::vector<value_t *> &args);

bool parse_tls_certs(
    value_t *dict, const char *who,
    std::vector<ski_tls_server_options::sni_cert> &out);
#ifdef SKI_ENABLE_TLS
value_t *build_server_tls_options(value_t *server);
#endif
value_t *tls_certs_value(
    const std::vector<ski_tls_server_options::sni_cert> &certs);

} // namespace http_internal
} // namespace ski

#endif

#ifndef SKI_HTTP1_SERVER_HOST_H
#define SKI_HTTP1_SERVER_HOST_H

#include "http_server_internal.h"
#include "tls_server_options.h"

#include <functional>
#include <string>
#include <vector>

namespace ski {
namespace http_internal {

using http_connection_fn = std::function<void(
    value_t *, value_t *, http_server_state *)>;

struct http_protocol_config {
    std::vector<std::string> alpn;
    http_connection_fn connection;
};

bool http_force_stopping(const http_server_state *state);
void http_close_tracked_connections(
    const std::shared_ptr<http_server_state> &state);
task_ptr start_http_server(
    value_t *socket, value_t *handler,
    std::shared_ptr<http_server_state> state, const std::string &cert_file,
    const std::string &key_file, const std::string &client_ca_file = {},
    const std::string &client_auth = {},
    const std::vector<std::string> &alpn = {},
    const std::vector<ski_tls_server_options::sni_cert> &sni_certs = {},
    const http_connection_fn &connection_fn = {});
std::string read_protocol_option(value_t *options, value_t *server,
                                 const std::string &fallback);
http_protocol_config make_http_protocol_config(
    http_server_state *state, bool tls);

} // namespace http_internal
} // namespace ski

#endif

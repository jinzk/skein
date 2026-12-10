#ifndef SKI_LSP_SERVER_H
#define SKI_LSP_SERVER_H

#include <cstdio>
#include <string>
#include <vector>

#include "typecheck.h"

namespace ski {
namespace lsp {

struct lsp_options {
    std::vector<std::string> package_dirs;
    std::string encoding;
    ski::typecheck::Mode typecheck_mode = ski::typecheck::Mode::Warn;
};

int run_lsp_server(const lsp_options &options, FILE *input, FILE *output);

} // namespace lsp
} // namespace ski

#endif

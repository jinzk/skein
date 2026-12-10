#include "runtime_context.h"

namespace {
thread_local ski_context *current_context = nullptr;
}

ski_context *ski_context_current() {
    return current_context;
}

void ski_context_set(ski_context *ctx) {
    current_context = ctx;
}

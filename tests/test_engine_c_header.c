/* Compile-only guard: the embedding header must stay valid C. */
#include "ski_engine.h"

int ski_engine_header_compile_check(void) {
    ski_engine_config config;
    ski_engine_config_init(&config);
    return config.size == sizeof(config) ? 0 : 1;
}

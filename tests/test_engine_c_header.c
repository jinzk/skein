/* Compile-only guard: the embedding header must stay valid C. */
#include "skein_engine.h"

int skein_engine_header_compile_check(void) {
    skein_engine_config config;
    skein_engine_config_init(&config);
    return config.size == sizeof(config) ? 0 : 1;
}

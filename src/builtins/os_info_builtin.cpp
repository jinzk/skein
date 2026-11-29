#include "os_info_builtin.h"

#include "platform.h"
#include "valuetype.h"

#include <uv.h>

#include <string>
#include <utility>

std::string os_platform_name() {
#if defined(_WIN32)
    return "windows";
#elif defined(__linux__)
    return "linux";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__FreeBSD__)
    return "freebsd";
#elif defined(__DragonFly__)
    return "dragonfly";
#elif defined(__sun)
    return "solaris";
#elif defined(_AIX)
    return "aix";
#else
    return "unix";
#endif
}

struct value_t *os_info_value() {
    std::string release;
    std::string version;
    std::string arch;

    uv_utsname_t info;
    if (uv_os_uname(&info) == 0) {
        release = info.release;
        version = info.version;
        arch = info.machine;
    }

    struct dict_value_t *result = newdictval();
    result->payload->items.push_back(std::make_pair(
        newstrval("name"), newstrval(os_platform_name().c_str())));
    result->payload->items.push_back(std::make_pair(
        newstrval("version"), newstrval(version.c_str())));
    result->payload->items.push_back(std::make_pair(
        newstrval("release"), newstrval(release.c_str())));
    result->payload->items.push_back(std::make_pair(
        newstrval("arch"), newstrval(arch.c_str())));
    result->payload->items.push_back(std::make_pair(
        newstrval("reuse_port"), newboolval(SKEIN_HAS_REUSE_PORT != 0)));
    return (struct value_t *)result;
}

#ifndef SKEIN_OS_INFO_BUILTIN_H
#define SKEIN_OS_INFO_BUILTIN_H

#include <string>

struct value_t;

/* Stable platform name shared by std.sys.os_info() and std.http. */
std::string os_platform_name();

/* Build the dict returned by std.sys.os_info(). */
struct value_t *os_info_value();

#endif

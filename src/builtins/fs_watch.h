#ifndef SKEIN_FS_WATCH_H
#define SKEIN_FS_WATCH_H

#include <vector>

struct value_t;

/* Entry point for the std.fs.watch builtin.  Watcher methods are native
 * fields on the returned userdata, so no extra builtin IDs are needed. */
struct value_t *call_fs_watch_builtin(
    int functype, const std::vector<struct value_t *> &args);

#endif

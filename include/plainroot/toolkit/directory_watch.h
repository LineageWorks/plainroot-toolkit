/**
 * @file
 * @brief Directory change watches for Toolkit applications.
 */

#ifndef PLAINROOT_TOOLKIT_DIRECTORY_WATCH_H
#define PLAINROOT_TOOLKIT_DIRECTORY_WATCH_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct plainroot_toolkit_directory_watch plainroot_toolkit_directory_watch;
/** Batches best-effort Core watcher hints on the creating thread's GLib main
 * context. Rescan the directory when notified. If unavailable is set, the
 * root watch has ended. Destroy on the creating thread, including from the
 * callback. A NULL return means watching could not be established. */
typedef void (*plainroot_toolkit_directory_changed_fn)(void *user_data, int unavailable);

PLAINROOT_TOOLKIT_API plainroot_toolkit_directory_watch *
plainroot_toolkit_directory_watch_create_v1(const char *native_path,
    plainroot_toolkit_directory_changed_fn callback, void *user_data);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_directory_watch_destroy_v1(
    plainroot_toolkit_directory_watch *watch);

#ifdef __cplusplus
}
#endif
#endif

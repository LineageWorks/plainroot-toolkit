/**
 * @file
 * @brief Shared bookmark persistence for Toolkit file browsers.
 */

#ifndef PLAINROOT_TOOLKIT_FILE_BOOKMARKS_H
#define PLAINROOT_TOOLKIT_FILE_BOOKMARKS_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Strings are borrowed for the duration of the call. The original URI and
 * optional label are UTF-8. An absent label is empty. native_path is NULL for
 * non-local entries and otherwise holds an absolute path in native bytes. */
typedef void (*plainroot_toolkit_file_bookmark_fn_v1)(void *user_data,
    const char *uri, const char *label, const char *native_path);

/** Visit entries in the user's gtk-3.0/bookmarks file in file order. The read
 * is synchronous and bounded to 1 MiB. A missing file succeeds without visits.
 * Non-local entries retain their original URI so editors can preserve them. */
PLAINROOT_TOOLKIT_API int plainroot_toolkit_visit_gtk_bookmarks_v1(
    plainroot_toolkit_file_bookmark_fn_v1 visit, void *user_data);

#ifdef __cplusplus
}
#endif
#endif

/**
 * @file
 * @brief Asynchronous local file previews composed into a Toolkit widget tree.
 *
 * Create a preview in the UI context, attach its widget, and request a file.
 * Use the caller-thread dispatch path to apply asynchronous results.
 */

#ifndef PLAINROOT_TOOLKIT_FILE_PREVIEW_H
#define PLAINROOT_TOOLKIT_FILE_PREVIEW_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct plainroot_toolkit_file_preview plainroot_toolkit_file_preview;

/** UI-thread API. Labels are copied, localized UTF-8 strings. Attach the
 * borrowed widget to the application's tree. Destroy the handle before its
 * context, containing widget or associated window is destroyed. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_file_preview *
plainroot_toolkit_file_preview_create_v1(plainroot_ui_context *context,
    const char *accessible_name, const char *loading_label,
    const char *unavailable_label, const char *truncated_label,
    const char *empty_label);
PLAINROOT_TOOLKIT_API plainroot_ui_widget *plainroot_toolkit_file_preview_widget_v1(
    plainroot_toolkit_file_preview *preview);
/** Set again from the window's ready callback to upload any waiting image.
 * Pass NULL before detaching a live window. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_preview_set_window_v1(
    plainroot_toolkit_file_preview *preview, plainroot_toolkit_window *window);
/** The native filename is copied. NULL clears the preview. At most one load
 * per pane is active. Only the most recent selection may be displayed.
 * Completions are delivered through the creating thread's GLib main context. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_preview_select_v1(
    plainroot_toolkit_file_preview *preview, const char *native_path);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_preview_destroy_v1(
    plainroot_toolkit_file_preview *preview);

#ifdef __cplusplus
}
#endif

#endif

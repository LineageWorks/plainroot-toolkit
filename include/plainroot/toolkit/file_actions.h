/**
 * @file
 * @brief Asynchronous filesystem actions and their application-facing feedback.
 *
 * The consumer supplies translated labels, handles Open, and refreshes the
 * file listing after an action that changes it. File operations run
 * asynchronously.
 */

#ifndef PLAINROOT_TOOLKIT_FILE_ACTIONS_H
#define PLAINROOT_TOOLKIT_FILE_ACTIONS_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct plainroot_toolkit_file_actions plainroot_toolkit_file_actions;
typedef struct plainroot_toolkit_file_action_labels_v1 {
  size_t struct_size;
  const char *open, *open_with, *copy, *paste, *remove, *properties;
  const char *no_apps, *no_files, *type, *size, *modified, *location, *close;
  const char *owner, *permissions; /**< Optional property labels. */
  const char *permanent_delete_prompt, *cancel; /**< Optional Trash fallback. */
  const char *choose_default; /**< Optional action to persist a MIME association. */
  const char *cut, *rename; /**< Optional consumer-owned operations. */
} plainroot_toolkit_file_action_labels_v1;
typedef enum plainroot_toolkit_file_action_event_v1 {
  PLAINROOT_TOOLKIT_FILE_ACTION_OPEN = 1,
  PLAINROOT_TOOLKIT_FILE_ACTION_CHANGED,
  PLAINROOT_TOOLKIT_FILE_ACTION_ERROR,
  PLAINROOT_TOOLKIT_FILE_ACTION_REDRAW,
  PLAINROOT_TOOLKIT_FILE_ACTION_CUT,
  PLAINROOT_TOOLKIT_FILE_ACTION_RENAME
} plainroot_toolkit_file_action_event_v1;
typedef void (*plainroot_toolkit_file_action_fn)(void *user_data, uint32_t event,
                                                 const char *path, const char *message);
/** UI-thread calls. Labels and paths are copied. Callback strings are borrowed
 * for the call. OPEN identifies the selected entry. CHANGED identifies the
 * affected directory. The application implements its own open semantics.
 * A null application disables clipboard actions. Destroy before the UI context. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_file_actions *plainroot_toolkit_file_actions_create_v1(
    plainroot_ui_context *context, plainroot_toolkit_application *application,
    const plainroot_toolkit_file_action_labels_v1 *labels,
    plainroot_toolkit_file_action_fn callback, void *user_data);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_set_window_v1(
    plainroot_toolkit_file_actions *actions, plainroot_toolkit_window *window, uint32_t text_direction);
/** Pass NULL as path for a background menu. Close before rebuilding anchors. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_show_v1(
    plainroot_toolkit_file_actions *actions, plainroot_ui_widget *anchor,
    const char *native_path, const char *current_directory);
/** A consumer with a pending Cut can handle a matching clipboard payload.
 * Return 1 to handle the transfer, 0 to continue with ordinary file copying. */
typedef int (*plainroot_toolkit_file_paste_fn)(void *user, const char *directory, const char *uri_list);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_set_paste_handler_v1(
    plainroot_toolkit_file_actions *actions, plainroot_toolkit_file_paste_fn handler);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_paste_v1(
    plainroot_toolkit_file_actions *actions, const char *directory);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_properties_v1(
    plainroot_toolkit_file_actions *actions, const char *native_path);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_close_v1(plainroot_toolkit_file_actions *actions);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_file_actions_destroy_v1(plainroot_toolkit_file_actions *actions);

#ifdef __cplusplus
}
#endif
#endif

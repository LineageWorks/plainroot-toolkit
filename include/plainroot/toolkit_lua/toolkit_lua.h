#ifndef PLAINROOT_TOOLKIT_LUA_TOOLKIT_LUA_H
#define PLAINROOT_TOOLKIT_LUA_TOOLKIT_LUA_H

#include <plainroot/ui/widgets.h>

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_TOOLKIT_LUA_BUILD
#    define PLAINROOT_TOOLKIT_LUA_API __declspec(dllexport)
#  else
#    define PLAINROOT_TOOLKIT_LUA_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_TOOLKIT_LUA_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_TOOLKIT_LUA_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_TOOLKIT_LUA_ABI_VERSION 1u

typedef struct plainroot_toolkit_lua_view plainroot_toolkit_lua_view;

typedef enum plainroot_toolkit_lua_result_v1 {
  PLAINROOT_TOOLKIT_LUA_RESULT_OK = 0,
  PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR = 2,
  PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT = 3,
  PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR = 4,
  PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY = 5,
} plainroot_toolkit_lua_result_v1;

/* Called synchronously while a view is being created. Return UTF-8 whose bytes
 * remain readable until the adapter copies them immediately after this
 * callback returns. Returning NULL uses the source message. */
typedef const char *(*plainroot_toolkit_lua_translate_fn)(
    void *user_data, const char *message_utf8, uint32_t message_length,
    const char *context_utf8, uint32_t context_length,
    uint32_t *translated_length);

/* Invoked on the UI thread when a scripted button is activated. Do not throw
 * exceptions across this C callback boundary. */
typedef void (*plainroot_toolkit_lua_action_fn)(
    void *user_data, const char *action_id_utf8, uint32_t action_id_length);

typedef struct plainroot_toolkit_lua_view_options_v1 {
  uint32_t struct_size;
  uint32_t maximum_nodes; /* Zero selects 1024; hard maximum is 4096. */
  uint32_t maximum_depth; /* Zero selects 24; hard maximum is 32. */
  plainroot_toolkit_lua_translate_fn translate;
  plainroot_toolkit_lua_action_fn action;
  void *user_data; /* Borrowed until the view and its widget subtree are destroyed. */
} plainroot_toolkit_lua_view_options_v1;

PLAINROOT_TOOLKIT_LUA_API uint32_t plainroot_toolkit_lua_abi_version(void);

/* Loads a trusted, data-only Lua view document, validates its complete tree,
 * creates the corresponding public plainroot-ui widgets, and attaches the
 * root to parent. The file returns:
 *
 *   { api_version = 1, root = { type = "column", children = { ... } } }
 *
 * Supported nodes are column, row, padding, label, and button. Buttons name a
 * host action with `action = "stable.action.id"`; Lua functions are not
 * retained or called by this first view format. Text may be a UTF-8 string or
 * { message = "...", context = "..." } for host localization. CSS classes
 * are passed to plainroot-ui's stylesheet system.
 *
 * The loader uses plainroot-config's bounded Lua 5.4 data loader. It does not
 * expose file, process, module, debug, or native UI APIs to the document.
 * Documents should still be treated as trusted application content; this is
 * not process isolation for hostile scripts.
 *
 * The context and parent remain caller-owned. The returned view owns the
 * attached widget subtree and action callback records. Destroy it on the UI
 * thread after event dispatch has stopped and before destroying the context.
 * Do not detach or destroy its root directly. The host action user_data must
 * remain valid for the view's lifetime. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **view, char *error_buffer,
    size_t error_buffer_size);

/* Borrowed until view destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_root_v1(
    const plainroot_toolkit_lua_view *view);

/* Detaches and destroys the view's widget subtree, then releases callback
 * records. Call after the window has stopped dispatching UI events. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_destroy_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

#ifdef __cplusplus
}
#endif

#endif

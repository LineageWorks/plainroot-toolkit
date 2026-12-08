/**
 * @file
 * @brief Binding Canvas Lua programs to Toolkit custom widgets.
 */

#ifndef PLAINROOT_TOOLKIT_LUA_CANVAS_VIEW_H
#define PLAINROOT_TOOLKIT_LUA_CANVAS_VIEW_H

#include <plainroot/canvas_lua/canvas.h>
#include <plainroot/ui/widgets.h>

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#ifdef PLAINROOT_TOOLKIT_LUA_CANVAS_BUILD
#define PLAINROOT_TOOLKIT_LUA_CANVAS_API __declspec(dllexport)
#else
#define PLAINROOT_TOOLKIT_LUA_CANVAS_API __declspec(dllimport)
#endif
#elif defined __GNUC__
#define PLAINROOT_TOOLKIT_LUA_CANVAS_API __attribute__((visibility("default")))
#else
#define PLAINROOT_TOOLKIT_LUA_CANVAS_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_TOOLKIT_LUA_CANVAS_ABI_VERSION 1u

typedef struct plainroot_toolkit_lua_canvas_view
    plainroot_toolkit_lua_canvas_view;

typedef enum plainroot_toolkit_lua_canvas_result_v1 {
  PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK = 0,
  PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR = 2,
  PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_RENDER_ERROR = 3,
  PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY = 4,
} plainroot_toolkit_lua_canvas_result_v1;

/** Called synchronously from the UI render callback. The context is initialized
 * with widget-local bounds, the UI theme, and monotonic time. A provider may
 * set area.scale, delta_seconds, frame_index, data, data_count, text_layouts,
 * text_layout_count, images, and image_count. The context struct_size includes
 * the resource tail. Value trees, resource arrays, and their names are borrowed
 * until this callback returns. Emitted text commands retain immutable layouts;
 * the image owner must keep each image ID alive until submitted frames no longer
 * reference it. Return nonzero to render the frame. Do not mutate the UI tree
 * or retain the context. */
typedef int (*plainroot_toolkit_lua_canvas_frame_fn)(
    void *user_data, const plainroot_ui_rect_v1 *bounds,
    const plainroot_ui_theme_v1 *theme,
    plainroot_canvas_lua_context_v1 *context);

PLAINROOT_TOOLKIT_LUA_CANVAS_API uint32_t
plainroot_toolkit_lua_canvas_abi_version(void);

/** Creates and loads a Canvas view. If options is null, Canvas defaults apply.
 * The frame callback and its user_data remain caller-owned. All view operations
 * and UI render callbacks must run on the UI thread. */
PLAINROOT_TOOLKIT_LUA_CANVAS_API plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_create_v1(
    const char *source_path_utf8,
    const plainroot_canvas_lua_options_v1 *options,
    plainroot_toolkit_lua_canvas_frame_fn frame_callback, void *user_data,
    plainroot_toolkit_lua_canvas_view **view, char *error_buffer,
    size_t error_buffer_size);

PLAINROOT_TOOLKIT_LUA_CANVAS_API void plainroot_toolkit_lua_canvas_view_destroy(
    plainroot_toolkit_lua_canvas_view *view);

/** Transactionally loads a source. On failure the current script remains
 * active. Call after any in-progress UI emission has returned. */
PLAINROOT_TOOLKIT_LUA_CANVAS_API plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_load_v1(
    plainroot_toolkit_lua_canvas_view *view, const char *source_path_utf8,
    char *error_buffer, size_t error_buffer_size);

/** Returns the active script's requested bar count, or zero for static views. */
PLAINROOT_TOOLKIT_LUA_CANVAS_API plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_get_bar_count_v1(
    const plainroot_toolkit_lua_canvas_view *view, uint32_t *bar_count);

/** Pass this callback and the view as user_data to
 * plainroot_ui_widget_set_render_callback_v1(). The UI owns a temporary command
 * list, clips it to the widget and ancestors, then copies its commands. Keep
 * the view alive until widget emission has stopped or clear the callback first.
 * For scripts using ctx.time to animate, call
 * plainroot_toolkit_window_set_animation_active_v1() while the view is visible
 * and animated, then disable it while the view is hidden or static. */
PLAINROOT_TOOLKIT_LUA_CANVAS_API int
plainroot_toolkit_lua_canvas_view_render_callback_v1(
    void *user_data, const plainroot_ui_rect_v1 *bounds,
    const plainroot_ui_theme_v1 *theme,
    plainroot_render_command_list_v2 *commands);

/** Copies the latest load/render diagnostic into the caller's buffer. */
PLAINROOT_TOOLKIT_LUA_CANVAS_API plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_get_error_v1(
    const plainroot_toolkit_lua_canvas_view *view, char *error_buffer,
    size_t error_buffer_size);

#ifdef __cplusplus
}
#endif

#endif

/**
 * @file
 * @brief Toolkit graph widgets and their theme and input integration.
 */

#ifndef PLAINROOT_TOOLKIT_GRAPH_GRAPH_VIEW_H
#define PLAINROOT_TOOLKIT_GRAPH_GRAPH_VIEW_H

#include <plainroot/graph_lua/graph_lua.h>
#include <plainroot/render/text.h>
#include <plainroot/ui/widgets.h>

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_TOOLKIT_GRAPH_VIEW_BUILD
#    define PLAINROOT_TOOLKIT_GRAPH_VIEW_API __declspec(dllexport)
#  else
#    define PLAINROOT_TOOLKIT_GRAPH_VIEW_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_TOOLKIT_GRAPH_VIEW_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_TOOLKIT_GRAPH_VIEW_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_TOOLKIT_GRAPH_VIEW_ABI_VERSION 1u

typedef struct plainroot_toolkit_graph_view plainroot_toolkit_graph_view;

typedef enum plainroot_toolkit_graph_view_result_v1 {
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK = 0,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UNSUPPORTED_CHART = 2,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UI_ERROR = 3,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OUT_OF_MEMORY = 4,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INTERNAL_ERROR = 5,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_NOT_FOUND = 6,
} plainroot_toolkit_graph_view_result_v1;

typedef enum plainroot_toolkit_graph_view_axis_v1 {
  PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_X = 0,
  PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_Y = 1,
} plainroot_toolkit_graph_view_axis_v1;

/** Returns nonzero after writing one UTF-8 tick label. The text is copied before
 * this callback returns. Returning zero uses a locale-neutral numeric label. */
typedef int (*plainroot_toolkit_graph_view_format_tick_fn)(
    void *user_data, uint32_t axis, double value, char *output,
    size_t output_capacity, size_t *output_length);

/** Runs on the UI thread after pointer or keyboard selection. `layer_id_utf8`
 * and its bytes are borrowed only for this callback. */
typedef void (*plainroot_toolkit_graph_view_selection_fn)(
    void *user_data, const char *layer_id_utf8, size_t layer_id_length,
    uint64_t datum_id, double x, double y);

/** Writes localized, current selection instructions or a selection summary for
 * accessibility APIs. Return zero to keep the original accessible
 * description. */
typedef int (*plainroot_toolkit_graph_view_summary_fn)(
    void *user_data, const char *layer_id_utf8, size_t layer_id_length,
    uint64_t datum_id, double x, double y, char *output,
    size_t output_capacity, size_t *output_length);

typedef struct plainroot_toolkit_graph_view_options_v1 {
  uint32_t struct_size;
  /** Borrowed. The graph document and its source samples must outlive the view.
   * Document access and view operations must use the document's owner thread. */
  plainroot_graph_lua_document *document;
  /** Optional borrowed text context; required only for visible axis labels. */
  plainroot_render_text_context *text_context;
  const char *accessible_name_utf8;
  size_t accessible_name_length;
  const char *accessible_description_utf8;
  size_t accessible_description_length;
  const char *language_utf8;
  uint32_t text_direction; /**< PLAINROOT_UI_TEXT_LTR or _RTL. */
  float minimum_width;
  float minimum_height;
  plainroot_toolkit_graph_view_format_tick_fn format_tick;
  plainroot_toolkit_graph_view_selection_fn selection_changed;
  plainroot_toolkit_graph_view_summary_fn selection_summary;
  void *user_data; /**< Borrowed for the view lifetime. */
} plainroot_toolkit_graph_view_options_v1;

typedef struct plainroot_toolkit_graph_view_selection_v1 {
  uint32_t struct_size;
  const char *layer_id_utf8; /**< Borrowed until the next refresh or destroy. */
  size_t layer_id_length;
  uint64_t datum_id;
  double x;
  double y;
} plainroot_toolkit_graph_view_selection_v1;

PLAINROOT_TOOLKIT_GRAPH_VIEW_API uint32_t
plainroot_toolkit_graph_view_abi_version(void);

/** Creates a focusable graph widget for Cartesian documents or a single-layer
 * polar PIE document. Polar slices use the Material primary, secondary,
 * tertiary, and primary-container color roles in sample order. Pointer and
 * arrow-key selection work for both chart types. The view owns its widget and
 * callbacks; add the borrowed widget to the UI tree, then destroy the view
 * before destroying the UI context. The graph document and text context remain
 * caller-owned. */
PLAINROOT_TOOLKIT_GRAPH_VIEW_API plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_graph_view_options_v1 *options,
    plainroot_toolkit_graph_view **view, char *error_buffer,
    size_t error_buffer_size);

PLAINROOT_TOOLKIT_GRAPH_VIEW_API plainroot_ui_widget *
plainroot_toolkit_graph_view_get_widget_v1(
    const plainroot_toolkit_graph_view *view);

/** Call after dispatching/reloading the graph document or replacing its source
 * samples. It reconciles the selected datum and accessibility summary. Request
 * a Toolkit window redraw after refresh. */
PLAINROOT_TOOLKIT_GRAPH_VIEW_API plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_refresh_v1(
    plainroot_toolkit_graph_view *view, char *error_buffer,
    size_t error_buffer_size);

PLAINROOT_TOOLKIT_GRAPH_VIEW_API plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_get_selection_v1(
    const plainroot_toolkit_graph_view *view,
    plainroot_toolkit_graph_view_selection_v1 *selection);

/** Clears callbacks and destroys the owned widget subtree. Call on the UI
 * thread after event dispatch has stopped and before context destruction. */
PLAINROOT_TOOLKIT_GRAPH_VIEW_API void
plainroot_toolkit_graph_view_destroy_v1(
    plainroot_toolkit_graph_view *view);

#ifdef __cplusplus
}
#endif

#endif

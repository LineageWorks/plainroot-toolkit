#ifndef LATTICE_TOOLKIT_TOOLKIT_H
#define LATTICE_TOOLKIT_TOOLKIT_H

#include <lattice/ui/widgets.h>

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef LATTICE_TOOLKIT_BUILD
#    define LATTICE_TOOLKIT_API __declspec(dllexport)
#  else
#    define LATTICE_TOOLKIT_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define LATTICE_TOOLKIT_API __attribute__((visibility("default")))
#else
#  define LATTICE_TOOLKIT_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define LATTICE_TOOLKIT_ABI_VERSION 1u

typedef struct lattice_toolkit_application lattice_toolkit_application;
typedef struct lattice_toolkit_window lattice_toolkit_window;

/* Tightly packed or row-strided straight-alpha RGBA8 pixels. The toolkit
 * copies pixel data synchronously when the image is created or updated. */
typedef struct lattice_toolkit_image_data_v1 {
  uint32_t struct_size;
  uint32_t width;
  uint32_t height;
  size_t row_stride;
  const uint8_t *rgba;
  size_t byte_count;
} lattice_toolkit_image_data_v1;

typedef enum lattice_toolkit_result_v1 {
  LATTICE_TOOLKIT_RESULT_OK = 0,
  LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT = 1,
  LATTICE_TOOLKIT_RESULT_BACKEND_ERROR = 2,
  LATTICE_TOOLKIT_RESULT_UI_ERROR = 3,
  LATTICE_TOOLKIT_RESULT_GRAPHICS_ERROR = 4,
  LATTICE_TOOLKIT_RESULT_OUT_OF_MEMORY = 5,
  LATTICE_TOOLKIT_RESULT_INTERNAL_ERROR = 6,
} lattice_toolkit_result_v1;

typedef struct lattice_toolkit_application_options_v1 {
  uint32_t struct_size;
  /* Null selects the display from WAYLAND_DISPLAY and XDG_RUNTIME_DIR. */
  const char *display_name;
} lattice_toolkit_application_options_v1;

typedef struct lattice_toolkit_window_options_v1 {
  uint32_t struct_size;
  const char *title;
  const char *app_id;
  uint32_t initial_width;
  uint32_t initial_height;
  uint32_t minimum_width;
  uint32_t minimum_height;
  lattice_ui_context *ui_context; /* Borrowed; must outlive the window. */
  /* Normalized RGBA values in [0, 1]. Dimensions above use logical units. */
  float clear_color[4];
} lattice_toolkit_window_options_v1;

typedef struct lattice_toolkit_window_state_v1 {
  uint32_t struct_size;
  uint32_t flags;
  uint64_t window_id;
  uint64_t generation;
  /* Configured dimensions are logical units; scale converts to pixels. */
  uint32_t width;
  uint32_t height;
  float scale;
} lattice_toolkit_window_state_v1;

typedef struct lattice_toolkit_output_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  int32_t x;
  int32_t y;
  uint32_t width_logical;
  uint32_t height_logical;
  uint32_t scale;
  char name[128];
  char description[256];
} lattice_toolkit_output_v1;

enum lattice_toolkit_window_state_flags_v1 {
  LATTICE_TOOLKIT_WINDOW_CONFIGURED = 1u << 0,
  LATTICE_TOOLKIT_WINDOW_CLOSE_REQUESTED = 1u << 1,
  LATTICE_TOOLKIT_WINDOW_KEYBOARD_FOCUSED = 1u << 2,
  LATTICE_TOOLKIT_WINDOW_CLOSED = 1u << 3,
};

/* Return nonzero to accept the compositor's close request, or zero to keep
 * the window open. The callback runs synchronously on the application thread. */
typedef int (*lattice_toolkit_window_close_fn)(
    void *user_data, lattice_toolkit_window *window);
/* Called once after the window's renderer is initialized and before its first
 * UI frame is emitted. Runtime images can be created from this callback. */
typedef void (*lattice_toolkit_window_ready_fn)(
    void *user_data, lattice_toolkit_window *window);
/* Posted callbacks execute on the application thread during event dispatch.
 * On successful posting, destroy is called once after callback execution or
 * when the application discards a queued callback during destruction. */
typedef void (*lattice_toolkit_application_task_fn)(void *user_data);
typedef void (*lattice_toolkit_application_task_destroy_fn)(void *user_data);

LATTICE_TOOLKIT_API uint32_t lattice_toolkit_abi_version(void);
/* The application owns the Wayland connection and all windows created from
 * it. Calls other than application_post, callbacks, and event dispatch use
 * the creating thread. */
LATTICE_TOOLKIT_API lattice_toolkit_application *
lattice_toolkit_application_create_v1(
    const lattice_toolkit_application_options_v1 *options,
    char *error_buffer, size_t error_buffer_size);
LATTICE_TOOLKIT_API void lattice_toolkit_application_destroy(
    lattice_toolkit_application *application);
/* Output snapshots are read on the application's owner thread. IDs remain
 * stable for the lifetime of the Wayland connection. */
LATTICE_TOOLKIT_API size_t lattice_toolkit_application_output_count_v1(
    const lattice_toolkit_application *application);
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_application_get_output_v1(
    const lattice_toolkit_application *application, size_t index,
    lattice_toolkit_output_v1 *output);
/* Runs until quit is requested or all windows close. Rendering is compositor
 * paced and only submits frames after UI, size, or scale changes. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_application_run_v1(lattice_toolkit_application *application,
                                   char *error_buffer,
                                   size_t error_buffer_size);
LATTICE_TOOLKIT_API void lattice_toolkit_application_quit(
    lattice_toolkit_application *application);
/* May be called from worker threads. The application must outlive every
 * thread that can post to it. On failure, ownership of user_data stays with
 * the caller. While running, the event loop checks posted work after Wayland
 * dispatch and waits in slices of at most 16 ms when idle. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_application_post_v1(
    lattice_toolkit_application *application,
    lattice_toolkit_application_task_fn callback, void *user_data,
    lattice_toolkit_application_task_destroy_fn destroy);

/* Window creation is asynchronous with respect to compositor configuration;
 * the application event loop initializes it after the first configure. The
 * toolkit borrows ui_context and never exposes native backend handles. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1 lattice_toolkit_window_create_v1(
    lattice_toolkit_application *application,
    const lattice_toolkit_window_options_v1 *options,
    lattice_toolkit_window_close_fn close_requested, void *user_data,
    lattice_toolkit_window **window, char *error_buffer,
    size_t error_buffer_size);
/* Destroy window handles only after application_run returns. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1 lattice_toolkit_window_destroy(
    lattice_toolkit_window *window);
/* Safe from a UI or close callback; backend resources are released after the
 * current event batch finishes. Destroy the closed handle after run returns. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_request_close(lattice_toolkit_window *window);
LATTICE_TOOLKIT_API lattice_toolkit_result_v1 lattice_toolkit_window_get_state(
    const lattice_toolkit_window *window,
    lattice_toolkit_window_state_v1 *state);
/* Register before application_run. The callback runs on the toolkit thread,
 * after the renderer is ready and before the first frame. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_set_ready_callback_v1(
    lattice_toolkit_window *window, lattice_toolkit_window_ready_fn callback,
    void *user_data);
/* Runtime images are scoped to a window's renderer. Image IDs can be passed
 * to lattice_ui_image_create_v1; file decoding is the caller's responsibility. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_create_image_v1(
    lattice_toolkit_window *window, const lattice_toolkit_image_data_v1 *image,
    lattice_render_image_id *image_id, char *error_buffer,
    size_t error_buffer_size);
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_update_image_v1(
    lattice_toolkit_window *window, lattice_render_image_id image_id,
    const lattice_toolkit_image_data_v1 *image, char *error_buffer,
    size_t error_buffer_size);
/* Destruction fails while a submitted target frame still references the ID. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_destroy_image_v1(
    lattice_toolkit_window *window, lattice_render_image_id image_id,
    char *error_buffer, size_t error_buffer_size);
/* Call after changing UI state outside a toolkit-dispatched input callback. */
LATTICE_TOOLKIT_API lattice_toolkit_result_v1
lattice_toolkit_window_request_redraw(lattice_toolkit_window *window);

#ifdef __cplusplus
}
#endif

#endif

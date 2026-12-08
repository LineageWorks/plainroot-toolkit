/**
 * @file
 * @brief Application and window lifecycle, surface presentation, dialogs, tray items, and shortcut routing.
 *
 * Create the application and its windows on the UI thread. A window borrows
 * its UI context for the window lifetime. Use application posting to deliver
 * worker results to that thread. Destroy windows after the application loop
 * returns.
 */

#ifndef PLAINROOT_TOOLKIT_TOOLKIT_H
#define PLAINROOT_TOOLKIT_TOOLKIT_H

#include <plainroot/ui/widgets.h>
#include <plainroot/ui/motion.h>

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_TOOLKIT_BUILD
#    define PLAINROOT_TOOLKIT_API __declspec(dllexport)
#  else
#    define PLAINROOT_TOOLKIT_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_TOOLKIT_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_TOOLKIT_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_TOOLKIT_ABI_VERSION 1u

typedef struct plainroot_toolkit_application plainroot_toolkit_application;
typedef struct plainroot_toolkit_tray_item plainroot_toolkit_tray_item;
typedef struct plainroot_toolkit_window plainroot_toolkit_window;
typedef struct plainroot_toolkit_font_set plainroot_toolkit_font_set;
typedef struct plainroot_toolkit_app_bar plainroot_toolkit_app_bar;
typedef struct plainroot_toolkit_navigation_host
    plainroot_toolkit_navigation_host;
typedef struct plainroot_state_store plainroot_state_store;

typedef struct plainroot_toolkit_font_resolver_options_v1 {
  uint32_t struct_size;
  const char *family_utf8; /**< Optional; defaults to the system sans family. */
  const char *language; /**< Optional BCP 47 tag used for script fallback order. */
  const char *font_file_utf8; /* Optional explicit face, preferred before
                                 system fonts. */
} plainroot_toolkit_font_resolver_options_v1;

typedef struct plainroot_toolkit_font_face_info_v1 {
  uint32_t struct_size;
  const void *font_data; /**< Borrowed until the font set is destroyed. */
  size_t font_data_size;
  uint32_t face_index;
  const char *family_utf8; /**< Borrowed until the font set is destroyed. */
  const char *style_utf8; /**< Borrowed until the font set is destroyed. */
} plainroot_toolkit_font_face_info_v1;

typedef void (*plainroot_toolkit_shortcut_fn)(
    void *user_data, plainroot_toolkit_application *application,
    plainroot_toolkit_window *window, const char *action_id);
typedef void (*plainroot_toolkit_app_bar_action_fn)(
    void *user_data, plainroot_ui_widget *action);

typedef struct plainroot_toolkit_app_bar_action_v1 {
  uint32_t struct_size;
  uint32_t icon; /**< A plainroot-ui icon identifier. */
  const char *accessible_name_utf8; /**< Required; copied by the app bar. */
  uint32_t accessible_name_length;
  plainroot_toolkit_app_bar_action_fn activated;
  void *user_data; /**< Borrowed for the lifetime of the action widget. */
} plainroot_toolkit_app_bar_action_v1;

/** Runtime action descriptor. IDs are unique, nonzero identities within one
 * app bar, including its leading action; preserve them when updating actions.
 * Labels are copied. Callbacks and user_data remain application-owned. */
typedef struct plainroot_toolkit_app_bar_action_v2 {
  uint32_t struct_size;
  uint32_t action_id;
  uint32_t icon;
  const char *accessible_name_utf8;
  uint32_t accessible_name_length;
  uint32_t enabled;
  plainroot_toolkit_app_bar_action_fn activated;
  void *user_data;
} plainroot_toolkit_app_bar_action_v2;

/** A caller-owned root menu that the navigation host anchors to an app-bar
 * action. The menu and its items remain owned by the UI context. `action_id`
 * must be unique within the navigation host. The menu must be a closed,
 * standalone menu created in the host's UI context. While registered, the
 * host controls its anchor; clear the binding before destroying the menu. */
typedef struct plainroot_toolkit_navigation_menu_v1 {
  uint32_t struct_size;
  uint32_t action_id;
  uint32_t icon;
  const char *accessible_name_utf8;
  uint32_t accessible_name_length;
  uint32_t enabled;
  plainroot_ui_widget *menu; /**< Borrowed; must outlive the binding. */
} plainroot_toolkit_navigation_menu_v1;

typedef struct plainroot_toolkit_app_bar_options_v1 {
  uint32_t struct_size;
  const char *title_utf8; /**< Required; copied by the app bar. */
  uint32_t title_length;
  const plainroot_toolkit_app_bar_action_v1 *actions;
  uint32_t action_count; /**< Toolkit policy: up to two trailing actions. */
} plainroot_toolkit_app_bar_options_v1;

typedef struct plainroot_toolkit_app_bar_options_v2 {
  uint32_t struct_size;
  plainroot_toolkit_app_bar_options_v1 base;
  const char *wordmark_utf8;
  uint32_t wordmark_length;
  const char *subtitle_utf8;
  uint32_t subtitle_length;
  plainroot_ui_widget *primary_controls;
  plainroot_ui_widget *toolbar;
} plainroot_toolkit_app_bar_options_v2;

typedef struct plainroot_toolkit_navigation_host_options_v1 {
  uint32_t struct_size;
  const char *application_title_utf8;
  uint32_t application_title_length;
} plainroot_toolkit_navigation_host_options_v1;

typedef enum plainroot_toolkit_navigation_presentation_v1 {
  PLAINROOT_TOOLKIT_NAVIGATION_DRAWER = 1,
  PLAINROOT_TOOLKIT_NAVIGATION_RAIL = 2,
  PLAINROOT_TOOLKIT_NAVIGATION_MODAL = 3,
} plainroot_toolkit_navigation_presentation_v1;

typedef enum plainroot_toolkit_navigation_intent_v1 {
  PLAINROOT_TOOLKIT_NAVIGATION_INTENT_STANDARD = 0,
  PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD = 1,
  PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD = 2,
} plainroot_toolkit_navigation_intent_v1;

/** Opt-in adaptive navigation. Labels are required, localized, and copied. */
typedef struct plainroot_toolkit_navigation_adaptive_options_v1 {
  uint32_t struct_size;
  const char *open_navigation_utf8;
  uint32_t open_navigation_length;
  const char *close_navigation_utf8;
  uint32_t close_navigation_length;
} plainroot_toolkit_navigation_adaptive_options_v1;

/** Tightly packed or row-strided straight-alpha RGBA8 pixels. The toolkit
 * copies pixel data synchronously when the image is created or updated. */
typedef struct plainroot_toolkit_image_data_v1 {
  uint32_t struct_size;
  uint32_t width;
  uint32_t height;
  size_t row_stride;
  const uint8_t *rgba;
  size_t byte_count;
} plainroot_toolkit_image_data_v1;

/* Limits applied when About metadata is registered. Credit entries are
 * copied, and optional logo pixels are copied and normalized to packed RGBA8. */
#define PLAINROOT_TOOLKIT_ABOUT_MAX_APPLICATION_NAME_BYTES 256u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_VERSION_BYTES 128u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_COPYRIGHT_BYTES 512u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_SUMMARY_BYTES 2048u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_CREDITS 32u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_ROLE_BYTES 128u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_NAME_BYTES 256u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_TOTAL_TEXT_BYTES 16384u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_LOGO_DIMENSION 2048u
#define PLAINROOT_TOOLKIT_ABOUT_MAX_LOGO_BYTES (16u * 1024u * 1024u)

typedef struct plainroot_toolkit_about_credit_v1 {
  uint32_t struct_size;
  const char *role_utf8; /**< Required, copied. */
  uint32_t role_length;
  const char *name_utf8; /**< Required, copied. */
  uint32_t name_length;
} plainroot_toolkit_about_credit_v1;

typedef struct plainroot_toolkit_about_info_v1 {
  uint32_t struct_size;
  const char *application_name_utf8; /**< Required, copied. */
  uint32_t application_name_length;
  const char *version_utf8; /**< Required, copied. */
  uint32_t version_length;
  const char *copyright_utf8; /**< Optional, copied. */
  uint32_t copyright_length;
  const char *summary_utf8; /**< Optional, copied. */
  uint32_t summary_length;
  const plainroot_toolkit_image_data_v1 *logo_rgba8; /**< Optional, copied. */
  const plainroot_toolkit_about_credit_v1 *credits; /**< Optional, copied. */
  uint32_t credit_count;
} plainroot_toolkit_about_info_v1;

typedef enum plainroot_toolkit_result_v1 {
  PLAINROOT_TOOLKIT_RESULT_OK = 0,
  PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR = 2,
  PLAINROOT_TOOLKIT_RESULT_UI_ERROR = 3,
  PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR = 4,
  PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY = 5,
  PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR = 6,
  PLAINROOT_TOOLKIT_RESULT_SHORTCUT_CONFLICT = 7,
  PLAINROOT_TOOLKIT_RESULT_BUFFER_TOO_SMALL = 8,
  /** Vulkan reported VK_ERROR_DEVICE_LOST; recreate the renderer/window. */
  PLAINROOT_TOOLKIT_RESULT_DEVICE_LOST = 9,
  PLAINROOT_TOOLKIT_RESULT_STATE_ERROR = 10,
  PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD = 11,
} plainroot_toolkit_result_v1;

typedef void (*plainroot_toolkit_dialog_action_fn)(
    void *user_data, plainroot_toolkit_window *window);
typedef enum plainroot_toolkit_dialog_dismiss_reason_v1 {
  PLAINROOT_TOOLKIT_DIALOG_DISMISS_PROGRAMMATIC = 1,
  PLAINROOT_TOOLKIT_DIALOG_DISMISS_ESCAPE = 2,
  PLAINROOT_TOOLKIT_DIALOG_DISMISS_BACKDROP = 3,
} plainroot_toolkit_dialog_dismiss_reason_v1;
typedef void (*plainroot_toolkit_dialog_dismissed_fn)(
    void *user_data, plainroot_toolkit_window *window,
    plainroot_toolkit_dialog_dismiss_reason_v1 reason);

typedef enum plainroot_toolkit_file_chooser_mode_v1 {
  PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES = 1,
  PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER = 2,
  PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE = 3,
  /** Requested through show_save_files_v1, not the v1 options structure. */
  PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES = 4,
} plainroot_toolkit_file_chooser_mode_v1;

typedef enum plainroot_toolkit_file_chooser_result_v1 {
  PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED = 1,
  /** Includes portal interactions dismissed without selecting a file. */
  PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED = 2,
  PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED = 3,
} plainroot_toolkit_file_chooser_result_v1;

typedef struct plainroot_toolkit_file_chooser_filter_v1 {
  uint32_t struct_size;
  const char *name_utf8; /**< Required, copied for the request. */
  uint32_t name_length;
  const char *const *patterns_utf8; /**< Glob patterns such as "*.txt". */
  uint32_t pattern_count;
} plainroot_toolkit_file_chooser_filter_v1;

typedef struct plainroot_toolkit_file_selection_v1 {
  const char *uri_utf8; /**< Borrowed for the completion callback. */
  /** Native local path bytes, NUL terminated; may be null for non-local URIs.
   * Length excludes the NUL and paths need not be valid UTF-8. */
  const char *local_path_bytes;
  uint32_t local_path_length;
} plainroot_toolkit_file_selection_v1;

typedef struct plainroot_toolkit_file_chooser_options_v1 {
  uint32_t struct_size;
  uint32_t mode; /**< plainroot_toolkit_file_chooser_mode_v1. */
  const char *title_utf8; /**< Required and localized by the consumer. */
  uint32_t title_length;
  const char *accept_label_utf8; /**< Optional localized portal action label. */
  uint32_t accept_label_length;
  /** Optional absolute native path bytes used as the initial folder. */
  const char *initial_folder_bytes;
  uint32_t initial_folder_length;
  /** Optional suggested basename for SAVE_FILE. */
  const char *suggested_name_utf8;
  uint32_t suggested_name_length;
  uint32_t allow_multiple; /**< Only valid for OPEN_FILES. */
  const plainroot_toolkit_file_chooser_filter_v1 *filters;
  uint32_t filter_count;
} plainroot_toolkit_file_chooser_options_v1;

#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_SAVE_FILES 256u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_BASENAME_BYTES 255u

/** Native filename bytes for one destination requested by SAVE_FILES. The
 * basename is copied before this API returns, need not be UTF-8, and must not
 * contain NUL or '/'. Dot and dot-dot are rejected. */
typedef struct plainroot_toolkit_file_chooser_basename_v1 {
  uint32_t struct_size;
  const char *bytes;
  uint32_t length;
} plainroot_toolkit_file_chooser_basename_v1;

typedef struct plainroot_toolkit_file_chooser_save_files_options_v1 {
  uint32_t struct_size;
  const char *title_utf8; /**< Required and localized by the consumer. */
  uint32_t title_length;
  const char *accept_label_utf8; /**< Optional localized portal action label. */
  uint32_t accept_label_length;
  /** Optional absolute native path bytes used as the initial folder. */
  const char *initial_folder_bytes;
  uint32_t initial_folder_length;
  const plainroot_toolkit_file_chooser_basename_v1 *files;
  uint32_t file_count; /**< 1..MAX_SAVE_FILES; order is preserved. */
} plainroot_toolkit_file_chooser_save_files_options_v1;

#define PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER UINT32_MAX
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTERS 64u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTER_PATTERNS 256u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_FILTER_PATTERNS 1024u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICES 32u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICE_OPTIONS 128u
#define PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_CHOICE_OPTIONS 256u

typedef enum plainroot_toolkit_file_chooser_pattern_type_v2 {
  PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB = 0,
  PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE = 1,
} plainroot_toolkit_file_chooser_pattern_type_v2;

typedef struct plainroot_toolkit_file_chooser_filter_pattern_v2 {
  uint32_t struct_size;
  uint32_t type; /**< plainroot_toolkit_file_chooser_pattern_type_v2. */
  const char *value_utf8;
  uint32_t value_length;
} plainroot_toolkit_file_chooser_filter_pattern_v2;

typedef struct plainroot_toolkit_file_chooser_filter_v2 {
  uint32_t struct_size;
  const char *name_utf8;
  uint32_t name_length;
  const plainroot_toolkit_file_chooser_filter_pattern_v2 *patterns;
  uint32_t pattern_count;
} plainroot_toolkit_file_chooser_filter_v2;

typedef struct plainroot_toolkit_file_chooser_choice_option_v2 {
  uint32_t struct_size;
  const char *value_utf8;
  uint32_t value_length;
  const char *label_utf8;
  uint32_t label_length;
} plainroot_toolkit_file_chooser_choice_option_v2;

typedef struct plainroot_toolkit_file_chooser_choice_v2 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  const char *label_utf8;
  uint32_t label_length;
  const plainroot_toolkit_file_chooser_choice_option_v2 *options;
  uint32_t option_count; /**< Zero options represents a boolean choice. */
  const char *initial_value_utf8; /**< Optional; empty lets the portal choose. */
  uint32_t initial_value_length;
} plainroot_toolkit_file_chooser_choice_v2;

typedef struct plainroot_toolkit_file_chooser_choice_value_v2 {
  const char *id_utf8;
  uint32_t id_length;
  const char *value_utf8;
  uint32_t value_length;
} plainroot_toolkit_file_chooser_choice_value_v2;

typedef struct plainroot_toolkit_file_chooser_selected_filter_v2 {
  uint32_t struct_size;
  const char *name_utf8;
  uint32_t name_length;
  const plainroot_toolkit_file_chooser_filter_pattern_v2 *patterns;
  uint32_t pattern_count;
} plainroot_toolkit_file_chooser_selected_filter_v2;

typedef struct plainroot_toolkit_file_chooser_response_v2 {
  uint32_t struct_size;
  const plainroot_toolkit_file_selection_v1 *selections;
  uint32_t selection_count;
  const plainroot_toolkit_file_chooser_selected_filter_v2 *current_filter;
  const plainroot_toolkit_file_chooser_choice_value_v2 *choices;
  uint32_t choice_count;
  uint32_t has_writable;
  uint32_t writable;
} plainroot_toolkit_file_chooser_response_v2;

typedef struct plainroot_toolkit_file_chooser_options_v2 {
  uint32_t struct_size;
  /** Required; v2 replaces the v1 filters with typed glob/MIME filters. */
  const plainroot_toolkit_file_chooser_options_v1 *base_options;
  const plainroot_toolkit_file_chooser_filter_v2 *filters;
  uint32_t filter_count;
  /** Index into filters, or PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER. */
  uint32_t initial_filter_index;
  const plainroot_toolkit_file_chooser_choice_v2 *choices;
  uint32_t choice_count;
} plainroot_toolkit_file_chooser_options_v2;

typedef void (*plainroot_toolkit_file_chooser_completed_fn)(
    void *user_data, plainroot_toolkit_window *window,
    plainroot_toolkit_file_chooser_result_v1 result,
    const plainroot_toolkit_file_selection_v1 *selections,
    uint32_t selection_count, const char *error_message_utf8);
typedef void (*plainroot_toolkit_file_chooser_completed_v2_fn)(
    void *user_data, plainroot_toolkit_window *window,
    plainroot_toolkit_file_chooser_result_v1 result,
    const plainroot_toolkit_file_chooser_response_v2 *response,
    const char *error_message_utf8);

/** Localized labels for the toolkit-composed About modal. Application metadata
 * remains application-owned; these strings localize the standard dialog UI. */
typedef struct plainroot_toolkit_about_dialog_options_v1 {
  uint32_t struct_size;
  uint32_t text_direction; /**< Required: PLAINROOT_UI_TEXT_LTR or _RTL. */
  const char *title_utf8; /**< Required, localized, copied. */
  uint32_t title_length;
  const char *version_label_utf8; /**< Required, localized, copied. */
  uint32_t version_label_length;
  const char *credits_heading_utf8; /**< Required, localized, copied. */
  uint32_t credits_heading_length;
  const char *close_action_utf8; /**< Required, localized, copied. */
  uint32_t close_action_length;
  plainroot_toolkit_dialog_dismissed_fn dismissed;
  void *user_data;
} plainroot_toolkit_about_dialog_options_v1;

typedef enum plainroot_toolkit_sheet_dismiss_reason_v1 {
  PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC = 1,
  PLAINROOT_TOOLKIT_SHEET_DISMISS_ESCAPE = 2,
  PLAINROOT_TOOLKIT_SHEET_DISMISS_BACKDROP = 3,
  PLAINROOT_TOOLKIT_SHEET_DISMISS_DRAG = 4,
} plainroot_toolkit_sheet_dismiss_reason_v1;
typedef void (*plainroot_toolkit_sheet_dismissed_fn)(
    void *user_data, plainroot_toolkit_window *window,
    plainroot_toolkit_sheet_dismiss_reason_v1 reason);

/** Sheet content is a detached container owned by the window's UI context.
 * Escape and backdrop dismissal are optional. Zero width or height uses the
 * UI layer's preferred size constrained to the window. The side sheet enters
 * from logical inline-end, so its edge follows RTL automatically. The
 * dismissed callback runs after exit motion settles; window teardown ends it
 * synchronously with the programmatic reason. Callback user_data is borrowed
 * while the sheet is active. */
typedef struct plainroot_toolkit_sheet_options_v1 {
  uint32_t struct_size;
  uint32_t dismiss_on_escape;
  uint32_t dismiss_on_backdrop;
  float width;
  float height;
  plainroot_toolkit_sheet_dismissed_fn dismissed;
  void *user_data;
} plainroot_toolkit_sheet_options_v1;
typedef struct plainroot_toolkit_sheet_options_v2 {
  uint32_t struct_size;
  plainroot_toolkit_sheet_options_v1 base;
  /** Enables dismissal only when the pointer gesture starts on the visible
   * grab handle. Content-area pointer gestures remain available to widgets. */
  uint32_t dismiss_on_drag;
} plainroot_toolkit_sheet_options_v2;

/** A toolkit-composed information sheet. All three UTF-8 strings are copied
 * before return. The window's locale direction controls layout. */
typedef struct plainroot_toolkit_information_panel_options_v1 {
  uint32_t struct_size;
  const char *title_utf8;
  uint32_t title_length;
  const char *description_utf8;
  uint32_t description_length;
  const char *close_action_utf8;
  uint32_t close_action_length;
  plainroot_toolkit_sheet_dismissed_fn dismissed;
  void *user_data;
} plainroot_toolkit_information_panel_options_v1;

/** Text and labels are copied while the dialog is built. The consumer supplies
 * localized strings and the resolved layout direction. The primary action is
 * the sole action in an alert; confirmations also require a secondary label.
 * Action callbacks run before the dialog closes. `dismissed` runs for every
 * closure, including an action, Escape, backdrop, and explicit dismissal.
 * Window destruction suppresses `dismissed`. Callback user_data is borrowed
 * while the dialog is active. A zero width selects the desktop default of 560
 * logical units. */
typedef struct plainroot_toolkit_dialog_options_v1 {
  uint32_t struct_size;
  const char *title_utf8;
  uint32_t title_length;
  const char *message_utf8;
  uint32_t message_length;
  const char *primary_action_utf8;
  uint32_t primary_action_length;
  const char *secondary_action_utf8;
  uint32_t secondary_action_length;
  uint32_t text_direction; /**< Required: PLAINROOT_UI_TEXT_LTR or _RTL. */
  uint32_t dismiss_on_escape;
  uint32_t dismiss_on_backdrop;
  float width;
  plainroot_toolkit_dialog_action_fn primary_action;
  plainroot_toolkit_dialog_action_fn secondary_action;
  plainroot_toolkit_dialog_dismissed_fn dismissed;
  void *user_data;
} plainroot_toolkit_dialog_options_v1;

/** Resolve and copy an ordered list of installed system fonts. Fontconfig is
 * private to the toolkit; returned face data can be passed directly to
 * plainroot_ui_context_options_v6. The set owns all returned bytes/strings. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_font_set *
plainroot_toolkit_font_set_create_v1(
    const plainroot_toolkit_font_resolver_options_v1 *options);
/** Also resolve bold, italic, and bold italic system faces for rich text.
 * The explicit font file, if any, remains the preferred regular face. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_font_set *
plainroot_toolkit_font_set_create_with_emphasis_v1(
    const plainroot_toolkit_font_resolver_options_v1 *options);
/** Resolve one bold, italic, or bold italic face set without a UI context.
 * Call from a worker and install the returned faces on the UI thread with
 * plainroot_ui_context_set_rich_text_faces_v1. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_font_set *
plainroot_toolkit_font_set_create_for_emphasis_v1(
    const plainroot_toolkit_font_resolver_options_v1 *options, uint32_t style);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_font_set_destroy(
    plainroot_toolkit_font_set *font_set);
PLAINROOT_TOOLKIT_API size_t plainroot_toolkit_font_set_face_count(
    const plainroot_toolkit_font_set *font_set);
PLAINROOT_TOOLKIT_API int plainroot_toolkit_font_set_face_v1(
    const plainroot_toolkit_font_set *font_set, size_t index,
    plainroot_toolkit_font_face_info_v1 *face);
/** Create a UI context using the font set and the supplied V5 theme/options.
 * Font bytes are copied into the context, so the set may then be destroyed. */
PLAINROOT_TOOLKIT_API plainroot_ui_context *
plainroot_toolkit_ui_context_create_with_fonts_v1(
    const plainroot_toolkit_font_set *font_set,
    const plainroot_ui_context_options_v5 *options);
/** Resolve and install one rich-text emphasis style on demand. The style is
 * PLAINROOT_UI_RICH_TEXT_BOLD, PLAINROOT_UI_RICH_TEXT_ITALIC, or both.
 * An unused style can be installed after a context has created widgets. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_ui_context_load_emphasis_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_font_resolver_options_v1 *options, uint32_t style);

/** Creates the standardized Plainroot Toolkit small app bar. The UI context
 * owns its widget subtree; the returned handle controls the generated widgets
 * and must be destroyed before that context. Destroying the handle does not
 * detach or destroy the widget subtree. Attach the borrowed root widget to the
 * consumer's UI tree. The default-theme bar measures 64 logical units tall;
 * the title ellipsizes to the available width. Title and action labels are
 * UTF-8 and copied. Actions run synchronously on the UI thread and their
 * user_data remains borrowed until the action widget is destroyed. Horizontal
 * placement and focus traversal follow the UI context's LTR/RTL direction. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_app_bar_options_v1 *options,
    plainroot_toolkit_app_bar **app_bar);
PLAINROOT_TOOLKIT_API void
plainroot_toolkit_app_bar_destroy(plainroot_toolkit_app_bar *app_bar);
PLAINROOT_TOOLKIT_API plainroot_ui_widget *
plainroot_toolkit_app_bar_get_widget_v1(
    const plainroot_toolkit_app_bar *app_bar);
/** Returns the borrowed widget for a nonzero action ID, or NULL when absent.
 * Use it to anchor a menu to an action after configuring the bar. A successful
 * action replacement invalidates old action handles. */
PLAINROOT_TOOLKIT_API plainroot_ui_widget *
plainroot_toolkit_app_bar_get_action_v1(
    const plainroot_toolkit_app_bar *app_bar, uint32_t action_id);
/** Replaces the copied, non-empty UTF-8 title on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_title_v1(
    plainroot_toolkit_app_bar *app_bar, const char *title_utf8,
    uint32_t title_length);

/** Replaces the optional logical-leading navigation action and up to two
 * logical-trailing actions together. A null navigation_action clears it;
 * action_count == 0 clears trailing actions. Invalid input or construction
 * failure preserves the current bar. Enabled matching IDs retain keyboard
 * focus across replacement. A removed focused action leaves focus unset.
 * Call on the UI thread; callbacks may replace actions. Old action widget
 * handles follow UI's deferred subtree-destruction rules. This does not
 * navigate automatically: the application owns menu/back action behavior. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_actions_v2(
    plainroot_toolkit_app_bar *app_bar,
    const plainroot_toolkit_app_bar_action_v2 *navigation_action,
    const plainroot_toolkit_app_bar_action_v2 *actions, uint32_t action_count);

/** Opts in to the one-surface desktop header. The wordmark and subtitle are
 * optional copied UTF-8. The primary controls sit beside the document title.
 * The toolbar sits at logical end when its natural width and the identity's
 * minimum fit, or occupies a lower row. Both optional subtrees must be detached
 * and in the same UI context. Mounted subtrees are destroyed with the header
 * widget tree. Use set_toolbar to detach a toolbar for reuse in that context.
 * On failure any supplied subtrees stay detached. Generated action updates
 * leave the mounted controls and toolbar in place. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_create_v2(
    plainroot_ui_context *context,
    const plainroot_toolkit_app_bar_options_v2 *options,
    plainroot_toolkit_app_bar **app_bar);
/** Desktop header only. NULL removes the previous toolbar, leaving it alive in
 * its context. Invalid input or a failed attachment preserves the old slot. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_toolbar_v1(plainroot_toolkit_app_bar *app_bar,
                                       plainroot_ui_widget *toolbar);
/** Desktop header only. Zero length clears the subtitle/status. The supplied
 * text is copied and updates the label without moving keyboard focus. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_subtitle_v1(plainroot_toolkit_app_bar *app_bar,
                                        const char *utf8, uint32_t length);
/** Desktop header only. The mark is decorative and the image resource remains
 * borrowed, as in plainroot_ui_image_create_v1. Zero image ID hides the mark. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_brand_image_v1(
    plainroot_toolkit_app_bar *app_bar, plainroot_render_image_id image,
    uint32_t source_width, uint32_t source_height);
/** Borrowed desktop header labels for accessibility integration. Replacing
 * generated actions invalidates these handles. A small AppBar returns NULL. */
PLAINROOT_TOOLKIT_API plainroot_ui_widget *
plainroot_toolkit_app_bar_get_title_widget_v1(
    const plainroot_toolkit_app_bar *app_bar);
PLAINROOT_TOOLKIT_API plainroot_ui_widget *
plainroot_toolkit_app_bar_get_subtitle_widget_v1(
    const plainroot_toolkit_app_bar *app_bar);

/** Toolkit-owned desktop scaffold: standardized small app bar, permanent
 * navigation drawer, and independently scrollable destination views. Each
 * destination retains its own scroll position when revisited. Destination IDs
 * must be unique and nonzero. Labels are copied; page widgets remain owned by
 * the supplied UI context and must be detached when added. Destroy the host
 * handle before destroying its context. The host's root widget is borrowed. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_navigation_host_options_v1 *options,
    plainroot_toolkit_navigation_host **host);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_navigation_host_destroy(
    plainroot_toolkit_navigation_host *host);
PLAINROOT_TOOLKIT_API plainroot_ui_widget *
plainroot_toolkit_navigation_host_get_widget_v1(
    const plainroot_toolkit_navigation_host *host);
/** Attach the host to a window using the same UI context. The host selects a
 * labeled rail below 600 logical units and a persistent drawer at or above it.
 * A window can have one attached navigation host. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_attach_window_v1(
    plainroot_toolkit_navigation_host *host,
    plainroot_toolkit_window *window);
/** Enables adaptive navigation once per host, before or after attachment:
 * modal navigation below 600 logical units, a 192-unit labeled rail from
 * 600 through 839, and a 256-unit persistent drawer at 840 or wider. Before
 * attachment the host uses the persistent drawer. Narrow windows reserve the
 * app bar's leading slot for the toolkit menu action; a custom leading action
 * is retained and restored in wider layouts. UINT32_MAX is reserved for that
 * menu action in all host action descriptors. Call on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_adaptive_v1(
    plainroot_toolkit_navigation_host *host,
    const plainroot_toolkit_navigation_adaptive_options_v1 *options);
PLAINROOT_TOOLKIT_API uint32_t
plainroot_toolkit_navigation_host_get_presentation_v1(
    const plainroot_toolkit_navigation_host *host);
/** Requires an attached, open window in MODAL presentation. Escape, backdrop,
 * close action, and destination selection dismiss the drawer. Programmatic
 * close is synchronous. These calls schedule a refresh on the attached window.
 * Other active modals prevent opening; closing only dismisses this host's drawer. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_drawer_open_v1(
    plainroot_toolkit_navigation_host *host, uint32_t open);
PLAINROOT_TOOLKIT_API uint32_t
plainroot_toolkit_navigation_host_is_drawer_open_v1(
    const plainroot_toolkit_navigation_host *host);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_add_destination_v1(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const char *label_utf8, uint32_t label_length,
    plainroot_ui_widget *page);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_add_destination_v2(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const char *label_utf8, uint32_t label_length, uint32_t icon,
    plainroot_ui_widget *page);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_active_v1(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id);
/** Navigate with explicit flow intent. STANDARD uses the host's configured
 * transition, or changes immediately when none is configured. FORWARD and
 * BACKWARD use logical inline shared-axis motion, taking timing and easing
 * from the host policy when present. A non-null per-request descriptor
 * overrides pattern, axis, easing, and duration; intent sets its direction
 * and pages always enter. The descriptor is copied for the request. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_navigate_v2(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    uint32_t intent,
    const plainroot_ui_transition_options_v1 *transition_override);
/** Navigation transitions are opt-in. Passing null restores immediate
 * destination changes. The options are copied by the host. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_transition_v1(
    plainroot_toolkit_navigation_host *host,
    const plainroot_ui_transition_options_v1 *options);
PLAINROOT_TOOLKIT_API uint32_t
plainroot_toolkit_navigation_host_get_active_v1(
    const plainroot_toolkit_navigation_host *host);

/** Sets the shared leading menu/back action; null clears it. Its ID must not
 * collide with the global action or any destination action. Label and action
 * data are copied; user_data remains borrowed. Call on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_navigation_action_v2(
    plainroot_toolkit_navigation_host *host,
    const plainroot_toolkit_app_bar_action_v2 *action);
/** Sets one app-wide trailing action shown on every destination. A global
 * action uses one of the app bar's two trailing slots, leaving one slot for
 * the active destination. Its ID must be unique across the host's actions.
 * Passing null clears it. Labels and action data are copied; user_data remains
 * borrowed. Call on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_global_action_v2(
    plainroot_toolkit_navigation_host *host,
    const plainroot_toolkit_app_bar_action_v2 *action);
/** Binds an app-wide menu to one trailing app-bar action. The menu remains
 * caller-owned and is toggled by the Toolkit action. It occupies one of the
 * two trailing slots, shared with the global action and active page actions.
 * Passing null clears it. Call on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_global_menu_v1(
    plainroot_toolkit_navigation_host *host,
    const plainroot_toolkit_navigation_menu_v1 *menu);
/** Binds a page-specific menu to a trailing app-bar action. Inactive pages keep
 * their binding; the active page's menu appears beside global actions. Passing
 * null clears the binding. Call on the UI thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_destination_menu_v1(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const plainroot_toolkit_navigation_menu_v1 *menu);
/** Replaces a destination's trailing actions, immediately if active. Inactive
 * destinations retain their copied descriptors until selected. Zero clears.
 * With a global action, at most one destination action is allowed. Call on
 * the UI thread, before destroying the host/context. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_destination_actions_v2(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const plainroot_toolkit_app_bar_action_v2 *actions, uint32_t action_count);

enum plainroot_toolkit_shortcut_modifiers_v1 {
  PLAINROOT_TOOLKIT_SHORTCUT_SHIFT = 1u << 0,
  PLAINROOT_TOOLKIT_SHORTCUT_CONTROL = 1u << 1,
  PLAINROOT_TOOLKIT_SHORTCUT_ALT = 1u << 2,
  PLAINROOT_TOOLKIT_SHORTCUT_SUPER = 1u << 3,
};

enum plainroot_toolkit_shortcut_flags_v1 {
  PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT = 1u << 0,
  /** Captures a printable key before it is sent to a focused text control.
   * Use only for windows that intentionally handle those characters. */
  PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE = 1u << 1,
};

/* Printable keys use their lowercase Unicode scalar value as the key. Space
 * and non-printing keys use the named constants. Named keys occupy the
 * reserved value range and remain independent of evdev/XKB. */
enum plainroot_toolkit_key_v1 {
  PLAINROOT_TOOLKIT_KEY_ESCAPE = 0x110001,
  PLAINROOT_TOOLKIT_KEY_TAB = 0x110002,
  PLAINROOT_TOOLKIT_KEY_ENTER = 0x110003,
  PLAINROOT_TOOLKIT_KEY_SPACE = 0x110004,
  PLAINROOT_TOOLKIT_KEY_BACKSPACE = 0x110005,
  PLAINROOT_TOOLKIT_KEY_DELETE = 0x110006,
  PLAINROOT_TOOLKIT_KEY_LEFT = 0x110007,
  PLAINROOT_TOOLKIT_KEY_RIGHT = 0x110008,
  PLAINROOT_TOOLKIT_KEY_UP = 0x110009,
  PLAINROOT_TOOLKIT_KEY_DOWN = 0x11000a,
  PLAINROOT_TOOLKIT_KEY_HOME = 0x11000b,
  PLAINROOT_TOOLKIT_KEY_END = 0x11000c,
  PLAINROOT_TOOLKIT_KEY_PAGE_UP = 0x11000d,
  PLAINROOT_TOOLKIT_KEY_PAGE_DOWN = 0x11000e,
  PLAINROOT_TOOLKIT_KEY_F1 = 0x110101,
  PLAINROOT_TOOLKIT_KEY_F2 = 0x110102,
  PLAINROOT_TOOLKIT_KEY_F3 = 0x110103,
  PLAINROOT_TOOLKIT_KEY_F4 = 0x110104,
  PLAINROOT_TOOLKIT_KEY_F5 = 0x110105,
  PLAINROOT_TOOLKIT_KEY_F6 = 0x110106,
  PLAINROOT_TOOLKIT_KEY_F7 = 0x110107,
  PLAINROOT_TOOLKIT_KEY_F8 = 0x110108,
  PLAINROOT_TOOLKIT_KEY_F9 = 0x110109,
  PLAINROOT_TOOLKIT_KEY_F10 = 0x11010a,
  PLAINROOT_TOOLKIT_KEY_F11 = 0x11010b,
  PLAINROOT_TOOLKIT_KEY_F12 = 0x11010c,
};

typedef struct plainroot_toolkit_shortcut_v1 {
  uint32_t struct_size;
  const char *action_id; /**< Required, 1..127 bytes; copied. */
  const char *description; /**< Optional UTF-8 label, up to 512 bytes; copied. */
  uint32_t key;
  uint32_t modifiers;
  uint32_t flags;
  plainroot_toolkit_shortcut_fn callback;
  void *user_data; /**< Borrowed while registered and while its callback runs. */
} plainroot_toolkit_shortcut_v1;

typedef struct plainroot_toolkit_application_options_v1 {
  uint32_t struct_size;
  /** Null selects the display from WAYLAND_DISPLAY and XDG_RUNTIME_DIR. */
  const char *display_name;
  /** Optional flags; zero follows the selected appearance theme by default. */
  uint32_t flags;
} plainroot_toolkit_application_options_v1;
enum {
  /** Keep UI contexts on their application-provided themes. */
  PLAINROOT_TOOLKIT_APPLICATION_MANUAL_THEME = 1U << 0,
  /** Continue dispatching even when there are no open windows. */
  PLAINROOT_TOOLKIT_APPLICATION_KEEP_ALIVE = 1U << 1
};

typedef struct plainroot_toolkit_window_options_v1 {
  uint32_t struct_size;
  const char *title;
  const char *app_id;
  uint32_t initial_width;
  uint32_t initial_height;
  uint32_t minimum_width;
  uint32_t minimum_height;
  /** Optional borrowed context; it must outlive the window. If null, attach
   * one before application_run with window_set_ui_context_v1. */
  plainroot_ui_context *ui_context;
  /** Normalized RGBA values in [0, 1]. Dimensions above use logical units. */
  float clear_color[4];
  /** Optional logical-unit limits for ordinary toplevels; zero is unbounded.
   * Older v1 callers may omit these appended fields. */
  uint32_t maximum_width;
  uint32_t maximum_height;
  /** Optional centered content-width cap in logical units; zero fills the
   * configured window width. */
  float content_max_width;
  /** Optional XDG window identifier for transient parenting. The current
   * Wayland backend accepts `wayland:<xdg-foreign-v2-handle>`. */
  const char *parent_window_identifier;
  /** Request a modal hint for a transient child where xdg-dialog-v1 is
   * available. This is a compositor hint, not a guarantee that events to the
   * parent window are filtered. */
  uint32_t modal;
} plainroot_toolkit_window_options_v1;

enum plainroot_toolkit_layer_v1 {
  PLAINROOT_TOOLKIT_LAYER_BACKGROUND = 0,
  PLAINROOT_TOOLKIT_LAYER_BOTTOM = 1,
  PLAINROOT_TOOLKIT_LAYER_TOP = 2,
  PLAINROOT_TOOLKIT_LAYER_OVERLAY = 3,
};

enum plainroot_toolkit_layer_anchor_v1 {
  PLAINROOT_TOOLKIT_LAYER_ANCHOR_TOP = 1u << 0,
  PLAINROOT_TOOLKIT_LAYER_ANCHOR_BOTTOM = 1u << 1,
  PLAINROOT_TOOLKIT_LAYER_ANCHOR_LEFT = 1u << 2,
  PLAINROOT_TOOLKIT_LAYER_ANCHOR_RIGHT = 1u << 3,
};

enum plainroot_toolkit_layer_keyboard_interactivity_v1 {
  PLAINROOT_TOOLKIT_LAYER_KEYBOARD_NONE = 0,
  PLAINROOT_TOOLKIT_LAYER_KEYBOARD_EXCLUSIVE = 1,
  PLAINROOT_TOOLKIT_LAYER_KEYBOARD_ON_DEMAND = 2,
};

/** A layer window is tied to one output. Width or height zero asks the
 * compositor to size that dimension using opposing anchors. ui_context is
 * optional for surfaces that only need a rendered background. */
typedef struct plainroot_toolkit_layer_window_options_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  const char *namespace_name;
  uint32_t layer;
  uint32_t anchors;
  uint32_t width;
  uint32_t height;
  int32_t exclusive_zone;
  uint32_t keyboard_interactivity;
  plainroot_ui_context *ui_context;
  /** Normalized RGBA values in [0, 1]. Dimensions use logical units. */
  float clear_color[4];
  /** Optional logical-unit margins ordered top, right, bottom, left. Older
   * v1 callers may omit this appended field. */
  int32_t margins[4];
  /** Nonzero preserves the supplied clear color and composites the layer's
   * alpha against the desktop. Older callers may omit this appended field. */
  uint32_t transparent;
} plainroot_toolkit_layer_window_options_v1;

typedef struct plainroot_toolkit_window_state_v1 {
  uint32_t struct_size;
  uint32_t flags;
  uint64_t window_id;
  uint64_t generation;
  /** Configured dimensions are logical units; scale converts to pixels. */
  uint32_t width;
  uint32_t height;
  float scale;
} plainroot_toolkit_window_state_v1;

enum plainroot_toolkit_presentation_outcome_v1 {
  PLAINROOT_TOOLKIT_PRESENTATION_PRESENTED = 1,
  PLAINROOT_TOOLKIT_PRESENTATION_DISCARDED = 2,
};

/** Timestamp reported by the compositor for one submitted window frame. The
 * clock_id is the platform clock identifier supplied by wp_presentation;
 * convert or compare timestamps only within that clock domain. */
typedef struct plainroot_toolkit_presentation_feedback_v1 {
  uint32_t struct_size;
  uint32_t outcome;
  uint64_t frame_sequence;
  uint32_t clock_id;
  uint32_t seconds_high;
  uint32_t seconds_low;
  uint32_t nanoseconds;
  uint32_t refresh_nanoseconds;
  uint32_t sequence_high;
  uint32_t sequence_low;
  uint32_t flags;
} plainroot_toolkit_presentation_feedback_v1;

/** Resize callbacks receive borrowed snapshots that are valid only for the
 * duration of the callback. Content bounds use logical coordinates relative
 * to the window surface. */
typedef void (*plainroot_toolkit_window_resize_fn)(
    void *user_data, plainroot_toolkit_window *window,
    const plainroot_toolkit_window_state_v1 *state,
    const plainroot_ui_rect_v1 *content_bounds);
/** Optional compositor feedback. The callback runs on the application thread;
 * it is invoked only when the compositor exposes presentation-time support. */
typedef void (*plainroot_toolkit_window_presentation_fn)(
    void *user_data, plainroot_toolkit_window *window,
    const plainroot_toolkit_presentation_feedback_v1 *feedback);

typedef struct plainroot_toolkit_output_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  int32_t x;
  int32_t y;
  uint32_t width_logical;
  uint32_t height_logical;
  uint32_t scale;
  char name[128];
  char description[256];
} plainroot_toolkit_output_v1;

enum plainroot_toolkit_window_state_flags_v1 {
  PLAINROOT_TOOLKIT_WINDOW_CONFIGURED = 1u << 0,
  PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED = 1u << 1,
  PLAINROOT_TOOLKIT_WINDOW_KEYBOARD_FOCUSED = 1u << 2,
  PLAINROOT_TOOLKIT_WINDOW_CLOSED = 1u << 3,
  PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_FEEDBACK_AVAILABLE = 1u << 4,
  /** Optional compositor hint that repainting of the toplevel is suspended. */
  PLAINROOT_TOOLKIT_WINDOW_SUSPENDED = 1u << 5,
};

/** Return nonzero to accept the compositor's close request, or zero to keep
 * the window open. The callback runs synchronously on the application thread. */
typedef int (*plainroot_toolkit_window_close_fn)(
    void *user_data, plainroot_toolkit_window *window);
/** Called once after the window's renderer is initialized and before its first
 * UI frame is emitted. Runtime images can be created from this callback. */
typedef void (*plainroot_toolkit_window_ready_fn)(
    void *user_data, plainroot_toolkit_window *window);
typedef void (*plainroot_toolkit_activation_token_fn)(void *user_data, const char *token);
/** Posted callbacks execute on the application thread during event dispatch.
 * On successful posting, destroy is called once after callback execution or
 * when the application discards a queued callback during destruction. */
typedef void (*plainroot_toolkit_application_task_fn)(void *user_data);
typedef void (*plainroot_toolkit_application_task_destroy_fn)(void *user_data);

/** Desktop status item. Strings and optional RGBA pixels are copied on create.
 * Supply a desktop icon name, pixels, or both. Keep user_data alive until
 * destroying the item. Call on the Toolkit application thread. Callbacks
 * run on that thread while the application processes events. */
typedef struct plainroot_toolkit_tray_item_options_v1 {
  uint32_t struct_size;
  const char *id;
  const char *title_utf8;
  const char *icon_name;
  const plainroot_toolkit_image_data_v1 *icon_pixels;
  void (*activated)(void *user_data);
  void (*availability_changed)(void *user_data, uint32_t available);
  void *user_data;
} plainroot_toolkit_tray_item_options_v1;

PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_tray_item_create_v1(
    const plainroot_toolkit_tray_item_options_v1 *options,
    plainroot_toolkit_tray_item **out_item);
/** True once a watcher with a registered host has accepted this item.
 * Recheck immediately before hiding a window. Availability may change. */
PLAINROOT_TOOLKIT_API uint32_t plainroot_toolkit_tray_item_is_available_v1(
    const plainroot_toolkit_tray_item *item);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_tray_item_destroy_v1(
    plainroot_toolkit_tray_item *item);

PLAINROOT_TOOLKIT_API uint32_t plainroot_toolkit_abi_version(void);
/** The application owns the Wayland connection and all windows created from
 * it. Calls other than application_post, callbacks, and event dispatch use
 * the creating thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_application *
plainroot_toolkit_application_create_v1(
    const plainroot_toolkit_application_options_v1 *options,
    char *error_buffer, size_t error_buffer_size);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_application_destroy(
    plainroot_toolkit_application *application);
/* Atomically replaces the copied application metadata used by the toolkit
 * About view. The application name and version are required; copyright,
 * summary, logo, and credits are optional. Text must be valid UTF-8 without
 * embedded NUL bytes and stay within the public limits above. A null info
 * pointer clears registration. Calls run on the creating thread; failed
 * validation or allocation leaves the previous metadata intact. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_about_info_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_about_info_v1 *info,
    char *error_buffer, size_t error_buffer_size);
/** Opt a UI context into the desktop's selected generated PlainrootDE theme.
 * The toolkit loads the ActiveTheme snapshot from
 * $XDG_DATA_HOME/plainroot/appearance/themes/ (or ~/.local/share/...), applies
 * it to this context, and follows later ActiveTheme changes during the event
 * loop. An empty selection uses the built-in dark theme. The context remains
 * caller-owned. Explicit tracking continues after its windows are destroyed
 * until unfollow or application destruction. Automatic tracking through a
 * window ends when the last such window closes. This API
 * requires plainroot-settingsd and is called on the application thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_follow_active_theme_v1(
    plainroot_toolkit_application *application,
    plainroot_ui_context *context, char *error_buffer,
    size_t error_buffer_size);
/** Unregister a borrowed context on the application thread before releasing
 * it. All windows using the context must already have been destroyed. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_unfollow_active_theme_v1(
    plainroot_toolkit_application *application, plainroot_ui_context *context);
/* Select a light/dark snapshot from the currently active generated theme,
 * preserving its palette. `variant` is PLAINROOT_TOOLKIT_THEME_VARIANT_*. */
enum {
  PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE = 0,
  PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT = 1,
  PLAINROOT_TOOLKIT_THEME_VARIANT_DARK = 2
};
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_theme_variant_v1(
    plainroot_toolkit_application *application, uint32_t variant,
    char *error_buffer, size_t error_buffer_size);
/** Apply a saved Appearance theme to this application. An empty theme_id
 * follows the desktop palette. The variant is selected independently, and
 * this does not write desktop appearance settings. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_theme_selection_v1(
    plainroot_toolkit_application *application, const char *theme_id, uint32_t variant,
    char *error_buffer, size_t error_buffer_size);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_toggle_theme_variant_v1(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size);
/** Follow a generated target palette for this UI context. If the selected
 * theme package has no matching attachment, the context uses the desktop
 * palette. Unfollow with plainroot_toolkit_application_unfollow_active_theme_v1. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_follow_theme_target_v1(
    plainroot_toolkit_application *application, plainroot_ui_context *context,
    const char *target_id, char *error_buffer, size_t error_buffer_size);
/** Output snapshots are read on the application's owner thread. IDs remain
 * stable for the lifetime of the Wayland connection. */
PLAINROOT_TOOLKIT_API size_t plainroot_toolkit_application_output_count_v1(
    const plainroot_toolkit_application *application);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_get_output_v1(
    const plainroot_toolkit_application *application, size_t index,
    plainroot_toolkit_output_v1 *output);
typedef void (*plainroot_toolkit_outputs_changed_fn)(
    void *user_data, plainroot_toolkit_application *application);
/** Replaces the callback on the owner thread. A NULL callback clears it.
 * Notifications are coalesced after a batch of display events. Query the
 * current snapshot in the callback. It may create and destroy windows. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_outputs_changed_callback_v1(
    plainroot_toolkit_application *application,
    plainroot_toolkit_outputs_changed_fn callback, void *user_data);
/** Runs until quit is requested or all windows close. With KEEP_ALIVE, it
 * continues without windows. Rendering is compositor paced. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_run_v1(plainroot_toolkit_application *application,
                                   char *error_buffer,
                                   size_t error_buffer_size);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_application_quit(
    plainroot_toolkit_application *application);
/** Each call atomically replaces the bindings in that scope. Callbacks run on
 * the application thread with the focused window. Do not throw exceptions
 * through the C callback boundary. A NULL array with
 * count zero clears the scope. Chords are unique within a scope; modal and
 * window bindings shadow application bindings. These APIs may be called from
 * callbacks to apply configuration changes immediately. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_shortcuts_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_shortcut_v1 *shortcuts, size_t count);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_remove_shortcut_v1(
    plainroot_toolkit_application *application, const char *action_id);
/** May be called from worker threads. The application must outlive every
 * thread that can post to it. On failure, ownership of user_data stays with
 * the caller. While running, posting wakes the event loop and the callback is
 * dispatched on the application thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_post_v1(
    plainroot_toolkit_application *application,
    plainroot_toolkit_application_task_fn callback, void *user_data,
    plainroot_toolkit_application_task_destroy_fn destroy);
/** File transfer clipboard, owned by the application thread. get returns borrowed
 * UTF-8 until the next read. An empty URI list indicates no compatible offer. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_get_clipboard_uri_list_v1(
    plainroot_toolkit_application *application, uint32_t timeout_ms,
    const char **uris, size_t *length, char *error_buffer, size_t error_buffer_size);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_clipboard_uri_list_v1(
    plainroot_toolkit_application *application, const char *uris, size_t length,
    char *error_buffer, size_t error_buffer_size);

/** Sets clipboard text from a completed regular file without loading it into
 * memory. The toolkit and Wayland client duplicate input_fd; callers retain
 * ownership and must keep file contents unchanged while the selection is
 * owned. Call on the application thread after user input. Transfers are
 * streamed off the display thread. Text reads into UI widgets remain bounded
 * by the Wayland clipboard text-read limit. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_set_clipboard_file_v1(
    plainroot_toolkit_application *application, int input_fd,
    uint64_t byte_length, char *error_buffer, size_t error_buffer_size);

/** Registers a state store with the application event loop. The store must
 * have been created on this application's thread and must remain open while
 * attached. Only one application may own a store at a time. The toolkit
 * retains it and owns its single wakeup callback slot until the last matching
 * detach or application destruction. Calls may be repeated to let multiple
 * views share one store. Commits from any thread post bounded notification
 * dispatch onto the application thread. Detach before closing the store. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_attach_state_store_v1(
    plainroot_toolkit_application *application,
    plainroot_state_store *store);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_application_detach_state_store_v1(
    plainroot_toolkit_application *application,
    plainroot_state_store *store);

/** Window creation starts Vulkan instance initialization asynchronously. The
 * first configure prepares its Wayland surfaces, then renderer resources are
 * completed on the render worker. ui_context may be null at creation so an
 * application can overlap UI construction with renderer initialization;
 * attach it before application_run with window_set_ui_context_v1. The toolkit
 * borrows UI contexts and never exposes native backend handles. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1 plainroot_toolkit_window_create_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **window, char *error_buffer,
    size_t error_buffer_size);
/** Create a separate modal toplevel for a live ordinary parent in the same
 * application. A parent has one modal child at a time; the child can itself
 * open another modal. Parent input stays blocked until the child closes.
 * Unrelated windows remain interactive. Leave parent_window_identifier empty.
 * The dialog always requests a native modal hint where available. Give the
 * dialog a separate UI context, with the same lifetime rules as a toplevel.
 * Closing the parent closes its dialog descendants without a veto. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_create_modal_dialog_v1(
    plainroot_toolkit_window *parent, const plainroot_toolkit_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer, size_t error_buffer_size);

/** Attach the borrowed UI context to a window created without one. Call once on
 * the application thread before application_run; the context must outlive the
 * window. The toolkit applies the active desktop theme when enabled. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_ui_context_v1(
    plainroot_toolkit_window *window, plainroot_ui_context *context,
    char *error_buffer, size_t error_buffer_size);
/** Creates a compositor layer surface with toolkit frame scheduling and
 * rendering. Use one layer window per output for per-monitor surfaces. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_create_layer_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_layer_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **window, char *error_buffer,
    size_t error_buffer_size);
/** Position a popup below an anchor in the parent layer window's logical
 * coordinates. The compositor constrains the popup to the output. */
typedef struct plainroot_toolkit_layer_popup_position_v1 {
  uint32_t struct_size;
  int32_t anchor_x;
  int32_t anchor_y;
  uint32_t anchor_width;
  uint32_t anchor_height;
  uint32_t width;
  uint32_t height;
  uint32_t align_right;
} plainroot_toolkit_layer_popup_position_v1;

typedef struct plainroot_toolkit_layer_popup_options_v1 {
  uint32_t struct_size;
  plainroot_toolkit_layer_popup_position_v1 position;
  uint32_t grab;
  plainroot_ui_context *ui_context;
  /** Optional already-open UI menu in ui_context. Its dismissal closes the
   * popup, including dismissal from a click in the surface's padding. */
  plainroot_ui_widget *menu;
} plainroot_toolkit_layer_popup_options_v1;

/** The popup borrows a separate UI context and uses a transparent clear color.
 * Open a grabbing popup from the parent's pointer or keyboard callback. Only
 * one popup can be open at once. The compositor may dismiss it, Escape
 * dismisses it, and closing the parent releases the child's backend. The
 * popup's close callback is a notification; its return value is ignored. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_create_layer_popup_v1(
    plainroot_toolkit_window *parent,
    const plainroot_toolkit_layer_popup_options_v1 *options,
    plainroot_toolkit_window_close_fn dismissed, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer,
    size_t error_buffer_size);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_layer_popup_reposition_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_layer_popup_position_v1 *position);
/** Update a configured layer window without replacing its surface. The
 * compositor applies the positive logical size and margins asynchronously. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_layer_window_set_bounds_v1(
    plainroot_toolkit_window *window, uint32_t width, uint32_t height,
    const int32_t margins[4]);
/** Change a mapped layer window's keyboard interactivity on the application
 * thread. The compositor decides when it takes effect. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_layer_window_set_keyboard_interactivity_v1(
    plainroot_toolkit_window *window, uint32_t interactivity);

/** Observe compositor keyboard focus on the application thread. A loss
 * notification follows the UI context's focus reset. Null clears the callback. */
typedef void (*plainroot_toolkit_window_keyboard_focus_fn)(
    void *user_data, plainroot_toolkit_window *window, uint32_t focused);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_keyboard_focus_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_keyboard_focus_fn callback, void *user_data);
/** Reports compositor pointer entry and departure on the application thread.
 * A null callback clears the observer. */
typedef void (*plainroot_toolkit_window_pointer_presence_fn)(
    void *user_data, plainroot_toolkit_window *window, uint32_t present);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_pointer_presence_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_pointer_presence_fn callback, void *user_data);
enum plainroot_toolkit_pointer_gesture_kind_v1 {
  PLAINROOT_TOOLKIT_GESTURE_SWIPE = 1,
  PLAINROOT_TOOLKIT_GESTURE_PINCH = 2,
};
enum plainroot_toolkit_pointer_gesture_phase_v1 {
  PLAINROOT_TOOLKIT_GESTURE_BEGIN = 1,
  PLAINROOT_TOOLKIT_GESTURE_UPDATE = 2,
  PLAINROOT_TOOLKIT_GESTURE_END = 3,
  PLAINROOT_TOOLKIT_GESTURE_CANCEL = 4,
};
typedef struct plainroot_toolkit_pointer_gesture_v1 {
  uint32_t struct_size;
  uint32_t kind, phase, fingers, time_milliseconds;
  /** Translation from the previous update, in window-local logical units.
   * Scale is relative to begin. Rotation is clockwise degrees relative to
   * the previous update. End/cancel retain the last scale and finger count. */
  float delta_x, delta_y, scale, rotation_degrees;
} plainroot_toolkit_pointer_gesture_v1;
typedef void (*plainroot_toolkit_window_pointer_gesture_fn)(
    void *user_data, plainroot_toolkit_window *window,
    const plainroot_toolkit_pointer_gesture_v1 *gesture);
/** Current seat capability, queried on the application thread. Compositor
 * gesture recognition and compositor-reserved shortcuts determine delivery. */
PLAINROOT_TOOLKIT_API int plainroot_toolkit_application_has_pointer_gestures_v1(
    const plainroot_toolkit_application *application);
/** Receives gestures beginning on this window. The event is borrowed for the
 * callback. Cancel rolls back an unfinished sequence, including on pointer
 * focus loss, seat loss, or modal takeover. Replacing the observer starts
 * delivery at the next begin. A null callback clears it. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_pointer_gesture_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_pointer_gesture_fn callback, void *user_data);
/** Requests a context menu on a secondary pointer press, Menu, or Shift+F10.
 * Coordinates are window-local for pointer requests. Keyboard requests use
 * the focused control and ignore the coordinates. Return 1 to consume the
 * request. A layer window may create a grabbed popup during the callback.
 * Without a window callback, requests go to the target widget. A keyboard
 * request can also reach the focused widget when the window callback returns 0. */
typedef uint32_t (*plainroot_toolkit_window_context_menu_fn)(
    void *user_data, plainroot_toolkit_window *window, uint32_t keyboard,
    float x, float y);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_context_menu_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_context_menu_fn callback, void *user_data);
/** Destroy a window on its application thread. During an event callback the
 * window closes immediately and its handle and backend are released at the
 * end of the event batch. The caller must stop using the handle after a
 * successful call and keep the borrowed UI context alive until then. Outside
 * event dispatch, call before or after application_run or from its output
 * change callback. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1 plainroot_toolkit_window_destroy(
    plainroot_toolkit_window *window);
/** Safe from a UI or close callback. Backend resources are released after the
 * current event batch finishes. The handle remains valid until destroyed. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_request_close(plainroot_toolkit_window *window);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1 plainroot_toolkit_window_get_state(
    const plainroot_toolkit_window *window,
    plainroot_toolkit_window_state_v1 *state);
/** Sequence of the latest compositor-paced frame request, for correlating
 * later presentation feedback. Returns zero before the first request. */
PLAINROOT_TOOLKIT_API uint64_t
plainroot_toolkit_window_last_frame_sequence_v1(
    const plainroot_toolkit_window *window);
/** Content bounds are centered horizontally when content_max_width is set and
 * narrower than the configured window. Height always fills the window. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_get_content_bounds_v1(
    const plainroot_toolkit_window *window, plainroot_ui_rect_v1 *bounds);
/** Register before that window's first configure. Called after first configure
 * and whenever logical width or height changes, before the toolkit relays the
 * new bounds into UI layout. Callbacks run on the application thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_resize_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_resize_fn callback, void *user_data);
/** Register on the application thread before the window renderer is ready,
 * including for newly created windows during application_run. The callback
 * runs after renderer initialization and before the first frame. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_ready_callback_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_window_ready_fn callback,
    void *user_data);

/** Submit a launcher-supplied xdg-activation token for this window. */
PLAINROOT_TOOLKIT_API int plainroot_toolkit_window_activate_v1(
    plainroot_toolkit_window *window, const char *token);

/** Call during a real keyboard or pointer event on the window. Returns zero
 * when a compositor token cannot be requested. No callback runs after
 * cancellation or application destruction. The token is borrowed. */
PLAINROOT_TOOLKIT_API uint64_t plainroot_toolkit_window_request_activation_token_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_activation_token_fn callback,
    void *user_data);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_application_cancel_activation_token_v1(
    plainroot_toolkit_application *application, uint64_t request_id);
/** Observe each compositor frame-ready event on the application thread.
 * A visible animated surface may request its next redraw from this callback
 * or after a deadline. When the compositor withholds frame callbacks the
 * animation stays idle. Pass NULL to detach. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_frame_ready_callback_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_window_ready_fn callback,
    void *user_data);
/** Register on the application thread before the first frame is presented.
 * Runs once, after successful presentation and the first Wayland frame
 * callback both arrive. Works for windows created during application_run. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_first_frame_callback_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_window_ready_fn callback,
    void *user_data);
/** Register before application_run. Feedback is optional and its timestamp
 * uses the compositor's reported clock domain, not Wayland input time. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_presentation_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_presentation_fn callback, void *user_data);
/** Runtime images are scoped to a window's renderer. Image IDs can be passed
 * to plainroot_ui_image_create_v1; file decoding is the caller's responsibility. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_create_image_v1(
    plainroot_toolkit_window *window, const plainroot_toolkit_image_data_v1 *image,
    plainroot_render_image_id *image_id, char *error_buffer,
    size_t error_buffer_size);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_update_image_v1(
    plainroot_toolkit_window *window, plainroot_render_image_id image_id,
    const plainroot_toolkit_image_data_v1 *image, char *error_buffer,
    size_t error_buffer_size);
/** Destruction fails while a submitted target frame still references the ID. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_destroy_image_v1(
    plainroot_toolkit_window *window, plainroot_render_image_id image_id,
    char *error_buffer, size_t error_buffer_size);
/** Call after changing UI state outside a toolkit-dispatched input callback.
 * Schedules a frame even if the emitted command list is unchanged. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_request_redraw(plainroot_toolkit_window *window);
/** Enable deadline-paced UI refresh while an application-owned animation is
 * active (for example, a Canvas Lua view using ctx.time). The toolkit wakes
 * at approximately 60 Hz while enabled and stops ticking when disabled. Calls
 * run on the application's owner thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_animation_active_v1(
    plainroot_toolkit_window *window, uint32_t active);
/** Shows a snackbar on this window. A positive duration must be 1000..60000 ms;
 * zero keeps it visible until its action or window_dismiss_snackbar is used.
 * Showing another snackbar replaces the current one. Calls run on the toolkit
 * owner thread. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_snackbar_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *snackbar,
    uint32_t duration_ms);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_snackbar_v1(
    plainroot_toolkit_window *window);
/** These compose and present a centered, modal MD3-style dialog using the
 * window's UI context. Only one dialog can be active per window. Alert options
 * must omit the secondary action; confirmation options must provide it. A
 * window close dismisses an active dialog with the programmatic reason. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_alert_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_dialog_options_v1 *options);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_confirmation_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_dialog_options_v1 *options);
/** Shows the application metadata registered on its application as a standard
 * modal. Localized labels and text direction are supplied by the consumer.
 * Optional logo pixels are uploaded lazily and cached for this window's
 * renderer lifetime. Only one dialog or sheet can be active at a time. The
 * modal handles Escape, backdrop dismissal, focus trapping, and focus restore. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_about_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_about_dialog_options_v1 *options);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_dialog_v1(
    plainroot_toolkit_window *window);
/** Shows a compositor-provided file chooser through the XDG desktop portal.
 * OPEN_FILES chooses one or more files, SELECT_FOLDER chooses one directory,
 * and SAVE_FILE chooses one destination. Use show_save_files_v1 for multiple
 * named destinations. Portal callbacks run on the owning
 * toolkit application's event-loop thread. Only one file chooser may be
 * active per window. The callback's selections and strings, including the
 * optional error message, are borrowed until it returns. Every URI is
 * returned; local_path_bytes is supplied when the selected URI maps to a
 * local native path. On window destruction the portal request is closed
 * without invoking the callback. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data);
/** Extended chooser API. The base v1 options must have no filters. V2 adds
 * typed glob/MIME filters, an initial filter, portal choices, and response
 * metadata (selected filter, choice values, and writable status). The response
 * and everything it references are borrowed until the callback returns; it is
 * null for cancellation and failure. All strings are copied before this
 * asynchronous request starts. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v2(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v2 *options,
    plainroot_toolkit_file_chooser_completed_v2_fn completed, void *user_data);
/** Requests a destination directory for multiple named files using XDG
 * FileChooser.SaveFiles. Returned selections follow the portal's URI order.
 * Filename values are native basename bytes, exclude a terminating NUL, and
 * may contain non-UTF-8 bytes. The request follows the same lifecycle and
 * callback threading contract as show_file_chooser_v1. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_save_files_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_save_files_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data);
/** Explicit cancellation reports FILE_CHOOSER_CANCELLED to the completion
 * callback. Portal cancellation or dismissal without a selection also reports
 * FILE_CHOOSER_CANCELLED; portal errors report FILE_CHOOSER_FAILED. Returns
 * STATE_ERROR if no chooser is active. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_cancel_file_chooser_v1(
    plainroot_toolkit_window *window);
/** Presents page information at the bottom on compact windows and at logical
 * inline-end from 600 logical pixels. Resizing preserves modal focus. Escape,
 * backdrop, the close button, and window_dismiss_sheet_v1 dismiss the panel. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_information_panel_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_information_panel_options_v1 *options);
/** Presents one modal sheet in the window. Only one dialog or sheet can be
 * active at a time. The consumer owns the content composition; the toolkit
 * manages presentation, modality, dismissal, and window lifecycle. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_bottom_sheet_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_side_sheet_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options);
/** V2 adds optional grab-handle drag dismissal. Drag dismissal is reported as
 * PLAINROOT_TOOLKIT_SHEET_DISMISS_DRAG. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_bottom_sheet_v2(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v2 *options);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_show_side_sheet_v2(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v2 *options);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_sheet_v1(
    plainroot_toolkit_window *window);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_shortcuts_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_shortcut_v1 *shortcuts, size_t count);
/** Modal bindings are considered only while the window's UI context has an
 * active in-window modal. Window and application bindings remain available
 * for chords not claimed by the more specific scope. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_set_modal_shortcuts_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_shortcut_v1 *shortcuts, size_t count);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_remove_shortcut_v1(
    plainroot_toolkit_window *window, const char *action_id);
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_window_remove_modal_shortcut_v1(
    plainroot_toolkit_window *window, const char *action_id);
/** Parses/prints readable chords such as "Ctrl+Shift+H". For printable keys,
 * identifiers follow the active keyboard layout and use lowercase Unicode. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_shortcut_parse_v1(const char *chord, uint32_t *key,
                                  uint32_t *modifiers);
/** `written` receives the required byte count excluding NUL. The output buffer
 * must have at least `written + 1` bytes. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_shortcut_format_v1(uint32_t key, uint32_t modifiers,
                                   char *buffer, size_t buffer_size,
                                   size_t *written);

#ifdef __cplusplus
}
#endif

#endif

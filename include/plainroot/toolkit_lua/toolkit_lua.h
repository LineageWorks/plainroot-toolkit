/**
 * @file
 * @brief Loading declarative Lua views and binding their data and actions to a Toolkit host.
 *
 * The view owns its generated widget tree. Model data and host commands enter
 * through explicit bindings. A successful reload can retain compatible
 * bindings and local state. A rejected candidate leaves the active tree
 * available.
 */

#ifndef PLAINROOT_TOOLKIT_LUA_TOOLKIT_LUA_H
#define PLAINROOT_TOOLKIT_LUA_TOOLKIT_LUA_H

#include <plainroot/toolkit/model.h>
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
typedef struct plainroot_toolkit_lua_action_request
    plainroot_toolkit_lua_action_request;
typedef struct plainroot_toolkit_application plainroot_toolkit_application;
typedef struct plainroot_state_store plainroot_state_store;
typedef struct plainroot_state_form plainroot_state_form;
typedef struct plainroot_state_form_snapshot plainroot_state_form_snapshot;
typedef struct plainroot_toolkit_lua_application_manifest
    plainroot_toolkit_lua_application_manifest;
struct plainroot_core_fs_root;

typedef enum plainroot_toolkit_lua_result_v1 {
  PLAINROOT_TOOLKIT_LUA_RESULT_OK = 0,
  PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR = 2,
  PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT = 3,
  PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR = 4,
  PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY = 5,
  PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND = 6,
  PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH = 7,
  PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR = 8,
  PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING = 9,
  PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR = 10,
  PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR = 11,
} plainroot_toolkit_lua_result_v1;

/** Called synchronously while a Lua view or application manifest is being
 * loaded. Return UTF-8 whose bytes remain readable until the adapter copies
 * them immediately after this callback returns. Returning NULL or an empty
 * string uses the source message. Do not throw across this callback boundary. */
typedef const char *(*plainroot_toolkit_lua_translate_fn)(
    void *user_data, const char *message_utf8, uint32_t message_length,
    const char *context_utf8, uint32_t context_length,
    uint32_t *translated_length);

typedef struct plainroot_toolkit_lua_capability_definition_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
} plainroot_toolkit_lua_capability_definition_v1;

typedef struct plainroot_toolkit_lua_application_manifest_options_v1 {
  uint32_t struct_size;
  plainroot_toolkit_lua_translate_fn translate;
  void *user_data;
  const plainroot_toolkit_lua_capability_definition_v1 *capabilities;
  uint32_t capability_count;
} plainroot_toolkit_lua_application_manifest_options_v1;

typedef enum plainroot_toolkit_lua_manifest_resource_type_v1 {
  PLAINROOT_TOOLKIT_LUA_MANIFEST_RESOURCE_VIEW = 1,
} plainroot_toolkit_lua_manifest_resource_type_v1;

typedef struct plainroot_toolkit_lua_manifest_identity_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  const char *name_utf8;
  uint32_t name_length;
  const char *version_utf8;
  uint32_t version_length;
} plainroot_toolkit_lua_manifest_identity_v1;

typedef struct plainroot_toolkit_lua_manifest_resource_v1 {
  uint32_t struct_size;
  uint32_t resource_type;
  const char *id_utf8;
  uint32_t id_length;
  const char *path_utf8;
  uint32_t path_length;
} plainroot_toolkit_lua_manifest_resource_v1;

typedef struct plainroot_toolkit_lua_manifest_window_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  const char *title_utf8;
  uint32_t title_length;
  const char *initial_route_utf8;
  uint32_t initial_route_length;
} plainroot_toolkit_lua_manifest_window_v1;

typedef struct plainroot_toolkit_lua_manifest_route_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  const char *window_id_utf8;
  uint32_t window_id_length;
  const char *view_resource_id_utf8;
  uint32_t view_resource_id_length;
} plainroot_toolkit_lua_manifest_route_v1;

typedef struct plainroot_toolkit_lua_manifest_model_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  uint32_t key_type; /**< Text, signed 64-bit, or unsigned 64-bit model value. */
  uint32_t maximum_items;
  uint32_t field_count;
} plainroot_toolkit_lua_manifest_model_v1;

typedef struct plainroot_toolkit_lua_manifest_model_field_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  uint32_t value_type; /**< plainroot_toolkit_lua_model_value_type_v1 */
} plainroot_toolkit_lua_manifest_model_field_v1;

typedef struct plainroot_toolkit_lua_manifest_form_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  const char *view_resource_id_utf8;
  uint32_t view_resource_id_length;
  uint32_t field_count;
} plainroot_toolkit_lua_manifest_form_v1;

typedef struct plainroot_toolkit_lua_manifest_form_field_v1 {
  uint32_t struct_size;
  const char *binding_id_utf8;
  uint32_t binding_id_length;
} plainroot_toolkit_lua_manifest_form_field_v1;

/** Loads and validates a bounded, data-only application manifest. Required
 * capability IDs must be present in options->capabilities. The host retains
 * ownership of capability definitions and translation data. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_load_v1(
    const char *path_utf8,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    plainroot_toolkit_lua_application_manifest **manifest,
    char *error_buffer, size_t error_buffer_size);

/** Opens a bundle directory and loads its manifest and includes beneath that
 * directory. Resource paths in the manifest are relative to the bundle root.
 * The manifest owns the opened directory. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_load_from_directory_v1(
    const char *directory, const char *relative_path_utf8,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    plainroot_toolkit_lua_application_manifest **manifest,
    char *error_buffer, size_t error_buffer_size);

/** Borrow the bundle directory for other bundle readers. Keep the manifest
 * alive while using the root. Path-based manifests return NULL. */
PLAINROOT_TOOLKIT_LUA_API const struct plainroot_core_fs_root *
plainroot_toolkit_lua_application_manifest_get_directory_root_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);

PLAINROOT_TOOLKIT_LUA_API void
plainroot_toolkit_lua_application_manifest_release_v1(
    plainroot_toolkit_lua_application_manifest *manifest);

/** Returned strings are borrowed from the immutable manifest and remain valid
 * until its release. Getter outputs must be initialized with struct_size. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_identity_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_toolkit_lua_manifest_identity_v1 *identity);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_resource_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_resource_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_resource_v1 *resource);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_window_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_window_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_window_v1 *window);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_route_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_route_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_route_v1 *route);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_model_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_model_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_model_v1 *model);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_model_field_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t model_index, uint32_t field_index,
    plainroot_toolkit_lua_manifest_model_field_v1 *field);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_form_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_form_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_form_v1 *form);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_form_field_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t form_index, uint32_t field_index,
    plainroot_toolkit_lua_manifest_form_field_v1 *field);
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_application_manifest_capability_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_capability_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, const char **id_utf8, uint32_t *id_length);

/** Invoked on the UI thread when a scripted button is activated. Do not throw
 * exceptions across this C callback boundary. */
typedef void (*plainroot_toolkit_lua_action_fn)(
    void *user_data, const char *action_id_utf8, uint32_t action_id_length);

typedef enum plainroot_toolkit_lua_action_value_type_v1 {
  PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT = 1,
  PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL = 2,
  PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64 = 3,
  PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64 = 4,
  PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64 = 5,
} plainroot_toolkit_lua_action_value_type_v1;

typedef struct plainroot_toolkit_lua_action_argument_definition_v1 {
  uint32_t struct_size;
  const char *name_utf8;
  uint32_t name_length;
  uint32_t value_type;
} plainroot_toolkit_lua_action_argument_definition_v1;

typedef struct plainroot_toolkit_lua_action_definition_v1 {
  uint32_t struct_size;
  const char *action_id_utf8;
  uint32_t action_id_length;
  const plainroot_toolkit_lua_action_argument_definition_v1 *arguments;
  uint32_t argument_count;
} plainroot_toolkit_lua_action_definition_v1;

typedef struct plainroot_toolkit_lua_action_argument_v1 {
  uint32_t struct_size;
  uint32_t value_type;
  const char *name_utf8;
  uint32_t name_length;
  union {
    struct {
      const char *data;
      uint32_t size;
    } text;
    uint32_t boolean;
    int64_t i64;
    uint64_t u64;
    double f64;
  } value;
} plainroot_toolkit_lua_action_argument_v1;

typedef struct plainroot_toolkit_lua_action_event_v1 {
  uint32_t struct_size;
  const char *action_id_utf8;
  uint32_t action_id_length;
  const plainroot_toolkit_lua_action_argument_v1 *arguments;
  uint32_t argument_count;
} plainroot_toolkit_lua_action_event_v1;

typedef enum plainroot_toolkit_lua_command_status_v1 {
  PLAINROOT_TOOLKIT_LUA_COMMAND_SUCCESS = 1,
  PLAINROOT_TOOLKIT_LUA_COMMAND_VALIDATION_REJECTED = 2,
  PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE = 3,
  PLAINROOT_TOOLKIT_LUA_COMMAND_CANCELLED = 4,
  PLAINROOT_TOOLKIT_LUA_COMMAND_PENDING = 5,
} plainroot_toolkit_lua_command_status_v1;

typedef struct plainroot_toolkit_lua_action_response_v1 {
  uint32_t struct_size;
  uint32_t status;
  const char *message_utf8; /**< Optional, localized by the host. */
  uint32_t message_length;
} plainroot_toolkit_lua_action_response_v1;

typedef void (*plainroot_toolkit_lua_action_event_v2_fn)(
    void *user_data, const plainroot_toolkit_lua_action_event_v1 *event,
    plainroot_toolkit_lua_action_request *request,
    plainroot_toolkit_lua_action_response_v1 *response);

/** Receives immediate results on the UI thread and asynchronous completions
 * after they are posted to the application thread. The host may publish
 * busy/status/message values through its application-owned state store. */
typedef void (*plainroot_toolkit_lua_action_result_fn)(
    void *user_data, const char *action_id_utf8, uint32_t action_id_length,
    uint64_t request_id, uint32_t status, const char *message_utf8,
    uint32_t message_length);

/** Invoked on the UI thread for an allowlisted action. Event data and text
 * arguments are borrowed only for the callback. Do not throw across this C
 * callback boundary. */
typedef void (*plainroot_toolkit_lua_action_event_fn)(
    void *user_data, const plainroot_toolkit_lua_action_event_v1 *event);

/** Invoked on the UI thread when a declared route button is activated. The
 * route ID must be registered in the view options. */
typedef void (*plainroot_toolkit_lua_route_fn)(
    void *user_data, const char *route_id_utf8, uint32_t route_id_length);

typedef struct plainroot_toolkit_lua_route_definition_v1 {
  uint32_t struct_size;
  const char *route_id_utf8;
  uint32_t route_id_length;
} plainroot_toolkit_lua_route_definition_v1;

typedef struct plainroot_toolkit_lua_navigation_manifest_v1 {
  uint32_t struct_size;
  const char *application_title_utf8;
  uint32_t application_title_length;
  const char *open_navigation_utf8;
  uint32_t open_navigation_length;
  const char *close_navigation_utf8;
  uint32_t close_navigation_length;
  const char *start_destination_utf8;
  uint32_t start_destination_length;
  uint32_t destination_count;
  uint32_t action_count;
} plainroot_toolkit_lua_navigation_manifest_v1;

typedef struct plainroot_toolkit_lua_navigation_destination_v1 {
  uint32_t struct_size;
  uint32_t destination_id;
  const char *route_id_utf8;
  uint32_t route_id_length;
  const char *label_utf8;
  uint32_t label_length;
  uint32_t icon; /**< A plainroot-ui icon identifier; zero means no icon. */
  const char *page_id_utf8; /**< Empty when this destination contains tabs. */
  uint32_t page_id_length;
  uint32_t tab_count;
} plainroot_toolkit_lua_navigation_destination_v1;

typedef struct plainroot_toolkit_lua_navigation_tab_v1 {
  uint32_t struct_size;
  const char *page_id_utf8;
  uint32_t page_id_length;
  const char *label_utf8;
  uint32_t label_length;
} plainroot_toolkit_lua_navigation_tab_v1;

typedef struct plainroot_toolkit_lua_navigation_action_v1 {
  uint32_t struct_size;
  const char *action_id_utf8;
  uint32_t action_id_length;
  const char *label_utf8;
  uint32_t label_length;
  const char *destination_route_utf8; /**< Empty for a global app-bar action. */
  uint32_t destination_route_length;
  uint32_t icon;
} plainroot_toolkit_lua_navigation_action_v1;

typedef struct plainroot_toolkit_lua_dialog_fragment_v1 {
  uint32_t struct_size;
  const char *id_utf8;
  uint32_t id_length;
  plainroot_ui_widget *widget; /**< Borrowed and owned by the view. */
} plainroot_toolkit_lua_dialog_fragment_v1;

/* Optional document.navigation metadata:
 * {
 *   application_title = <localized text>,
 *   open_navigation = <localized text>,
 *   close_navigation = <localized text>,
 *   start_destination = <host-registered route ID>,
 *   actions = {
 *     { action = <host-registered action ID>, label = <localized text>,
 *       icon = <supported icon name> },
 *     { action = <host-registered action ID>, label = <localized text>,
 *       icon = <supported icon name>, destination = <route ID> },
 *   },
 *   destinations = {
 *     { id = <positive integer>, route_id = <host-registered route ID>,
 *       label = <localized text>, icon = <optional supported icon name>,
 *       page = <page ID> },
 *     { id = <positive integer>, route_id = <host-registered route ID>,
 *       label = <localized text>, tabs = {
 *         { page = <page ID>, label = <localized text> }, ... } },
 *   },
 * }
 * Each destination must define exactly one page or nonempty tabs list. Page
 * IDs are unique across the manifest and resolved by the application host.
 * Supported icon names are add, arrow_back, arrow_forward, check,
 * chevron_left, chevron_right, close, delete, edit, favorite, home, info,
 * menu, more, search, and settings. The manifest describes composition; the
 * host still creates page widgets and owns route activation and lifecycle.
 */

/** Reports edits to a bound text field on the UI thread. Binding and value
 * bytes are borrowed only for this callback. */
typedef void (*plainroot_toolkit_lua_string_changed_fn)(
    void *user_data, const char *binding_id_utf8, uint32_t binding_id_length,
    const char *value_utf8, uint32_t value_length);

/** Reports user changes to a bound switch on the UI thread. */
typedef void (*plainroot_toolkit_lua_boolean_changed_fn)(
    void *user_data, const char *binding_id_utf8, uint32_t binding_id_length,
    uint32_t checked);

/** Reports user changes to a bound slider or number stepper on the UI thread. */
typedef void (*plainroot_toolkit_lua_number_changed_fn)(
    void *user_data, const char *binding_id_utf8, uint32_t binding_id_length,
    double value);

/** A user edit proposes a new value for one field of a host-owned item.
 * All pointers are borrowed for this synchronous UI-thread callback. Copy
 * what you need and publish the accepted snapshot after event dispatch. */
typedef struct plainroot_toolkit_lua_row_edit_v1 {
  uint32_t struct_size;
  const char *collection_utf8;
  uint32_t collection_length;
  plainroot_toolkit_model_value_v1 key;
  const char *field_utf8;
  uint32_t field_length;
  plainroot_toolkit_model_value_v1 value;
} plainroot_toolkit_lua_row_edit_v1;
typedef void (*plainroot_toolkit_lua_row_edit_fn)(
    void *user_data, const plainroot_toolkit_lua_row_edit_v1 *edit);

typedef struct plainroot_toolkit_lua_view_options_v1 {
  uint32_t struct_size;
  uint32_t maximum_nodes; /**< Zero selects 1024; hard maximum is 4096. */
  uint32_t maximum_depth; /**< Zero selects 24; hard maximum is 32. */
  plainroot_toolkit_lua_translate_fn translate;
  plainroot_toolkit_lua_action_fn action;
  void *user_data; /**< Borrowed until the view and its widget subtree are destroyed. */
  /** Optional application-owned state adapter. Both pointers are borrowed and
   * must outlive the view. */
  plainroot_toolkit_application *application;
  plainroot_state_store *state_store;
  /** Optional additive action API. When set, every document action must match
   * one of these copied definitions. Existing v1 action callbacks remain
   * supported when this callback is null. */
  plainroot_toolkit_lua_action_event_fn action_event;
  const plainroot_toolkit_lua_action_definition_v1 *action_definitions;
  uint32_t action_definition_count;
  /** Optional immutable host-provided collections. The adapter copies and
   * validates snapshots before it creates any widgets. */
  const plainroot_toolkit_lua_model_collection_v1 *model_collections;
  uint32_t model_collection_count;
  /** Optional host-owned route dispatch. A button may name either an action or
   * a destination; destinations must match one of these definitions. */
  plainroot_toolkit_lua_route_fn route;
  const plainroot_toolkit_lua_route_definition_v1 *route_definitions;
  uint32_t route_definition_count;
  /** Additive result-bearing action handler. It replaces action/action_event
   * for documents that use it. Handlers set response.status and may return a
   * localized response.message. Before returning PENDING, retain request if
   * asynchronous work will complete it. `application` and `action_result` are
   * required for pending work. */
  plainroot_toolkit_lua_action_event_v2_fn action_event_v2;
  plainroot_toolkit_lua_action_result_fn action_result;
  /** Optional app-owned plainroot-state form controller. The view retains it
   * while it is alive. If form_field nodes are present, their binding IDs
   * must exactly match the controller's field names. */
  plainroot_state_form *form_controller;
  /** Required by writable repeat templates, called with options.user_data. */
  plainroot_toolkit_lua_row_edit_fn row_edit;
} plainroot_toolkit_lua_view_options_v1;

/** A host-resolved source for one manifest view. The host must resolve the
 * manifest's relative path within its application bundle before supplying
 * resolved_path_utf8. view_options supplies callbacks and state services;
 * manifest model schemas and route IDs replace the corresponding fields. */
typedef struct plainroot_toolkit_lua_manifest_view_source_v1 {
  uint32_t struct_size;
  const char *resource_id_utf8;
  uint32_t resource_id_length;
  const char *resolved_path_utf8;
  const plainroot_toolkit_lua_view_options_v1 *view_options;
} plainroot_toolkit_lua_manifest_view_source_v1;

/** Validates every declared view in a path-based manifest using a detached
 * staging container, then destroys the temporary views. Call on the UI thread
 * and only while the context has no open modal. Directory-backed manifests use
 * plainroot_toolkit_lua_application_manifest_create_view_v1. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_validate_views_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_ui_context *context,
    const plainroot_toolkit_lua_manifest_view_source_v1 *sources,
    uint32_t source_count, char *error_buffer, size_t error_buffer_size);

/** Constructs a named resource from a directory-backed manifest on the UI
 * thread. Only a candidate that satisfies the manifest is attached. Routes
 * come from the manifest. Any supplied model collections must match their
 * manifest declarations. The view retains the manifest and uses the same
 * opened directory when reloading or rebuilding the view. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_create_view_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *resource_id_utf8, uint32_t resource_id_length,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size);

PLAINROOT_TOOLKIT_LUA_API uint32_t plainroot_toolkit_lua_abi_version(void);

/** Loads a trusted, data-only Lua view document, validates its complete tree,
 * creates the corresponding public plainroot-ui widgets, and attaches the
 * root to parent. The file returns:
 *
 *   { api_version = 1, root = { type = "column", children = { ... } },
 *     dialogs = { editor = { type = "column", children = { ... } } } }
 *
 * Supported nodes are column, row, slot, adaptive_grid, responsive_view, scroll,
 * padding, label, paragraph, form_field, text_field, text_area, switch,
 * slider, number_stepper, dropdown, button, table, and repeat.
 * Documents may define reusable components in `components`; each component
 * has a `parameters` object of default values and a `root` node. A
 * `{ param = "name" }` value in a component root refers to one of its
 * parameters. Use a component with
 * `{ type = "component", name = "...", parameters = { ... } }`; supplied
 * parameter values override defaults. Parameter values are strings, numbers,
 * booleans, or localized text records. Components expand to ordinary widgets
 * during validation, with the same depth and node limits; recursive component
 * references are rejected. Named `dialogs` nodes are built as view-owned,
 * detached widget trees. The host may present them through its UI context.
 * Buttons name either a host action with `action = "stable.action.id"` or a
 * navigation destination with `destination = "route.id"`, never both. An
 * optional action `arguments` object supplies scalar literal arguments whose
 * names and types must match the host's action definition. When
 * `action_event` is set, each action button must match a registered
 * `action_definitions` entry, including actions with no arguments. Argument
 * names and value types must match exactly. Route buttons must match a
 * registered `route_definitions` entry and dispatch via the host's `route`
 * callback. Destination changes remain host-owned. Lua functions are not
 * retained or called. Text may be a UTF-8 string or
 * { message = "...", context = "..." } for host localization. CSS classes
 * are passed to plainroot-ui's stylesheet system. A `code_block` uses literal
 * source `text`, a localized `accessible_name`, and optional `visible_lines`
 * and `viewport_width`. Labels, text inputs, and
 * buttons may share a string `binding`; a text input's `value` is its initial
 * value and bound labels, paragraphs or buttons display that value. Bound
 * labels and paragraphs may omit `text` when sharing an initial value. A text
 * display binding can use its `text` as the
 * initial value. Native code can update it. A button's `action` or
 * `destination` remains separate from its optional text `binding`.
 * Switches use `checked` and `binding` for boolean state; repeated switches
 * may share a binding when their initial values agree. Binding IDs cannot be
 * shared across string, boolean, and numeric value types. Sliders and number
 * steppers use `min`, `max`, `value`, and `binding`; `step` is optional for
 * sliders (zero means continuous) and required to be positive for number
 * steppers. Dropdowns use a numeric `value`, numeric `binding`, localized
 * `placeholder` and `accessible_name`, and an `options` array of localized
 * `label` and integer `value` records. The selected value must match one
 * option. Numeric controls may share a binding when their initial value,
 * range, step, and selection kind agree. A binding ID can have only one value
 * type.
 * A bindable node may add `state_key = "app.key"` to reference an
 * application-owned plainroot-state key. `binding` remains the local ID that
 * connects widgets; `state_key` selects the external source of truth. The
 * store must contain an already-set key of the matching type: text, boolean,
 * or finite double for numeric controls. A store key can be referenced by
 * multiple bindings. User edits and native setters commit to the store, and
 * notifications update the view on the toolkit application thread. External
 * values survive view replacement. Local bindings keep their document-default
 * and dirty-value reload behavior. `reset_binding` does not reset external
 * state; update the app-owned store instead. The application and store must
 * share an owner thread, and one store may be attached to only one application
 * at a time. Any widget node may also use `visible_state_key` or
 * `enabled_state_key` to reference an already-set Boolean state key. A true
 * value shows or enables that widget; a false value hides or disables it.
 * State changes update the widget on the application thread. Conditions are
 * not supported inside `repeat` templates.
 *
 * `adaptive_grid` lays out children in source order using the shared UI
 * adaptive grid. It requires `min_column_width` (80–4096 logical units) and
 * `max_columns` (1–12), and accepts `spacing`, `flex`, and `classes`. The
 * column count follows available width; keyboard traversal stays in source
 * order. For example: { type = "adaptive_grid", min_column_width = 280,
 * max_columns = 3, spacing = 16, children = { ... } }.
 *
 * `responsive_view` selects one complete child tree using the current logical
 * window content size at layout time. It accepts an optional `default` node
 * and ordered `rules` entries shaped as { when = { width_class = "compact" },
 * view = { type = "column", children = { ... } } }. Width classes are compact
 * (<600), medium (600–<840), expanded (840–<1200), large (1200–<1600), and
 * extra_large (>=1600); height classes are compact (<480), medium (480–<900),
 * and expanded (>=900), in logical units. Any rule may combine a width class,
 * a height class, and explicit min-inclusive/max-exclusive width or height
 * bounds. All supplied conditions must match; the first matching rule wins.
 * If none matches, `default` is selected, or no branch is shown when the
 * default is absent. Branch widgets remain allocated while inactive, so local
 * control values survive size changes. Keep bindings and their initial values
 * consistent when the same field appears in multiple alternative branches.
 * This is a declarative size switch, not device detection or executable Lua.
 *
 * `repeat` expands a bounded template over one supplied model collection:
 * { type = "repeat", collection = "tasks", spacing = 8,
 *   template = { type = "column", children = { ... } } }. A template text
 * label, paragraph, button text, or button `accessible_name` property may use
 * `{ item = "title" }` to read a declared text field. An accessible name field
 * must contain nonempty text for every item. A button action argument may use
 * `{ item = "id" }` or `{ key = true }` for the record's stable key; the
 * referenced value type must exactly match the registered action argument
 * type. References are read-only
 * and valid only inside a repeat template. Model records have a unique typed
 * stable key, and the host owns their contents and updates. Collection counts,
 * schema sizes, field values, aggregate snapshot bytes, expanded repeat data,
 * and expanded node counts have hard limits.
 * A successful collection update is applied transactionally. Repeated rows
 * are reused when their repeat location, stable key, template signature, and
 * complete field values are unchanged. Reordered rows keep their widget and
 * action identities. Changed rows are replaced, and focus follows a stable
 * key where possible. Failed updates leave the current subtree and callbacks
 * live.
 *
 * A `table` displays a read-only model collection using the public plainroot-ui
 * table widget. It requires a localized `accessible_name`, a `collection`, and
 * a `columns` array. Each column specifies a text model `field`, localized
 * `header`, and optional `width_weight` from 0 to 100 (default 1). At least
 * one column must have a positive weight; a table supports up to 64 columns.
 * For example:
 *
 *   { type = "table", collection = "standings", flex = 1,
 *     accessible_name = { message = "Standings", context = "Table name" },
 *     columns = {
 *       { field = "rank", header = { message = "Rank", context = "Column" } },
 *       { field = "player", header = { message = "Player", context = "Column" },
 *         width_weight = 3 },
 *     } }
 *
 * The model collection must be supplied to the view and every selected field
 * must have text type. Table updates follow the host's transactional
 * collection updates. Narrow tables use a horizontal scroll viewport.
 *
 * A `form_field` has a localized `label`, optional localized `description`, a
 * `binding`, and exactly one child `text_field` or `text_area` with the same
 * binding. A `text_area` is multiline and accepts `visible_lines` (default 3,
 * range 1–100) and `max_bytes` (default 4096). Its `value`, `placeholder`,
 * `binding`, and `accessible_name` work like a text field. Its
 * optional `rules` array accepts `required`, `nonblank`, `email`, `length`
 * (`minimum` and `maximum` Unicode scalar values), `max_bytes` (`maximum`),
 * and bounded RE2 `pattern` rules. Every rule requires a localized `message`.
 * Form text inputs are local drafts and cannot use `state_key`; the host
 * decides when validated values should be committed to app state. Call
 * `plainroot_toolkit_lua_view_validate_v1` before a submit action. It returns
 * OK with `valid = 0` for invalid input and displays the first failing message
 * for each field. After the first validation attempt, edits revalidate their
 * field. `reset_validation` clears messages without changing draft values.
 * `validate_field` evaluates one named form binding when an action submits
 * only that field, leaving other fields' validation state untouched.
 *
 * A `slot` node declares an empty host integration point using
 * `{ type = "slot", id = "graph_panel" }`. Slot IDs must be unique in a
 * view, and a slot cannot occur inside a `repeat` template. Retrieve its
 * borrowed container with `plainroot_toolkit_lua_view_get_slot_v1` and attach
 * native widgets with the ordinary UI child API. The slot and any remaining
 * descendants belong to the view; destroy integration handles that own
 * attached widgets before reloading or destroying the view. Slot pointers
 * expire when a reload succeeds or the view is destroyed.
 *
 * The loader uses plainroot-config's bounded Lua data loader. It does not
 * expose file, process, module, debug, or native UI APIs to the document.
 * Documents should still be treated as trusted application content; this is
 * not process isolation for hostile scripts.
 *
 * The context, parent, optional application, and optional state store remain
 * caller-owned and must outlive the view. The
 * view owns its attached widget subtree, bindings, and action callback
 * records. Destroy it on the UI thread after event dispatch has stopped and
 * before clearing or destroying the context. Do not detach or destroy widgets
 * in its subtree directly, except for integration widgets attached beneath a
 * declared `slot`; destroy any owning integration handles before this view.
 * The host action user_data must remain valid for the view's lifetime. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **view, char *error_buffer,
    size_t error_buffer_size);

/** Borrowed until view destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_root_v1(
    const plainroot_toolkit_lua_view *view);

/** Returns the borrowed container for a declared `slot` node, or nullptr when
 * the ID is unknown. The widget is valid until a successful view reload or
 * destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_slot_v1(
    const plainroot_toolkit_lua_view *view, const char *slot_id_utf8,
    uint32_t slot_id_length);

/** Returns the borrowed native progress indicator for its binding, or nullptr
 * when unknown. Use UI progress APIs to publish task updates on the UI thread.
 * Reacquire the widget after a successful view reload or replacement. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_progress_indicator_v1(
    const plainroot_toolkit_lua_view *view, const char *binding_utf8,
    uint32_t binding_length);

/** Borrow a pagination widget or carousel by page_binding. Reacquire the
 * pointer and register any observers again after a successful view reload. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_paged_widget_v1(
    const plainroot_toolkit_lua_view *view, const char *binding_utf8,
    uint32_t binding_length);

/** Borrow a date or time picker by binding. Use the native UI API to read,
 * write or observe the selected value. Reacquire the pointer and register
 * observers again after a successful view reload. */
PLAINROOT_TOOLKIT_LUA_API plainroot_ui_widget *
plainroot_toolkit_lua_view_get_date_time_picker_v1(
    const plainroot_toolkit_lua_view *view, const char *binding_utf8,
    uint32_t binding_length);

/** Supply a renderer image to every current widget with the given resource ID.
 * The host retains ownership and keeps the resource alive through submitted
 * frames. Use zero with positive dimensions to clear the images. Call on the
 * UI thread. Reapply resources after successful reload or model refresh. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_image_resource_v1(
    plainroot_toolkit_lua_view *view, const char *resource_utf8, uint32_t resource_length,
    plainroot_render_image_id image_id, uint32_t source_width, uint32_t source_height);

/** Read or select the zero-based page of a declared view_switcher by its
 * page_binding. Selection uses the authored transition and UI motion policy.
 * Reload creates a fresh selection from the authored initial_index. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_active_page_v1(
    const plainroot_toolkit_lua_view *view, const char *binding_utf8,
    uint32_t binding_length, uint32_t *index);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_select_page_v1(
    plainroot_toolkit_lua_view *view, const char *binding_utf8,
    uint32_t binding_length, uint32_t index);

/** Navigation strings are localized during view creation. Returned text
 * pointers are borrowed until the view is reloaded or destroyed. A document
 * without navigation metadata returns a valid manifest with zero destinations. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_v1(
    const plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_navigation_manifest_v1 *manifest);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_destination_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_navigation_destination_v1 *destination);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_tab_v1(
    const plainroot_toolkit_lua_view *view, uint32_t destination_index,
    uint32_t tab_index, plainroot_toolkit_lua_navigation_tab_v1 *tab);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_action_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_navigation_action_v1 *action);
/** Fragment IDs and widgets are borrowed until a successful reload or view
 * destruction. The host presents fragment widgets using the owning UI context. */
PLAINROOT_TOOLKIT_LUA_API uint32_t
plainroot_toolkit_lua_view_dialog_fragment_count_v1(
    const plainroot_toolkit_lua_view *view);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_dialog_fragment_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_dialog_fragment_v1 *fragment);
/** Action requests are reference counted. A handler must retain a request
 * before returning PENDING if a worker will complete it later. Completion may
 * be called from any thread; its result callback runs on the application
 * thread. Reload or destruction invalidates the view target, so late results
 * are safely discarded. The application must outlive every retained request. */
PLAINROOT_TOOLKIT_LUA_API void
plainroot_toolkit_lua_action_request_retain_v1(
    plainroot_toolkit_lua_action_request *request);
PLAINROOT_TOOLKIT_LUA_API void
plainroot_toolkit_lua_action_request_release_v1(
    plainroot_toolkit_lua_action_request *request);
PLAINROOT_TOOLKIT_LUA_API uint64_t
plainroot_toolkit_lua_action_request_id_v1(
    const plainroot_toolkit_lua_action_request *request);
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_action_request_complete_v1(
    plainroot_toolkit_lua_action_request *request, uint32_t status,
    const char *message_utf8, uint32_t message_length);

/** Evaluates all declared form-field rules and updates their visible errors.
 * Invalid input is a successful operation with valid set to zero. If the
 * output is null or rule evaluation or UI feedback fails, returns an error.
 * Calls must be made on the UI thread; this is safe from a host action callback
 * and can gate the host's submit behavior. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_validate_v1(
    plainroot_toolkit_lua_view *view, uint32_t *valid, char *error_buffer,
    size_t error_buffer_size);

PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_validate_field_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t *valid, char *error_buffer,
    size_t error_buffer_size);

/** Acquires an immutable typed projection of the Lua view's form state. The
 * returned snapshot is owned by the caller and released with
 * plainroot_state_form_snapshot_release_v1. Views without form_field nodes
 * return VALIDATION_ERROR. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_snapshot_v1(
    const plainroot_toolkit_lua_view *view,
    plainroot_state_form_snapshot **snapshot, char *error_buffer,
    size_t error_buffer_size);

/** Accepts the current drafts as the new local baseline after the host's save
 * or command succeeds. The host must validate first. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_accept_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

/** Restores accepted baselines to the view's form fields and clears feedback. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_reset_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

/** Refreshes form widgets from their retained form controller. Hosts call this
 * on the UI thread after changing an app-owned controller directly. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_refresh_form_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

/** Clears form-field validation feedback without changing any binding values.
 * This resets the post-submit revalidation behavior. Calls must be made on
 * the UI thread. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reset_validation_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

/** Reloads the view's original document path using its original translation,
 * action, and resource-limit options. On success the view handle remains
 * stable and its widget subtree is replaced. Clean local bindings use the new
 * document's defaults. Compatible dirty local bindings keep their values;
 * external bindings take a fresh atomic snapshot from the state store.
 * Change callback registrations are retained. On failure the existing view
 * and its subscriptions remain available. Call on the UI thread after the
 * current UI callback and command emission have returned; do not reload from
 * inside a widget callback. The old root and all widget pointers into it
 * become invalid on success; fetch the new root with
 * plainroot_toolkit_lua_view_get_root_v1. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reload_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

/** Replaces one declared host model collection and rebuilds this view using the
 * new immutable snapshot. The named collection must already be supplied to
 * view creation. Data is copied before activation. On failure, the old model
 * and view remain live. Calls must be made on the UI thread after any current
 * widget callback and command emission have returned. A successful update
 * replaces the complete widget subtree, so widget pointers into the old root
 * are invalid; fetch the root again with get_root_v1. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_collection_v1(
    plainroot_toolkit_lua_view *view,
    const plainroot_toolkit_lua_model_collection_v1 *collection,
    char *error_buffer, size_t error_buffer_size);

/** Resets one local binding to its initial value in the view's current
 * document. External state bindings return
 * PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING; update the store
 * instead. Resetting does not invoke change callbacks. Calls must be made on
 * the UI thread. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reset_binding_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, char *error_buffer,
    size_t error_buffer_size);

/** Sets the optional native notification for user edits to bound text fields.
 * Call on the UI thread before input dispatch begins. The callback must not
 * destroy the view or its UI context. Its user_data must remain valid until
 * the callback is cleared or the view is destroyed. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_string_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size);

/** Sets the optional notification for bound switch edits. This callback runs
 * synchronously on the UI thread. Do not destroy the view or context from it.
 * Its user_data must remain valid until cleared or view destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_boolean_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size);

/** Sets the optional notification for bound range and selection edits.
 * The binding ID bytes are borrowed for the callback. It runs synchronously on
 * the UI thread. Do not destroy the view or context from it. Its user_data
 * must remain valid until cleared or view destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_number_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size);

/** Reads a string binding on the UI thread. The returned bytes are borrowed
 * until the next view operation or view destruction. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char **value_utf8,
    uint32_t *value_length, char *error_buffer, size_t error_buffer_size);

/** Updates every label and text field that uses this string binding. For an
 * external binding, the value is committed to its state key. This does not
 * invoke the string-changed callback. Calls must be made on the UI thread. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char *value_utf8, uint32_t value_length,
    char *error_buffer, size_t error_buffer_size);

/** Reads a boolean binding on the UI thread. `checked` is set to 0 or 1 on
 * success. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t *checked, char *error_buffer,
    size_t error_buffer_size);

/** Updates all switches using this binding. For an external binding, the value
 * is committed to its state key. This does not invoke the change callback.
 * Calls must be made on the UI thread; checked must be 0 or 1. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t checked, char *error_buffer,
    size_t error_buffer_size);

/** Reads a numeric binding on the UI thread. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double *value, char *error_buffer,
    size_t error_buffer_size);

/** Updates every numeric control using this binding. For an external binding,
 * the value is committed to its state key. This does not invoke the
 * number-changed callback. Range controls clamp and snap to their range and
 * step. Selection controls require an integer that matches an option value.
 * Calls must be made on the UI thread. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double value, char *error_buffer,
    size_t error_buffer_size);

/** Detaches and destroys the view's widget subtree, then releases callback
 * records. Call after the window has stopped dispatching UI events. */
PLAINROOT_TOOLKIT_LUA_API plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_destroy_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size);

#ifdef __cplusplus
}
#endif

#endif

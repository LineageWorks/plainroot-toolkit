/**
 * @file
 * @brief Application-supplied model tables, typed fields, and row collections for Toolkit views.
 */

#ifndef PLAINROOT_TOOLKIT_MODEL_H
#define PLAINROOT_TOOLKIT_MODEL_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Immutable, call-scoped model descriptors shared by native and Lua views.
 * The original Lua names are retained for source and ABI compatibility. */
typedef enum plainroot_toolkit_lua_model_value_type_v1 {
  PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT = 1,
  PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT = PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT,
  PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL = 2,
  PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL = PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL,
  PLAINROOT_TOOLKIT_MODEL_VALUE_I64 = 3,
  PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_I64 = PLAINROOT_TOOLKIT_MODEL_VALUE_I64,
  PLAINROOT_TOOLKIT_MODEL_VALUE_U64 = 4,
  PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64 = PLAINROOT_TOOLKIT_MODEL_VALUE_U64,
  PLAINROOT_TOOLKIT_MODEL_VALUE_F64 = 5,
  PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_F64 = PLAINROOT_TOOLKIT_MODEL_VALUE_F64,
} plainroot_toolkit_model_value_type_v1;
typedef plainroot_toolkit_model_value_type_v1 plainroot_toolkit_lua_model_value_type_v1;

typedef struct plainroot_toolkit_lua_model_value_v1 {
  uint32_t struct_size;
  uint32_t value_type;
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
} plainroot_toolkit_model_value_v1;
typedef plainroot_toolkit_model_value_v1 plainroot_toolkit_lua_model_value_v1;

typedef struct plainroot_toolkit_lua_model_field_definition_v1 {
  uint32_t struct_size;
  const char *name_utf8;
  uint32_t name_length;
  uint32_t value_type;
} plainroot_toolkit_model_field_definition_v1;
typedef plainroot_toolkit_model_field_definition_v1 plainroot_toolkit_lua_model_field_definition_v1;

typedef struct plainroot_toolkit_lua_model_item_v1 {
  uint32_t struct_size;
  plainroot_toolkit_model_value_v1 key;
  const plainroot_toolkit_model_value_v1 *fields;
  uint32_t field_count;
} plainroot_toolkit_model_item_v1;
typedef plainroot_toolkit_model_item_v1 plainroot_toolkit_lua_model_item_v1;

typedef struct plainroot_toolkit_lua_model_collection_v1 {
  uint32_t struct_size;
  const char *name_utf8;
  uint32_t name_length;
  /** Every item key has this type; only text, i64, and u64 are supported. */
  uint32_t key_type;
  const plainroot_toolkit_model_field_definition_v1 *fields;
  uint32_t field_count;
  const plainroot_toolkit_model_item_v1 *items;
  uint32_t item_count;
} plainroot_toolkit_model_collection_v1;
typedef plainroot_toolkit_model_collection_v1 plainroot_toolkit_lua_model_collection_v1;

/** Builds a keyboard-scrollable viewport containing an initially empty
 * native data table. The caller owns the viewport. The returned table pointer
 * is borrowed from the viewport and is valid for its lifetime. */
PLAINROOT_TOOLKIT_API plainroot_ui_widget *plainroot_toolkit_model_table_create_v1(
    plainroot_ui_context *context, const plainroot_ui_table_column_v1 *columns,
    uint32_t column_count, const char *name_utf8, uint32_t name_length,
    float flex_weight, plainroot_ui_widget **out_table);

/** Replaces rows using a snapshot and an ordered projection of text fields.
 * Field names and values are copied during the call. Duplicate item keys,
 * invalid values, or missing projected fields leave the previous rows intact.
 * Call on the UI thread outside of widget callbacks and rendering. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_model_table_set_collection_v1(
    plainroot_ui_widget *table, const plainroot_toolkit_model_collection_v1 *collection,
    const plainroot_toolkit_model_field_definition_v1 *projection,
    uint32_t column_count, char *error_buffer, size_t error_buffer_size);

typedef struct plainroot_toolkit_model_repeat plainroot_toolkit_model_repeat;

/** Mount the template content into the supplied detached row box. The item,
 * collection schema, and their strings are borrowed until the callback
 * returns. The callback may return an owned lease for the row's event data
 * through out_row_data. Supply a release callback when returning a lease.
 * Leave row, context, and controller lifetimes to Toolkit. Callbacks must
 * not throw, change the surrounding widget tree, or reenter model updates. */
typedef plainroot_toolkit_result_v1 (*plainroot_toolkit_model_repeat_build_fn)(
    void *user_data, plainroot_ui_context *context, plainroot_ui_widget *row,
    const plainroot_toolkit_model_collection_v1 *schema,
    const plainroot_toolkit_model_item_v1 *item, void **out_row_data);
typedef void (*plainroot_toolkit_model_repeat_release_fn)(void *row_data);

typedef struct plainroot_toolkit_model_repeat_options_v1 {
  uint32_t struct_size;
  const char *collection_utf8;
  uint32_t collection_length;
  uint32_t key_type;
  const plainroot_toolkit_model_field_definition_v1 *required_fields;
  uint32_t required_field_count;
  float spacing;
  float flex_weight;
  plainroot_toolkit_model_repeat_build_fn build_row;
  plainroot_toolkit_model_repeat_release_fn release_row_data;
  void *user_data;
} plainroot_toolkit_model_repeat_options_v1;

/** Creates an empty detached repeat box. Attach the widget returned by
 * get_root to focus_parent, which is borrowed and may be NULL when sibling
 * focus recovery is unnecessary. The UI context owns the widget tree.
 * The controller manages the box's children and owns their row event
 * leases. It must outlive the box. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_model_repeat_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *focus_parent,
    const plainroot_toolkit_model_repeat_options_v1 *options,
    plainroot_toolkit_model_repeat **out_repeat);

PLAINROOT_TOOLKIT_API plainroot_ui_widget *plainroot_toolkit_model_repeat_get_root_v1(
    const plainroot_toolkit_model_repeat *repeat);

/** Publish a validated snapshot on the UI thread outside of widget callbacks,
 * rendering, and event dispatch. The first successful snapshot fixes the
 * schema. Unchanged keys and fields retain their native row widgets.
 * Invalid snapshots and failed row builds preserve the previous view. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_result_v1
plainroot_toolkit_model_repeat_set_collection_v1(
    plainroot_toolkit_model_repeat *repeat,
    const plainroot_toolkit_model_collection_v1 *collection,
    char *error_buffer, size_t error_buffer_size);

/** Release the controller after its repeat box and row widgets have been
 * destroyed or their UI context has been destroyed. This call does not
 * access the widget tree. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_model_repeat_release_v1(
    plainroot_toolkit_model_repeat *repeat);

#ifdef __cplusplus
}
#endif

#endif

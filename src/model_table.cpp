#include "model_collection_internal.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace {

void copy_error(char *buffer, size_t capacity, std::string_view error) noexcept {
  if (buffer == nullptr || capacity == 0) return;
  const auto size = std::min(error.size(), capacity - 1);
  if (size > 0) std::memcpy(buffer, error.data(), size);
  buffer[size] = '\0';
}

}  // namespace

extern "C" plainroot_ui_widget *plainroot_toolkit_model_table_create_v1(
    plainroot_ui_context *context, const plainroot_ui_table_column_v1 *columns,
    uint32_t column_count, const char *name_utf8, uint32_t name_length,
    float flex_weight, plainroot_ui_widget **out_table) {
  if (out_table == nullptr) return nullptr;
  *out_table = nullptr;
  auto *table = plainroot_ui_table_create_v1(context, columns, column_count, name_utf8, name_length, 0);
  if (table == nullptr) return nullptr;
  auto *viewport = plainroot_ui_horizontal_scroll_area_create_v1(context, 0, flex_weight);
  if (viewport == nullptr ||
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(viewport, 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(viewport, name_utf8, name_length) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(viewport, table) != PLAINROOT_UI_RESULT_OK) {
    if (viewport != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(viewport);
    (void)plainroot_ui_widget_destroy_subtree_v1(table);
    return nullptr;
  }
  *out_table = table;
  return viewport;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_model_table_set_collection_v1(
    plainroot_ui_widget *table, const plainroot_toolkit_model_collection_v1 *collection,
    const plainroot_toolkit_model_field_definition_v1 *projection,
    uint32_t column_count, char *error_buffer, size_t error_buffer_size) {
  using namespace plainroot::toolkit::model;
  copy_error(error_buffer, error_buffer_size, {});
  uint32_t native_columns = 0;
  uint32_t rows = 0;
  if (plainroot_ui_table_get_dimensions_v1(table, &native_columns, &rows) != PLAINROOT_UI_RESULT_OK ||
      projection == nullptr || column_count != native_columns) {
    copy_error(error_buffer, error_buffer_size, "table projection must match the table columns");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::vector<std::string_view> fields;
    fields.reserve(column_count);
    for (uint32_t index = 0; index < column_count; ++index) {
      const auto &field = projection[index];
      if (field.struct_size < sizeof(field) || field.name_utf8 == nullptr ||
          field.name_length == 0 || field.name_length > 64 ||
          field.value_type != PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT) {
        copy_error(error_buffer, error_buffer_size, "table projection must contain text fields");
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      }
      fields.emplace_back(field.name_utf8, field.name_length);
    }
    std::vector<ModelCollection> snapshots;
    std::string error;
    if (!copy_model_collections(collection, 1, &snapshots, &error)) {
      copy_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
    const auto result = set_table_rows(table, snapshots.front(), fields, &error);
    if (result == PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_RESULT_OK;
    copy_error(error_buffer, error_buffer_size, error);
    return result == PLAINROOT_UI_RESULT_INVALID_ARGUMENT ? PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT
        : result == PLAINROOT_UI_RESULT_OUT_OF_MEMORY ? PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY
        : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  } catch (const std::bad_alloc &) {
    copy_error(error_buffer, error_buffer_size, "could not allocate table rows");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    copy_error(error_buffer, error_buffer_size, "could not prepare table rows");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

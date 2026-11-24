#pragma once

#include <plainroot/toolkit/model.h>

#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace plainroot::toolkit::model {

struct ModelField {
  std::string name;
  uint32_t value_type = 0;

  bool operator==(const ModelField&) const = default;
};
using ModelScalar =
    std::variant<std::string, bool, int64_t, uint64_t, double>;
struct ModelItem {
  ModelScalar key;
  std::vector<ModelScalar> fields;
};
struct ModelCollection {
  std::string name;
  uint32_t key_type = 0;
  std::vector<ModelField> fields;
  std::vector<ModelItem> items;
};

bool valid_utf8(std::string_view text) noexcept;
bool valid_identifier(std::string_view value) noexcept;

bool copy_model_collections(const plainroot_toolkit_model_collection_v1 *sources,
                            uint32_t source_count, std::vector<ModelCollection> *output,
                            std::string *error);
const ModelField *find_model_field(const ModelCollection *collection, std::string_view name) noexcept;
bool same_model_schema(const ModelCollection &left, const ModelCollection &right);
plainroot_toolkit_model_value_v1 model_value_view(const ModelScalar &value) noexcept;
void copy_error(char *buffer, size_t capacity, std::string_view error) noexcept;

bool widget_in_subtree(const plainroot_ui_widget *root, const plainroot_ui_widget *target);
plainroot_ui_widget *focused_widget_in_subtree(plainroot_ui_widget *root);
bool try_focus_subtree(plainroot_ui_widget *root, bool reverse);
void focus_adjacent_widget(plainroot_ui_widget *parent, plainroot_ui_widget *anchor);

plainroot_ui_result_v1 set_table_rows(plainroot_ui_widget *table, const ModelCollection &collection,
                                      std::span<const std::string_view> fields, std::string *error);

}  // namespace plainroot::toolkit::model

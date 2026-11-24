#include "model_collection_internal.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

namespace {

using namespace plainroot::toolkit::model;

struct Row {
  ModelItem item;
  plainroot_ui_widget *widget = nullptr;
  plainroot_toolkit_model_repeat_release_fn release = nullptr;
  void *lease = nullptr;

  ~Row() {
    if (lease != nullptr && release != nullptr) release(lease);
  }
};

using RowOwner = std::unique_ptr<Row>;
constexpr size_t no_row = std::numeric_limits<size_t>::max();

struct StagedRows {
  plainroot_ui_widget *box;
  std::vector<RowOwner> rows;

  ~StagedRows() {
    for (const auto &row : rows) {
      if (row == nullptr || row->widget == nullptr) continue;
      (void)plainroot_ui_widget_remove_child_v1(box, row->widget);
      (void)plainroot_ui_widget_destroy_subtree_v1(row->widget);
    }
  }
};

struct UpdateGuard {
  bool &busy;
  explicit UpdateGuard(bool &flag) : busy(flag) { busy = true; }
  ~UpdateGuard() { busy = false; }
};

struct RowFocus {
  size_t position = no_row;
  plainroot_ui_widget *widget = nullptr;
};

RowFocus capture_focus(const std::vector<RowOwner> &rows) {
  for (size_t index = 0; index < rows.size(); ++index)
    if (auto *widget = focused_widget_in_subtree(rows[index]->widget)) return {index, widget};
  return {};
}

void restore_focus(const std::vector<RowOwner> &old_rows, const std::vector<Row *> &next,
                   RowFocus focus, plainroot_ui_widget *parent, plainroot_ui_widget *box) {
  if (focus.position == no_row) return;
  const auto find_key = [&](size_t old_index) -> Row * {
    const auto &key = old_rows[old_index]->item.key;
    const auto found = std::ranges::find_if(next, [&](const Row *row) { return row->item.key == key; });
    return found == next.end() ? nullptr : *found;
  };
  if (auto *same = find_key(focus.position)) {
    if (same == old_rows[focus.position].get() &&
        plainroot_ui_widget_accessibility_perform_action_v1(
            focus.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK)
      return;
    if (try_focus_subtree(same->widget, false)) return;
  }
  for (size_t index = focus.position + 1; index < old_rows.size(); ++index)
    if (auto *row = find_key(index); row != nullptr && try_focus_subtree(row->widget, false)) return;
  for (size_t index = focus.position; index > 0; --index)
    if (auto *row = find_key(index - 1); row != nullptr && try_focus_subtree(row->widget, false)) return;
  focus_adjacent_widget(parent, box);
}

bool arrange_rows(plainroot_ui_widget *box, std::span<Row *const> attached, std::span<Row *const> desired) {
  const auto prefix = std::ranges::mismatch(attached, desired);
  for (auto entry = prefix.in1; entry != attached.end(); ++entry)
    if (plainroot_ui_widget_remove_child_v1(box, (*entry)->widget) != PLAINROOT_UI_RESULT_OK) return false;
  for (auto entry = prefix.in2; entry != desired.end(); ++entry)
    if (plainroot_ui_widget_add_child_v1(box, (*entry)->widget) != PLAINROOT_UI_RESULT_OK) return false;
  return true;
}

}  // namespace

struct plainroot_toolkit_model_repeat {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *focus_parent = nullptr;
  plainroot_ui_widget *box = nullptr;
  plainroot_toolkit_model_repeat_build_fn build = nullptr;
  plainroot_toolkit_model_repeat_release_fn release = nullptr;
  void *data = nullptr;
  ModelCollection required;
  std::optional<ModelCollection> schema;
  std::vector<RowOwner> rows;
  bool updating = false;
};

namespace {

plainroot_toolkit_result_v1 update_rows(plainroot_toolkit_model_repeat &repeat,
    ModelCollection &snapshot, std::string &error) {
  if (snapshot.name != repeat.required.name || snapshot.key_type != repeat.required.key_type ||
      (repeat.schema && !same_model_schema(*repeat.schema, snapshot))) {
    error = "repeat snapshots must match the collection name, key type, and established schema";
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  for (const auto &required : repeat.required.fields) {
    const auto *field = find_model_field(&snapshot, required.name);
    if (field == nullptr || field->value_type != required.value_type) {
      error = "repeat collection is missing required field '" + required.name + "' or has a different type";
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
  }

  std::vector<plainroot_toolkit_model_field_definition_v1> fields;
  fields.reserve(snapshot.fields.size());
  for (const auto &field : snapshot.fields)
    fields.push_back({sizeof(plainroot_toolkit_model_field_definition_v1), field.name.data(),
                      static_cast<uint32_t>(field.name.size()), field.value_type});
  const plainroot_toolkit_model_collection_v1 schema{sizeof(schema), snapshot.name.data(),
      static_cast<uint32_t>(snapshot.name.size()), snapshot.key_type, fields.data(),
      static_cast<uint32_t>(fields.size()), nullptr, 0};
  std::vector<plainroot_toolkit_model_value_v1> values;
  values.reserve(fields.size());
  StagedRows staged{repeat.box, {}};
  staged.rows.reserve(snapshot.items.size());
  std::vector<Row *> next;
  next.reserve(snapshot.items.size());
  std::vector<size_t> retained;
  retained.reserve(snapshot.items.size());
  std::vector<RowOwner> committed;
  committed.reserve(snapshot.items.size());
  for (auto &item : snapshot.items) {
    const auto existing = std::ranges::find_if(repeat.rows, [&](const RowOwner &row) {
      return row->item.key == item.key && row->item.fields == item.fields;
    });
    if (existing != repeat.rows.end()) {
      retained.push_back(static_cast<size_t>(existing - repeat.rows.begin()));
      next.push_back(existing->get());
      continue;
    }
    auto &row = staged.rows.emplace_back(std::make_unique<Row>());
    row->item = std::move(item);
    row->release = repeat.release;
    row->widget = plainroot_ui_box_create_v1(repeat.context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
    if (row->widget == nullptr) {
      error = "could not allocate a repeat row";
      return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
    }
    values.clear();
    for (const auto &value : row->item.fields) values.push_back(model_value_view(value));
    const plainroot_toolkit_model_item_v1 view{sizeof(view), model_value_view(row->item.key), values.data(),
                                              static_cast<uint32_t>(values.size())};
    const auto result = repeat.build(repeat.data, repeat.context, row->widget, &schema, &view, &row->lease);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      error = "repeat row builder rejected the snapshot";
      return result;
    }
    retained.push_back(no_row);
    next.push_back(row.get());
  }

  std::vector<Row *> attached;
  attached.reserve(repeat.rows.size() + staged.rows.size());
  for (const auto &row : repeat.rows) attached.push_back(row.get());
  const auto focus = capture_focus(repeat.rows);
  // Reserve the child vector by appending every validated new row before
  // detaching any old row. The final order fits in this existing capacity.
  for (const auto &row : staged.rows) {
    if (plainroot_ui_widget_add_child_v1(repeat.box, row->widget) != PLAINROOT_UI_RESULT_OK) {
      error = "could not stage new repeat rows";
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    attached.push_back(row.get());
  }
  if (!arrange_rows(repeat.box, attached, next)) {
    for (auto *row : attached) (void)plainroot_ui_widget_remove_child_v1(repeat.box, row->widget);
    for (const auto &row : repeat.rows) (void)plainroot_ui_widget_add_child_v1(repeat.box, row->widget);
    if (focus.widget != nullptr)
      (void)plainroot_ui_widget_accessibility_perform_action_v1(focus.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    error = "could not publish the repeat row order";
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  restore_focus(repeat.rows, next, focus, repeat.focus_parent, repeat.box);
  size_t staged_index = 0;
  for (const auto index : retained)
    committed.push_back(index == no_row ? std::move(staged.rows[staged_index++]) : std::move(repeat.rows[index]));
  for (const auto &row : repeat.rows)
    if (row != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(row->widget);
  repeat.rows = std::move(committed);
  if (!repeat.schema) {
    snapshot.items.clear();
    repeat.schema = std::move(snapshot);
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_model_repeat_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *focus_parent,
    const plainroot_toolkit_model_repeat_options_v1 *options,
    plainroot_toolkit_model_repeat **out_repeat) {
  if (out_repeat == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_repeat = nullptr;
  if (context == nullptr || options == nullptr || options->struct_size < sizeof(*options) ||
      options->build_row == nullptr || options->collection_utf8 == nullptr ||
      options->collection_length == 0 || options->collection_length > 128 ||
      (options->key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT &&
       options->key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_I64 &&
       options->key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_U64) ||
      !std::isfinite(options->spacing) || options->spacing < 0 || options->spacing > 256 ||
      !std::isfinite(options->flex_weight) || options->flex_weight < 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    const std::string_view name(options->collection_utf8, options->collection_length);
    if (!valid_identifier(name)) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    auto repeat = std::make_unique<plainroot_toolkit_model_repeat>();
    repeat->context = context;
    repeat->focus_parent = focus_parent;
    repeat->build = options->build_row;
    repeat->release = options->release_row_data;
    repeat->data = options->user_data;
    repeat->required.name = name;
    repeat->required.key_type = options->key_type;
    if (options->required_field_count != 0) {
      const plainroot_toolkit_model_collection_v1 schema{sizeof(schema), name.data(),
          options->collection_length, options->key_type, options->required_fields,
          options->required_field_count, nullptr, 0};
      std::vector<ModelCollection> parsed;
      std::string error;
      if (!copy_model_collections(&schema, 1, &parsed, &error)) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      repeat->required = std::move(parsed.front());
    }
    repeat->box = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, options->spacing, options->flex_weight);
    if (repeat->box == nullptr) return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
    *out_repeat = repeat.release();
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_ui_widget *plainroot_toolkit_model_repeat_get_root_v1(
    const plainroot_toolkit_model_repeat *repeat) {
  return repeat == nullptr ? nullptr : repeat->box;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_model_repeat_set_collection_v1(
    plainroot_toolkit_model_repeat *repeat, const plainroot_toolkit_model_collection_v1 *collection,
    char *error_buffer, size_t error_buffer_size) {
  copy_error(error_buffer, error_buffer_size, {});
  if (repeat == nullptr || collection == nullptr || repeat->updating) {
    copy_error(error_buffer, error_buffer_size, "invalid or reentrant repeat update");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  const UpdateGuard update(repeat->updating);
  try {
    std::vector<ModelCollection> snapshots;
    std::string error;
    if (!copy_model_collections(collection, 1, &snapshots, &error)) {
      copy_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
    const auto result = update_rows(*repeat, snapshots.front(), error);
    copy_error(error_buffer, error_buffer_size, error);
    return result;
  } catch (const std::bad_alloc &) {
    copy_error(error_buffer, error_buffer_size, "could not allocate the repeat snapshot");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    copy_error(error_buffer, error_buffer_size, "could not prepare the repeat snapshot");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" void plainroot_toolkit_model_repeat_release_v1(plainroot_toolkit_model_repeat *repeat) {
  delete repeat;
}

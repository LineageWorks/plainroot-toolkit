#include <plainroot/toolkit/model.h>
#include <plainroot/ui/theme.h>

#include <array>
#include <iostream>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <utility>

namespace {

constexpr std::array fields{
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "title", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
    plainroot_toolkit_model_field_definition_v1{sizeof(plainroot_toolkit_model_field_definition_v1),
        "checked", 7, PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL},
};

struct ModelRow {
  std::array<plainroot_toolkit_model_value_v1, 2> values{};
  uint64_t key = 0;

  ModelRow(uint64_t identity, std::string_view title, bool checked = false) : key(identity) {
    values[0].struct_size = sizeof(values[0]);
    values[0].value_type = PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT;
    values[0].value.text = {title.data(), static_cast<uint32_t>(title.size())};
    values[1].struct_size = sizeof(values[1]);
    values[1].value_type = PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL;
    values[1].value.boolean = checked;
  }

  plainroot_toolkit_model_item_v1 descriptor() const {
    plainroot_toolkit_model_value_v1 identity{};
    identity.struct_size = sizeof(identity);
    identity.value_type = PLAINROOT_TOOLKIT_MODEL_VALUE_U64;
    identity.value.u64 = key;
    return {sizeof(plainroot_toolkit_model_item_v1), identity, values.data(), values.size()};
  }
};

struct State {
  unsigned built = 0;
  unsigned released = 0;
  uint64_t updated_key = 0;
  bool checked = false;
  uint64_t activated_key = 0;
};

struct EventData {
  State &state;
  uint64_t key;
};

plainroot_toolkit_result_v1 build_row(void *data, plainroot_ui_context *context, plainroot_ui_widget *row,
    const plainroot_toolkit_model_collection_v1 *schema, const plainroot_toolkit_model_item_v1 *item,
    void **out_data) {
  if (schema->field_count != fields.size() || item->field_count != fields.size() ||
      item->key.value_type != PLAINROOT_TOOLKIT_MODEL_VALUE_U64) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  auto &state = *static_cast<State *>(data);
  auto *lease = new (std::nothrow) EventData{state, item->key.value.u64};
  if (!lease) return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  *out_data = lease;
  ++state.built;
  const auto title = item->fields[0].value.text;
  auto *label = plainroot_ui_label_create_v1(context, title.data, title.size, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
  if (plainroot_ui_widget_add_child_v1(row, label) != PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  // This fixture can reject a partially built row to exercise rollback.
  if (std::string_view(title.data, title.size) == "Rejected") return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  auto *check = plainroot_ui_checkbox_create_v1(context, "Pin", 3, item->fields[1].value.boolean, 0,
      [](void *value, plainroot_ui_widget *widget) {
        auto &event = *static_cast<EventData *>(value);
        uint32_t checked = 0;
        if (plainroot_ui_checkbox_get_checked_v1(widget, &checked) == PLAINROOT_UI_RESULT_OK) {
          event.state.updated_key = event.key;
          event.state.checked = checked != 0;
        }
      }, lease);
  auto *open = plainroot_ui_button_create_v1(context, "Open", 4, 0,
      [](void *value, plainroot_ui_widget *) {
        auto &event = *static_cast<EventData *>(value);
        event.state.activated_key = event.key;
      }, lease);
  return plainroot_ui_widget_add_child_v1(row, check) == PLAINROOT_UI_RESULT_OK &&
         plainroot_ui_widget_add_child_v1(row, open) == PLAINROOT_UI_RESULT_OK
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
}

using Context = std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>;
using Repeat = std::unique_ptr<plainroot_toolkit_model_repeat, decltype(&plainroot_toolkit_model_repeat_release_v1)>;

Context make_context(bool rtl) {
  const auto *language = rtl ? "ar" : "en";
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language;
  auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (!fonts) return {nullptr, plainroot_ui_context_destroy};
  plainroot_ui_context_options_v5 options{};
  options.struct_size = sizeof(options);
  options.base.struct_size = sizeof(options.base);
  options.base.base.struct_size = sizeof(options.base.base);
  options.base.base.base.struct_size = sizeof(options.base.base.base);
  auto &base = options.base.base.base.base;
  base.struct_size = sizeof(base);
  base.language = language;
  base.text_direction = rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  auto *context = plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options);
  plainroot_toolkit_font_set_destroy(fonts);
  return {context, plainroot_ui_context_destroy};
}

plainroot_ui_widget *child(const plainroot_ui_widget *parent, size_t index) {
  const plainroot_ui_widget *result = nullptr;
  if (plainroot_ui_widget_accessibility_child_at_v1(parent, index, &result) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return const_cast<plainroot_ui_widget *>(result);
}

bool state(const plainroot_ui_widget *widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag) != 0;
}

bool perform(plainroot_ui_widget *widget, uint32_t action) {
  return plainroot_ui_widget_accessibility_perform_action_v1(widget, action) == PLAINROOT_UI_RESULT_OK;
}

bool layout(plainroot_ui_context *context, float width, float height) {
  const plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, width, height};
  return plainroot_ui_context_layout_v1(context, &bounds) == PLAINROOT_UI_RESULT_OK;
}

bool key(plainroot_ui_context *context, uint32_t code) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.key = code;
    event.type = type;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool check(bool condition, std::string_view task) {
  if (!condition) std::cerr << "Toolkit model repeat: " << task << '\n';
  return condition;
}

bool test_repeat(bool rtl) {
  State events;
  Repeat repeat(nullptr, plainroot_toolkit_model_repeat_release_v1);
  auto context = make_context(rtl);
  if (!context) return check(false, "create a UI context");
  auto *root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  auto *before = plainroot_ui_button_create_v1(context.get(), "Before", 6, 0, nullptr, nullptr);
  auto *after = plainroot_ui_button_create_v1(context.get(), "After", 5, 0, nullptr, nullptr);
  const plainroot_toolkit_model_repeat_options_v1 options{sizeof(options), "tasks", 5,
      PLAINROOT_TOOLKIT_MODEL_VALUE_U64, fields.data(), fields.size(), 8, 0, build_row,
      [](void *data) {
        std::unique_ptr<EventData> lease(static_cast<EventData *>(data));
        ++lease->state.released;
      }, &events};
  plainroot_toolkit_model_repeat *raw = nullptr;
  if (!check(plainroot_toolkit_model_repeat_create_v1(context.get(), root, &options, &raw) ==
             PLAINROOT_TOOLKIT_RESULT_OK, "create a detached repeat")) return false;
  repeat.reset(raw);
  auto *box = plainroot_toolkit_model_repeat_get_root_v1(raw);
  if (!check(plainroot_ui_widget_add_child_v1(root, before) == PLAINROOT_UI_RESULT_OK &&
             plainroot_ui_widget_add_child_v1(root, box) == PLAINROOT_UI_RESULT_OK &&
             plainroot_ui_widget_add_child_v1(root, after) == PLAINROOT_UI_RESULT_OK &&
             plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK,
             "attach repeat between the surrounding controls")) return false;

  const ModelRow alpha(10, "Alpha"), beta(20, "Beta"), gamma(30, "Gamma");
  const ModelRow renamed(20, "Beta updated"), delta(40, "Delta"), rejected(50, "Rejected");
  std::array<char, 160> error{};
  auto missing = fields;
  missing[1].name_utf8 = "enabled";
  auto incomplete_schema = plainroot_toolkit_model_collection_v1{sizeof(plainroot_toolkit_model_collection_v1),
      "tasks", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_U64, missing.data(), missing.size(), nullptr, 0};
  if (!check(plainroot_toolkit_model_repeat_set_collection_v1(raw, &incomplete_schema, error.data(), error.size()) ==
                 PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
             std::string_view(error.data()).contains("required field") && child(box, 0) == nullptr,
             "require the template projection even for an empty first snapshot")) return false;
  const auto apply = [&](std::span<const plainroot_toolkit_model_item_v1> rows) {
    const plainroot_toolkit_model_collection_v1 value{sizeof(value), "tasks", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_U64,
        fields.data(), fields.size(), rows.data(), static_cast<uint32_t>(rows.size())};
    return plainroot_toolkit_model_repeat_set_collection_v1(raw, &value, error.data(), error.size()) ==
        PLAINROOT_TOOLKIT_RESULT_OK;
  };
  const std::array initial{alpha.descriptor(), beta.descriptor(), gamma.descriptor()};
  if (!check(apply(initial) && events.built == 3, "mount the first keyed snapshot")) return false;
  auto *beta_row = child(box, 1);
  auto *beta_pin = child(beta_row, 1);
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  constexpr auto checked = PLAINROOT_UI_WIDGET_STATE_CHECKED;
  if (!check(layout(context.get(), 390, 844) && perform(beta_pin, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) &&
             key(context.get(), PLAINROOT_UI_KEY_SPACE) && state(beta_pin, checked) && events.checked &&
             events.updated_key == 20, "activate a keyed checkbox")) return false;

  const std::array reordered{beta.descriptor(), alpha.descriptor(), gamma.descriptor()};
  if (!check(apply(reordered) && child(box, 0) == beta_row && state(beta_pin, focused) && state(beta_pin, checked) &&
             events.built == 3 && events.released == 0, "retain native row identity and selection across reorder"))
    return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context.get(), &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto &[width, height] : {std::pair{390, 844}, {768, 1024}, {1366, 768}})
      if (!check(layout(context.get(), width, height) && state(beta_pin, focused) && state(beta_pin, checked),
                 "retain focused selection across theme and size changes")) return false;
  }
  if (!check(key(context.get(), PLAINROOT_UI_KEY_TAB) && state(child(beta_row, 2), focused) &&
             key(context.get(), PLAINROOT_UI_KEY_ENTER) && events.activated_key == 20,
             "dispatch the same row key after reordering")) return false;

  const std::array updated{renamed.descriptor(), alpha.descriptor(), gamma.descriptor()};
  if (!check(apply(updated) && child(box, 0) != beta_row && state(child(child(box, 0), 1), focused) &&
             events.built == 4 && events.released == 1, "rebuild a changed row and focus the same key")) return false;
  auto *updated_row = child(box, 0);
  const std::array invalid{delta.descriptor(), rejected.descriptor()};
  if (!check(!apply(invalid) && std::string_view(error.data()).contains("row builder") &&
             child(box, 0) == updated_row && state(child(updated_row, 1), focused) &&
             events.built == 6 && events.released == 3, "roll back a partial row build and release its leases"))
    return false;
  const std::array duplicates{alpha.descriptor(), alpha.descriptor()};
  if (!check(!apply(duplicates) && std::string_view(error.data()).contains("duplicate") &&
             child(box, 0) == updated_row && state(child(updated_row, 1), focused),
             "reject a duplicate key without touching the view")) return false;
  std::swap(missing[0], missing[1]);
  if (!check(plainroot_toolkit_model_repeat_set_collection_v1(raw, &incomplete_schema, error.data(), error.size()) ==
                 PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
             std::string_view(error.data()).contains("established schema") &&
             child(box, 0) == updated_row && state(child(updated_row, 1), focused),
             "preserve the declared schema and focus after a failed update")) return false;

  const std::array remaining{alpha.descriptor(), gamma.descriptor()};
  const std::array last{alpha.descriptor()};
  if (!check(apply(remaining) && state(child(child(box, 0), 1), focused),
             "focus the next row in the old order after deletion")) return false;
  if (!check(perform(child(child(box, 1), 1), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) &&
             apply(last) && state(child(child(box, 0), 1), focused),
             "focus the previous surviving row when the last row is deleted")) return false;
  if (!check(apply({}) && child(box, 0) == nullptr && state(after, focused),
             "focus the adjacent control when every row is removed")) return false;
  if (!check(apply(last), "publish another snapshot after clearing the repeat")) return false;
  context.reset();
  repeat.reset();
  return check(events.released == events.built, "release each row lease after widget teardown");
}

}  // namespace

int main() {
  return test_repeat(false) && test_repeat(true) ? 0 : 1;
}

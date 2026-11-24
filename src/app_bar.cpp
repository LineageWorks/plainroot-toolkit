#include "app_bar_actions.hpp"

#include <plainroot/ui/style.h>

#include <array>
#include <memory>
#include <new>
#include <string>

struct plainroot_toolkit_app_bar {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *row = nullptr;
  plainroot_ui_widget *title = nullptr;
  std::string title_text;
  struct Action { uint32_t id = 0; plainroot_ui_widget* widget = nullptr; };
  std::array<Action, 3> actions{};
};

namespace {
using Tree = std::unique_ptr<plainroot_ui_widget,
    decltype(&plainroot_ui_widget_destroy_subtree_v1)>;
Tree own(plainroot_ui_widget* widget) {
  return {widget, plainroot_ui_widget_destroy_subtree_v1};
}
float spacing(plainroot_ui_context* context, uint32_t token, float fallback) {
  float value = fallback;
  (void)plainroot_ui_context_spacing_v2(context, token, &value);
  return value;
}
bool add_child(plainroot_ui_widget* parent, Tree& child) {
  if (child == nullptr || plainroot_ui_widget_add_child_v1(parent, child.get()) !=
                              PLAINROOT_UI_RESULT_OK) return false;
  child.release();
  return true;
}

plainroot_toolkit_result_v1 replace_actions(
    plainroot_toolkit_app_bar* bar,
    const plainroot_toolkit_app_bar_action_v2* leading,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (!plainroot::toolkit::valid_app_bar_actions(leading, actions, count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  auto row = own(plainroot_ui_box_create_v1(
      bar->context, PLAINROOT_UI_AXIS_HORIZONTAL,
      spacing(bar->context, PLAINROOT_UI_SPACE_2, 8), 0.0F));
  if (!row) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  std::array<plainroot_toolkit_app_bar::Action, 3> replacements{};
  size_t slot = 0;
  const auto add_action = [&](const plainroot_toolkit_app_bar_action_v2& action) {
    auto button = own(plainroot_ui_icon_button_create_v1(
        bar->context, action.icon, action.accessible_name_utf8,
        action.accessible_name_length, 0.0F, action.activated, action.user_data));
    if (!button || plainroot_ui_widget_set_enabled_v1(button.get(), action.enabled) !=
                       PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_tooltip_v1(button.get(), action.accessible_name_utf8,
                                           action.accessible_name_length) != PLAINROOT_UI_RESULT_OK)
      return false;
    replacements[slot++] = {action.action_id, button.get()};
    return add_child(row.get(), button);
  };
  if (leading != nullptr && !add_action(*leading)) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  auto title = own(plainroot_ui_label_create_v1(
      bar->context, bar->title_text.data(), static_cast<uint32_t>(bar->title_text.size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 1.0F));
  auto* title_widget = title.get();
  if (!title || plainroot_ui_label_set_typography_v1(title.get(), PLAINROOT_UI_LABEL_TITLE_LARGE) !=
                    PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (!add_child(row.get(), title)) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  for (uint32_t index = 0; index < count; ++index)
    if (!add_action(actions[index])) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

  uint32_t focused_id = 0;
  for (const auto& old : bar->actions) {
    if (old.widget == nullptr) continue;
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(old.widget, &info) == PLAINROOT_UI_RESULT_OK &&
        (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0) focused_id = old.id;
  }
  auto* previous = bar->row;
  if (previous != nullptr && plainroot_ui_widget_remove_child_v1(bar->root, previous) !=
                                 PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (plainroot_ui_widget_add_child_v1(bar->root, row.get()) != PLAINROOT_UI_RESULT_OK) {
    if (previous != nullptr) (void)plainroot_ui_widget_add_child_v1(bar->root, previous);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  bar->row = row.release();
  bar->title = title_widget;
  bar->actions = replacements;
  if (previous != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(previous);
  for (const auto& action : replacements)
    if (focused_id != 0 && action.id == focused_id)
      (void)plainroot_ui_widget_accessibility_perform_action_v1(
          action.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
} // namespace

namespace plainroot::toolkit {
void focus_app_bar_action_internal(plainroot_toolkit_app_bar* bar, uint32_t id) {
  if (auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id))
    (void)plainroot_ui_widget_accessibility_perform_action_v1(action, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

bool app_bar_action_focused_internal(plainroot_toolkit_app_bar* bar,
                                     uint32_t id) {
  const auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id);
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return action != nullptr && plainroot_ui_widget_accessibility_v1(action, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool set_app_bar_menu_anchor_internal(plainroot_toolkit_app_bar* bar,
                                      uint32_t id,
                                      plainroot_ui_widget* menu) {
  auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id);
  return action != nullptr && plainroot_ui_menu_set_anchor_v1(menu, action) == PLAINROOT_UI_RESULT_OK;
}

plainroot_toolkit_result_v1 configure_app_bar_internal(
    plainroot_toolkit_app_bar* bar, const char* title, uint32_t length,
    const plainroot_toolkit_app_bar_action_v2* leading,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  try {
    std::string replacement(title, length);
    bar->title_text.swap(replacement);
    struct Rollback {
      std::string& current;
      std::string& old;
      bool committed = false;
      ~Rollback() { if (!committed) current.swap(old); }
    } rollback{bar->title_text, replacement};
    const auto result = replace_actions(bar, leading, actions, count);
    rollback.committed = result == PLAINROOT_TOOLKIT_RESULT_OK;
    return result;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}
} // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_create_v1(
    plainroot_ui_context* context, const plainroot_toolkit_app_bar_options_v1* options,
    plainroot_toolkit_app_bar** out_app_bar) {
  if (out_app_bar == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_app_bar = nullptr;
  if (context == nullptr || options == nullptr || options->struct_size < sizeof(*options) ||
      options->title_utf8 == nullptr || options->title_length == 0 || options->action_count > 2 ||
      (options->action_count != 0 && options->actions == nullptr))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::array<plainroot_toolkit_app_bar_action_v2, 2> actions{};
  for (uint32_t i = 0; i < options->action_count; ++i) {
    const auto& action = options->actions[i];
    if (action.struct_size < sizeof(action)) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    actions[i] = {sizeof(actions[i]), i + 1, action.icon, action.accessible_name_utf8,
                  action.accessible_name_length, 1, action.activated, action.user_data};
  }
  if (!plainroot::toolkit::valid_app_bar_actions(nullptr, actions.data(), options->action_count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    auto bar = std::make_unique<plainroot_toolkit_app_bar>();
    bar->context = context;
    bar->title_text.assign(options->title_utf8, options->title_length);
    const float horizontal = spacing(context, PLAINROOT_UI_SPACE_4, 16);
    const float vertical = spacing(context, PLAINROOT_UI_SPACE_2, 8);
    auto root = own(plainroot_ui_padding_create_v1(
        context, horizontal, vertical, horizontal, vertical, 0));
    if (!root) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    if (plainroot_ui_widget_set_minimum_size_v1(root.get(), 0, 64) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_surface_color_role_v1(root.get(), PLAINROOT_UI_COLOR_SURFACE_V3) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_corner_radius_v1(root.get(), 0) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_style_classes_v1(root.get(), "app-bar", 7) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    bar->root = root.get();
    const auto result = replace_actions(bar.get(), nullptr, actions.data(), options->action_count);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    root.release();
    *out_app_bar = bar.release();
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" void plainroot_toolkit_app_bar_destroy(plainroot_toolkit_app_bar* bar) { delete bar; }
extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_widget_v1(
    const plainroot_toolkit_app_bar* bar) { return bar == nullptr ? nullptr : bar->root; }

extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_action_v1(
    const plainroot_toolkit_app_bar* bar, uint32_t action_id) {
  if (bar == nullptr || action_id == 0) return nullptr;
  for (const auto& action : bar->actions)
    if (action.id == action_id) return action.widget;
  return nullptr;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_title_v1(
    plainroot_toolkit_app_bar* bar, const char* title, uint32_t length) {
  if (bar == nullptr || title == nullptr || length == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::string replacement(title, length);
    if (plainroot_ui_widget_set_text_v1(bar->title, title, length) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    bar->title_text.swap(replacement);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_actions_v2(
    plainroot_toolkit_app_bar* bar,
    const plainroot_toolkit_app_bar_action_v2* navigation_action,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (bar == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try { return replace_actions(bar, navigation_action, actions, count); }
  catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

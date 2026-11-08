#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <string>
#include <vector>

namespace plainroot::toolkit {

void toggle_navigation_menu(void* data, plainroot_ui_widget* action);

void focus_app_bar_action_internal(plainroot_toolkit_app_bar* bar, uint32_t id);
bool app_bar_action_focused_internal(plainroot_toolkit_app_bar* bar,
                                     uint32_t action_id);
bool set_app_bar_menu_anchor_internal(plainroot_toolkit_app_bar* bar,
                                      uint32_t action_id,
                                      plainroot_ui_widget* menu);

plainroot_toolkit_result_v1 configure_app_bar_internal(
    plainroot_toolkit_app_bar* bar, const char* title, uint32_t length,
    const plainroot_toolkit_app_bar_action_v2* leading,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count);

inline bool valid_app_bar_action(const plainroot_toolkit_app_bar_action_v2& action) {
  return action.struct_size >= sizeof(action) && action.action_id != 0 &&
      action.icon >= PLAINROOT_UI_ICON_ADD && action.icon <= PLAINROOT_UI_ICON_SETTINGS &&
      action.accessible_name_utf8 != nullptr && action.accessible_name_length != 0 &&
      action.enabled <= 1 && action.activated != nullptr;
}

inline bool valid_app_bar_actions(const plainroot_toolkit_app_bar_action_v2* leading,
                                  const plainroot_toolkit_app_bar_action_v2* actions,
                                  uint32_t count) {
  if (count > 2 || (count != 0 && actions == nullptr) ||
      (leading != nullptr && !valid_app_bar_action(*leading))) return false;
  for (uint32_t i = 0; i < count; ++i) {
    if (!valid_app_bar_action(actions[i]) ||
        (leading != nullptr && actions[i].action_id == leading->action_id)) return false;
    for (uint32_t previous = 0; previous < i; ++previous)
      if (actions[i].action_id == actions[previous].action_id) return false;
  }
  return true;
}

inline bool valid_navigation_menu(
    const plainroot_toolkit_navigation_menu_v1& menu) {
  return menu.struct_size >= sizeof(menu) && menu.action_id != 0 &&
      menu.action_id != UINT32_MAX &&
      menu.icon >= PLAINROOT_UI_ICON_ADD &&
      menu.icon <= PLAINROOT_UI_ICON_SETTINGS &&
      menu.accessible_name_utf8 != nullptr &&
      menu.accessible_name_length != 0 && menu.enabled <= 1 &&
      menu.menu != nullptr;
}

struct OwnedAppBarAction {
  plainroot_toolkit_app_bar_action_v2 value{};
  std::string label;

  explicit OwnedAppBarAction(const plainroot_toolkit_app_bar_action_v2& source)
      : value(source), label(source.accessible_name_utf8, source.accessible_name_length) {}
  plainroot_toolkit_app_bar_action_v2 descriptor() const {
    auto result = value;
    result.accessible_name_utf8 = label.data();
    result.accessible_name_length = static_cast<uint32_t>(label.size());
    return result;
  }
};

struct OwnedNavigationMenu {
  uint32_t action_id = 0;
  uint32_t icon = 0;
  uint32_t enabled = 0;
  std::string label;
  plainroot_ui_widget* menu = nullptr;

  explicit OwnedNavigationMenu(
      const plainroot_toolkit_navigation_menu_v1& source)
      : action_id(source.action_id), icon(source.icon), enabled(source.enabled),
        label(source.accessible_name_utf8, source.accessible_name_length),
        menu(source.menu) {}

  plainroot_toolkit_app_bar_action_v2 descriptor() const {
    return {sizeof(plainroot_toolkit_app_bar_action_v2), action_id, icon,
            label.data(), static_cast<uint32_t>(label.size()), enabled,
            toggle_navigation_menu, menu};
  }
};

inline std::array<plainroot_toolkit_app_bar_action_v2, 2> action_descriptors(
    const std::vector<OwnedAppBarAction>& owned) {
  std::array<plainroot_toolkit_app_bar_action_v2, 2> result{};
  for (size_t i = 0; i < owned.size(); ++i) result[i] = owned[i].descriptor();
  return result;
}

} // namespace plainroot::toolkit

#pragma once

#include "internal.hpp"
#include "app_bar_actions.hpp"

#include <optional>
#include <string>
#include <vector>

struct plainroot_toolkit_navigation_host {
  struct Destination {
    uint32_t id = 0;
    int32_t value = 0;
    std::string label;
    plainroot_ui_widget* widget = nullptr;
    plainroot_ui_widget* page_scroll = nullptr;
    std::vector<plainroot::toolkit::OwnedAppBarAction> actions;
    std::optional<plainroot::toolkit::OwnedNavigationMenu> menu;
  };
  plainroot_ui_context *context = nullptr;
  plainroot_toolkit_app_bar *app_bar = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *body = nullptr;
  plainroot_ui_widget *content = nullptr;
  plainroot_ui_widget *content_padding = nullptr;
  plainroot_ui_widget *modal_panel = nullptr;
  plainroot_ui_widget *drawer_viewport = nullptr;
  plainroot_ui_widget *drawer = nullptr;
  plainroot_ui_widget *views = nullptr;
  plainroot_toolkit_window *attached_window = nullptr;
  std::vector<Destination> destinations;
  uint32_t active_id = 0;
  uint32_t presentation = PLAINROOT_TOOLKIT_NAVIGATION_DRAWER;
  bool adaptive = false;
  bool compact_content_padding = false;
  bool modal_open = false;
  std::string application_title;
  std::string open_navigation_label;
  std::string close_navigation_label;
  bool changing_selection = false;
  bool has_navigation_transition = false;
  plainroot_ui_transition_options_v1 navigation_transition{};
  std::optional<plainroot::toolkit::OwnedAppBarAction> navigation_action;
  std::optional<plainroot::toolkit::OwnedAppBarAction> global_action;
  std::optional<plainroot::toolkit::OwnedNavigationMenu> global_menu;
};


namespace plainroot::toolkit {
inline constexpr uint32_t kNavigationMenuActionId = UINT32_MAX;
plainroot_toolkit_result_v1 configure_navigation_bar(
    plainroot_toolkit_navigation_host* host, const char* title, uint32_t length,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count,
    uint32_t presentation, uint32_t destination_id);
bool app_bar_action_focused_internal(plainroot_toolkit_app_bar* bar,
                                     uint32_t action_id);
bool set_app_bar_menu_anchor_internal(plainroot_toolkit_app_bar* bar,
                                      uint32_t action_id,
                                      plainroot_ui_widget* menu);
void close_navigation_menus(plainroot_toolkit_navigation_host* host);
plainroot_toolkit_result_v1 update_navigation_presentation(
    plainroot_toolkit_navigation_host* host, uint32_t width);
void close_navigation_drawer(plainroot_toolkit_navigation_host* host);
void destroy_navigation_presentation(plainroot_toolkit_navigation_host* host);
} // namespace plainroot::toolkit

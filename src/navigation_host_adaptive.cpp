#include "navigation_host_internal.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <new>

namespace {
constexpr uint32_t kCompactBreakpoint = 600;
constexpr uint32_t kExpandedBreakpoint = 840;
constexpr uint32_t kNavigationRailWidth = 192;
constexpr uint32_t kNavigationDrawerWidth = 256;
constexpr uint32_t kModalNavigationPreferredWidth = 360;
constexpr float kCompactContentInset = 16.0F;
constexpr float kWideContentInset = 24.0F;

using Tree = std::unique_ptr<plainroot_ui_widget,
    decltype(&plainroot_ui_widget_destroy_subtree_v1)>;
Tree own(plainroot_ui_widget* widget) {
  return {widget, plainroot_ui_widget_destroy_subtree_v1};
}
bool append(plainroot_ui_widget* parent, Tree& child) {
  if (!child || plainroot_ui_widget_add_child_v1(parent, child.get()) != PLAINROOT_UI_RESULT_OK)
    return false;
  child.release();
  return true;
}
plainroot_toolkit_result_v1 refresh(plainroot_toolkit_navigation_host* host) {
  auto* window = host->attached_window;
  if (window == nullptr || window->closed || !window->configured)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  std::array<char, 256> error{};
  return plainroot::toolkit::request_window_ui_refresh(window, error.data(), error.size());
}
void drawer_dismissed(void* data, uint32_t) {
  auto* host = static_cast<plainroot_toolkit_navigation_host*>(data);
  host->modal_open = false;
  plainroot::toolkit::focus_app_bar_action_internal(
      host->app_bar, plainroot::toolkit::kNavigationMenuActionId);
}
void menu_activated(void* data, plainroot_ui_widget*) {
  (void)plainroot_toolkit_navigation_host_set_drawer_open_v1(
      static_cast<plainroot_toolkit_navigation_host*>(data), 1);
}
void close_activated(void* data, plainroot_ui_widget*) {
  auto* host = static_cast<plainroot_toolkit_navigation_host*>(data);
  (void)plainroot_ui_context_dismiss_modal_v1(host->context);
}

bool create_modal_panel(plainroot_toolkit_navigation_host* host) {
  auto panel = own(plainroot_ui_box_create_v1(host->context, PLAINROOT_UI_AXIS_VERTICAL, 8, 1));
  auto header = own(plainroot_ui_box_create_v1(host->context, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0));
  auto title = own(plainroot_ui_label_create_v1(host->context, host->application_title.data(),
      static_cast<uint32_t>(host->application_title.size()), PLAINROOT_UI_COLOR_ON_SURFACE_V3, 1));
  auto close = own(plainroot_ui_icon_button_create_v1(host->context, PLAINROOT_UI_ICON_CLOSE,
      host->close_navigation_label.data(), static_cast<uint32_t>(host->close_navigation_label.size()),
      0, close_activated, host));
  if (!panel || !header || !title || !close) return false;
  if (plainroot_ui_widget_set_tooltip_v1(close.get(), host->close_navigation_label.data(),
          static_cast<uint32_t>(host->close_navigation_label.size())) != PLAINROOT_UI_RESULT_OK ||
      !append(header.get(), title) || !append(header.get(), close) || !append(panel.get(), header)) {
    return false;
  }
  host->modal_panel = panel.release();
  return true;
}

bool update_content_padding(plainroot_toolkit_navigation_host* host,
                            bool compact) {
  if (host == nullptr || host->content == nullptr ||
      host->content_padding == nullptr || host->views == nullptr)
    return false;
  if (host->compact_content_padding == compact) return true;

  const float horizontal = compact ? kCompactContentInset : kWideContentInset;
  auto replacement = own(plainroot_ui_padding_create_v1(
      host->context, horizontal, 16.0F, horizontal, 16.0F, 1.0F));
  if (!replacement) return false;

  auto* const previous = host->content_padding;
  if (plainroot_ui_widget_remove_child_v1(previous, host->views) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  if (plainroot_ui_widget_remove_child_v1(host->content, previous) !=
      PLAINROOT_UI_RESULT_OK) {
    (void)plainroot_ui_widget_add_child_v1(previous, host->views);
    return false;
  }
  if (plainroot_ui_widget_add_child_v1(host->content, replacement.get()) !=
      PLAINROOT_UI_RESULT_OK) {
    (void)plainroot_ui_widget_add_child_v1(host->content, previous);
    (void)plainroot_ui_widget_add_child_v1(previous, host->views);
    return false;
  }
  if (plainroot_ui_widget_add_child_v1(replacement.get(), host->views) !=
      PLAINROOT_UI_RESULT_OK) {
    (void)plainroot_ui_widget_remove_child_v1(host->content, replacement.get());
    (void)plainroot_ui_widget_add_child_v1(host->content, previous);
    (void)plainroot_ui_widget_add_child_v1(previous, host->views);
    return false;
  }

  host->content_padding = replacement.release();
  host->compact_content_padding = compact;
  (void)plainroot_ui_widget_destroy_subtree_v1(previous);
  return true;
}
} // namespace

namespace plainroot::toolkit {
plainroot_toolkit_result_v1 configure_navigation_bar(
    plainroot_toolkit_navigation_host* host, const char* title, uint32_t length,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count,
    uint32_t presentation, uint32_t destination_id) {
  const auto destination = std::find_if(
      host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto& item) { return item.id == destination_id; });
  if (destination_id != 0 && destination == host->destinations.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const uint32_t required_trailing_count = count +
      static_cast<uint32_t>(host->global_action.has_value()) +
      static_cast<uint32_t>(host->global_menu.has_value()) +
      static_cast<uint32_t>(destination != host->destinations.end() &&
                            destination->menu.has_value());
  if (required_trailing_count > 2)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  close_navigation_menus(host);
  if (host->global_menu.has_value())
    (void)plainroot_ui_menu_set_anchor_v1(host->global_menu->menu, nullptr);
  for (auto& item : host->destinations)
    if (item.menu.has_value())
      (void)plainroot_ui_menu_set_anchor_v1(item.menu->menu, nullptr);

  const bool menu = host->adaptive && presentation == PLAINROOT_TOOLKIT_NAVIGATION_MODAL;
  const auto leading = menu
      ? plainroot_toolkit_app_bar_action_v2{sizeof(plainroot_toolkit_app_bar_action_v2),
          kNavigationMenuActionId, PLAINROOT_UI_ICON_MENU, host->open_navigation_label.data(),
          static_cast<uint32_t>(host->open_navigation_label.size()), 1, menu_activated, host}
      : host->navigation_action.has_value() ? host->navigation_action->descriptor()
                                            : plainroot_toolkit_app_bar_action_v2{};
  const auto* action = menu || host->navigation_action.has_value() ? &leading : nullptr;
  std::array<plainroot_toolkit_app_bar_action_v2, 2> trailing{};
  uint32_t trailing_count = 0;
  if (host->global_action.has_value())
    trailing[trailing_count++] = host->global_action->descriptor();
  if (host->global_menu.has_value())
    trailing[trailing_count++] = host->global_menu->descriptor();
  for (uint32_t index = 0; index < count; ++index)
    trailing[trailing_count++] = actions[index];
  if (destination != host->destinations.end() && destination->menu.has_value())
    trailing[trailing_count++] = destination->menu->descriptor();
  const auto result = title != nullptr
      ? configure_app_bar_internal(host->app_bar, title, length, action,
                                   trailing.data(), trailing_count)
      : plainroot_toolkit_app_bar_set_actions_v2(host->app_bar, action,
                                                trailing.data(), trailing_count);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    if (host->global_menu.has_value())
      (void)set_app_bar_menu_anchor_internal(
          host->app_bar, host->global_menu->action_id,
          host->global_menu->menu);
    for (const auto& item : host->destinations)
      if (item.id == host->active_id && item.menu.has_value())
        (void)set_app_bar_menu_anchor_internal(
            host->app_bar, item.menu->action_id, item.menu->menu);
    return result;
  }
  if ((host->global_menu.has_value() &&
       !set_app_bar_menu_anchor_internal(host->app_bar,
           host->global_menu->action_id, host->global_menu->menu)) ||
      (destination != host->destinations.end() &&
       destination->menu.has_value() &&
       !set_app_bar_menu_anchor_internal(host->app_bar,
           destination->menu->action_id, destination->menu->menu)))
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

void toggle_navigation_menu(void* data, plainroot_ui_widget*) {
  auto* menu = static_cast<plainroot_ui_widget*>(data);
  uint32_t open = 0;
  if (menu != nullptr &&
      plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK)
    (void)plainroot_ui_menu_set_open_v1(menu, open == 0 ? 1U : 0U);
}

void close_navigation_menus(plainroot_toolkit_navigation_host* host) {
  if (host == nullptr) return;
  const auto close = [](plainroot_ui_widget* menu) {
    uint32_t open = 0;
    if (menu != nullptr &&
        plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK &&
        open != 0)
      (void)plainroot_ui_menu_set_open_v1(menu, 0);
  };
  if (host->global_menu.has_value()) close(host->global_menu->menu);
  for (const auto& item : host->destinations)
    if (item.menu.has_value()) close(item.menu->menu);
}

void close_navigation_drawer(plainroot_toolkit_navigation_host* host) {
  if (host != nullptr && host->modal_open)
    (void)plainroot_ui_context_dismiss_modal_immediately_v1(host->context);
}
void destroy_navigation_presentation(plainroot_toolkit_navigation_host* host) {
  close_navigation_menus(host);
  if (host->global_menu.has_value())
    (void)plainroot_ui_menu_set_anchor_v1(host->global_menu->menu, nullptr);
  for (const auto& item : host->destinations)
    if (item.menu.has_value())
      (void)plainroot_ui_menu_set_anchor_v1(item.menu->menu, nullptr);
  close_navigation_drawer(host);
  // The internal menu button borrows the host, unlike application actions.
  // Retire the entire bar subtree before releasing that callback data.
  (void)plainroot_ui_widget_destroy_subtree_v1(
      plainroot_toolkit_app_bar_get_widget_v1(host->app_bar));
  if (host->modal_panel != nullptr) {
    if (host->presentation == PLAINROOT_TOOLKIT_NAVIGATION_MODAL)
      (void)plainroot_ui_widget_remove_child_v1(host->modal_panel, host->drawer_viewport);
    (void)plainroot_ui_widget_destroy_subtree_v1(host->modal_panel);
    host->modal_panel = nullptr;
  }
}

plainroot_toolkit_result_v1 update_navigation_presentation(
    plainroot_toolkit_navigation_host* host, uint32_t width) {
  const uint32_t next = !host->adaptive
      ? (width < kCompactBreakpoint ? PLAINROOT_TOOLKIT_NAVIGATION_RAIL
                                    : PLAINROOT_TOOLKIT_NAVIGATION_DRAWER)
      : width < kCompactBreakpoint ? PLAINROOT_TOOLKIT_NAVIGATION_MODAL
      : width < kExpandedBreakpoint ? PLAINROOT_TOOLKIT_NAVIGATION_RAIL
                                    : PLAINROOT_TOOLKIT_NAVIGATION_DRAWER;
  const bool previous_compact_padding = host->compact_content_padding;
  if (!update_content_padding(host, width < kCompactBreakpoint))
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (next == host->presentation) return PLAINROOT_TOOLKIT_RESULT_OK;
  const bool was_modal_open = host->modal_open;
  bool drawer_item_focused = false;
  for (const auto& destination : host->destinations) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (destination.widget != nullptr &&
        plainroot_ui_widget_accessibility_v1(destination.widget, &info) ==
            PLAINROOT_UI_RESULT_OK &&
        (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0) {
      drawer_item_focused = true;
      break;
    }
  }
  const bool leading_action_focused =
      app_bar_action_focused_internal(host->app_bar,
                                      kNavigationMenuActionId) ||
      (host->navigation_action.has_value() &&
       app_bar_action_focused_internal(
           host->app_bar, host->navigation_action->value.action_id));
  close_navigation_drawer(host);
  std::array<plainroot_toolkit_app_bar_action_v2, 2> descriptors{};
  uint32_t count = 0;
  for (const auto& destination : host->destinations)
    if (destination.id == host->active_id) {
      descriptors = action_descriptors(destination.actions);
      count = static_cast<uint32_t>(destination.actions.size());
    }
  const auto result = configure_navigation_bar(
      host, nullptr, 0, descriptors.data(), count, next, host->active_id);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    (void)update_content_padding(host, previous_compact_padding);
    return result;
  }
  const bool was_modal = host->presentation == PLAINROOT_TOOLKIT_NAVIGATION_MODAL;
  const bool modal = next == PLAINROOT_TOOLKIT_NAVIGATION_MODAL;
  const uint32_t drawer_width = modal ? 0
      : next == PLAINROOT_TOOLKIT_NAVIGATION_RAIL
          ? (host->adaptive ? kNavigationRailWidth : 80)
          : kNavigationDrawerWidth;
  if (modal != was_modal) {
    auto* from = was_modal ? host->modal_panel : host->body;
    auto* to = modal ? host->modal_panel : host->body;
    if (plainroot_ui_widget_remove_child_v1(from, host->drawer_viewport) != PLAINROOT_UI_RESULT_OK) {
      (void)configure_navigation_bar(host, nullptr, 0, descriptors.data(), count,
                                     host->presentation, host->active_id);
      (void)update_content_padding(host, previous_compact_padding);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    if (!modal) (void)plainroot_ui_widget_remove_child_v1(host->body, host->content);
    if (plainroot_ui_widget_add_child_v1(to, host->drawer_viewport) != PLAINROOT_UI_RESULT_OK) {
      (void)plainroot_ui_widget_add_child_v1(from, host->drawer_viewport);
      if (!modal) (void)plainroot_ui_widget_add_child_v1(host->body, host->content);
      (void)configure_navigation_bar(host, nullptr, 0, descriptors.data(),
                                     count, host->presentation,
                                     host->active_id);
      (void)update_content_padding(host, previous_compact_padding);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    if (!modal) (void)plainroot_ui_widget_add_child_v1(host->body, host->content);
  }
  (void)plainroot_ui_widget_set_flex_v1(host->drawer_viewport, modal ? 1 : 0);
  (void)plainroot_ui_scroll_area_set_viewport_width_v1(host->drawer_viewport,
                                                       drawer_width);
  (void)plainroot_ui_navigation_drawer_set_compact_v1(host->drawer,
      next == PLAINROOT_TOOLKIT_NAVIGATION_RAIL ? 1 : 0);
  host->presentation = next;
  if (modal && drawer_item_focused)
    focus_app_bar_action_internal(host->app_bar, kNavigationMenuActionId);
  else if (!modal && was_modal_open) {
    for (const auto& destination : host->destinations)
      if (destination.id == host->active_id && destination.widget != nullptr) {
        (void)plainroot_ui_widget_accessibility_perform_action_v1(
            destination.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
        break;
      }
  } else if (!modal && !was_modal_open && leading_action_focused) {
    for (const auto& destination : host->destinations)
      if (destination.id == host->active_id && destination.widget != nullptr) {
        (void)plainroot_ui_widget_accessibility_perform_action_v1(
            destination.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
        break;
      }
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
} // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_navigation_host_set_adaptive_v1(
    plainroot_toolkit_navigation_host* host,
    const plainroot_toolkit_navigation_adaptive_options_v1* options) {
  if (host == nullptr || host->adaptive || options == nullptr || options->struct_size < sizeof(*options) ||
      options->open_navigation_utf8 == nullptr || options->open_navigation_length == 0 ||
      options->close_navigation_utf8 == nullptr || options->close_navigation_length == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    host->open_navigation_label.assign(options->open_navigation_utf8, options->open_navigation_length);
    host->close_navigation_label.assign(options->close_navigation_utf8, options->close_navigation_length);
    if (!create_modal_panel(host)) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    host->adaptive = true;
    if (host->attached_window != nullptr && host->attached_window->configured) {
      const auto result = plainroot::toolkit::update_navigation_presentation(host,
          static_cast<uint32_t>(plainroot::toolkit::window_content_bounds(host->attached_window).width));
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
        host->adaptive = false;
        (void)plainroot_ui_widget_destroy_subtree_v1(host->modal_panel);
        host->modal_panel = nullptr;
        return result;
      }
    }
    return refresh(host);
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" uint32_t plainroot_toolkit_navigation_host_get_presentation_v1(
    const plainroot_toolkit_navigation_host* host) { return host == nullptr ? 0 : host->presentation; }
extern "C" uint32_t plainroot_toolkit_navigation_host_is_drawer_open_v1(
    const plainroot_toolkit_navigation_host* host) { return host != nullptr && host->modal_open ? 1 : 0; }

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_navigation_host_set_drawer_open_v1(
    plainroot_toolkit_navigation_host* host, uint32_t open) {
  if (host == nullptr || open > 1 || host->attached_window == nullptr ||
      host->attached_window->closed || !plainroot::toolkit::on_owner_thread(host->attached_window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (open == 0) {
    plainroot::toolkit::close_navigation_drawer(host);
    return refresh(host);
  }
  if (host->presentation != PLAINROOT_TOOLKIT_NAVIGATION_MODAL)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (host->modal_open) return PLAINROOT_TOOLKIT_RESULT_OK;
  plainroot_ui_modal_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = options.dismiss_on_backdrop = 1;
  options.width = kModalNavigationPreferredWidth;
  if (plainroot_ui_context_show_sheet_v1(host->context, host->modal_panel, PLAINROOT_UI_SHEET_START,
          &options, drawer_dismissed, host) != PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  host->modal_open = true;
  const auto result = refresh(host);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    plainroot::toolkit::close_navigation_drawer(host);
  else
    plainroot::toolkit::cancel_pointer_gesture(host->attached_window);
  return result;
}

#include "demo_ui.hpp"
#include "i18n.hpp"

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {
constexpr uint32_t kDestinationInfoActionIdBase = 0x10000U;

plainroot_toolkit_app_bar_action_v2 action(uint32_t id, uint32_t icon,
    const char* name, plainroot_toolkit_app_bar_action_fn activated, void* data) {
  return {sizeof(plainroot_toolkit_app_bar_action_v2), id, icon, name,
          static_cast<uint32_t>(std::string_view(name).size()), 1, activated, data};
}
}

void DemoUi::app_bar_home_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  (void)plainroot_toolkit_navigation_host_set_active_v1(self->navigation_host_, 1);
}
void DemoUi::app_bar_info_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  const uint32_t id = plainroot_toolkit_navigation_host_get_active_v1(self->navigation_host_);
  if (id >= self->page_info_.size() || self->page_info_[id].title.empty()) return;
  const auto& page = self->page_info_[id];
  const std::string_view close = _("Close");
  const plainroot_toolkit_information_panel_options_v1 options{
      sizeof(options), page.title.data(), static_cast<uint32_t>(page.title.size()),
      page.description.data(), static_cast<uint32_t>(page.description.size()),
      close.data(), static_cast<uint32_t>(close.size()), nullptr, nullptr};
  if (plainroot_toolkit_window_show_information_panel_v1(self->window_, &options) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "showcase: %s\n", _("Unable to open page information."));
}

void DemoUi::app_bar_about_activated(void* data, plainroot_ui_widget*) {
  std::string error;
  if (!static_cast<DemoUi*>(data)->show_about_dialog(&error))
    std::fprintf(stderr, "showcase: %s\n", error.c_str());
}
void DemoUi::app_bar_theme_activated(void* data, plainroot_ui_widget*) {
  std::string error;
  if (!static_cast<DemoUi*>(data)->apply_action(Action::change_theme, &error))
    std::fprintf(stderr, "showcase: %s\n", error.c_str());
}
void DemoUi::app_bar_one_action(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(1);
}
void DemoUi::app_bar_both_menus(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(0);
}
void DemoUi::app_bar_disabled_action(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(3);
}
void DemoUi::app_bar_global_only(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(2);
}

void DemoUi::app_bar_toggle_navigation(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  const bool use_back = !self->app_bar_back_navigation_;
  const auto leading = action(1, use_back ? PLAINROOT_UI_ICON_ARROW_BACK : PLAINROOT_UI_ICON_HOME,
      use_back ? _("Back to Text & forms") : _("Text & forms"), app_bar_home_activated, self);
  if (plainroot_toolkit_navigation_host_set_navigation_action_v2(
          self->navigation_host_, &leading) == PLAINROOT_TOOLKIT_RESULT_OK)
    self->app_bar_back_navigation_ = use_back;
}

void DemoUi::update_app_bar_demo(uint32_t mode) {
  auto page_action = action(2, PLAINROOT_UI_ICON_INFO,
      _("Page information"), app_bar_info_activated, this);
  if (mode == 3) page_action.enabled = 0;
  const bool show_page_menu = mode == 0;
  const uint32_t action_count = mode == 1 || mode == 3 ? 1U : 0U;
  const char* menu_name = _("Page options");
  const plainroot_toolkit_navigation_menu_v1 menu{
      sizeof(plainroot_toolkit_navigation_menu_v1), 4,
      PLAINROOT_UI_ICON_MORE, menu_name,
      static_cast<uint32_t>(std::string_view(menu_name).size()), 1,
      app_bar_demo_menu_};
  plainroot_toolkit_result_v1 action_result = PLAINROOT_TOOLKIT_RESULT_OK;
  plainroot_toolkit_result_v1 menu_result = PLAINROOT_TOOLKIT_RESULT_OK;
  if (show_page_menu) {
    action_result = plainroot_toolkit_navigation_host_set_destination_actions_v2(
        navigation_host_, 8, nullptr, 0);
    if (action_result == PLAINROOT_TOOLKIT_RESULT_OK)
      menu_result = plainroot_toolkit_navigation_host_set_destination_menu_v1(
          navigation_host_, 8, app_bar_demo_menu_ == nullptr ? nullptr : &menu);
  } else {
    menu_result = plainroot_toolkit_navigation_host_set_destination_menu_v1(
        navigation_host_, 8, nullptr);
    if (menu_result == PLAINROOT_TOOLKIT_RESULT_OK)
      action_result = plainroot_toolkit_navigation_host_set_destination_actions_v2(
          navigation_host_, 8, action_count == 0 ? nullptr : &page_action,
          action_count);
  }
  if (action_result != PLAINROOT_TOOLKIT_RESULT_OK ||
      menu_result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "showcase: %s\n", _("Unable to update app bar actions."));
}

bool DemoUi::configure_app_bar_demo(plainroot_ui_widget* parent, std::string* error) {
  app_bar_back_navigation_ = false;
  const auto home = action(1, PLAINROOT_UI_ICON_HOME, _("Text & forms"),
                           app_bar_home_activated, this);
  const auto set_destination_info_action = [&](uint32_t id) {
    if (id == 8)
      return plainroot_toolkit_navigation_host_set_destination_actions_v2(
          navigation_host_, id, nullptr, 0);
    const auto info = action(kDestinationInfoActionIdBase + id,
                             PLAINROOT_UI_ICON_INFO,
                             _("Page information"), app_bar_info_activated,
                             this);
    return plainroot_toolkit_navigation_host_set_destination_actions_v2(
        navigation_host_, id, &info, 1);
  };
  const auto fail = [&](const char* operation, uint32_t destination_id,
                        plainroot_toolkit_result_v1 result) {
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: app bar setup failed at %s"
                 " (destination=%u result=%u)\n",
                 operation, destination_id, static_cast<uint32_t>(result));
    if (error != nullptr) *error = _("Unable to configure the app bar.");
    return false;
  };
  auto result = plainroot_toolkit_navigation_host_set_navigation_action_v2(
      navigation_host_, &home);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    return fail("navigation action", 0, result);
  for (uint32_t id = 1; id < page_info_.size(); ++id) {
    if (page_info_[id].title.empty()) continue;
    result = set_destination_info_action(id);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK)
      return fail("destination actions", id, result);
  }
  const auto create_menu = [&](plainroot_ui_widget** target,
                               const char* first_label,
                               plainroot_toolkit_app_bar_action_fn first_action,
                               const char* second_label,
                               plainroot_toolkit_app_bar_action_fn second_action) {
    *target = plainroot_ui_menu_create_v1(context_, nullptr, 0.0F);
    if (*target == nullptr) return false;
    const auto add_menu_item = [&](const char* label,
                                   plainroot_toolkit_app_bar_action_fn callback) {
      auto* item = plainroot_ui_menu_item_create_v1(
          context_, label, static_cast<uint32_t>(std::string_view(label).size()),
          0.0F, callback, this);
      return item != nullptr && plainroot_ui_widget_add_child_v1(
          *target, item) == PLAINROOT_UI_RESULT_OK;
    };
    return add_menu_item(first_label, first_action) &&
           add_menu_item(second_label, second_action);
  };
  if (!create_menu(&app_bar_global_menu_, _("About this demo"),
                   app_bar_about_activated, _("Change theme"),
                   app_bar_theme_activated))
    return fail("application menu creation", 0,
                PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  const char* global_menu_name = _("Application options");
  const plainroot_toolkit_navigation_menu_v1 global_menu{
      sizeof(plainroot_toolkit_navigation_menu_v1), 5,
      PLAINROOT_UI_ICON_SETTINGS, global_menu_name,
      static_cast<uint32_t>(std::string_view(global_menu_name).size()), 1,
      app_bar_global_menu_};
  result = plainroot_toolkit_navigation_host_set_global_menu_v1(
      navigation_host_, &global_menu);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    return fail("application menu", 0, result);

  if (!create_menu(&app_bar_demo_menu_, _("Toggle Home/Back action"),
                   app_bar_toggle_navigation, _("Page information"),
                   app_bar_info_activated))
    return fail("page menu creation", 8,
                PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  const char* menu_name = _("Page options");
  const plainroot_toolkit_navigation_menu_v1 menu{
      sizeof(plainroot_toolkit_navigation_menu_v1), 4,
      PLAINROOT_UI_ICON_MORE, menu_name,
      static_cast<uint32_t>(std::string_view(menu_name).size()), 1,
      app_bar_demo_menu_};
  result = plainroot_toolkit_navigation_host_set_destination_menu_v1(
      navigation_host_, 8, &menu);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    return fail("destination menu", 8, result);
  const auto add = [parent](plainroot_ui_widget* child) {
    return child != nullptr && plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK;
  };
  const std::string_view heading = _("App bar actions");
  const std::string_view description = _(
      "Application options stay available on every destination. This page also has its own menu. The leading navigation action returns to Text & forms.");
  const std::string_view menu_description = _(
      "The app bar has two trailing action slots. This example swaps the page menu for one direct page action while keeping application options visible.");
  if (!add(plainroot_ui_label_create_v1(context_, heading.data(), heading.size(),
                                         PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0)) ||
      !add(plainroot_ui_label_create_v1(context_, description.data(), description.size(),
                                         PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0)) ||
      !add(plainroot_ui_label_create_v1(context_, menu_description.data(),
                                         menu_description.size(),
                                         PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3,
                                         0)))
    return fail("app-bar help labels", 0, PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  auto* buttons = plainroot_ui_wrap_create_v1(context_, 8, 8, 0);
  if (!add(buttons))
    return fail("app-bar example controls", 0,
                PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  struct Example { const char* label; plainroot_toolkit_app_bar_action_fn activate; };
  const Example examples[] = {
      {_("Toggle Home/Back action"), app_bar_toggle_navigation},
      {_("One action"), app_bar_one_action},
      {_("Show both menus"), app_bar_both_menus},
      {_("Disable page action"), app_bar_disabled_action},
      {_("Global menu only"), app_bar_global_only}};
  for (const auto& example : examples) {
    auto* button = plainroot_ui_button_create_v1(context_, example.label,
        static_cast<uint32_t>(std::string_view(example.label).size()), 0, example.activate, this);
    if (button == nullptr || plainroot_ui_widget_add_child_v1(buttons, button) != PLAINROOT_UI_RESULT_OK)
      return fail("app-bar example button", 0,
                  PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  }
  const std::string_view desktop_title = _("Desktop header");
  const std::string_view status = _("Preview");
  auto* toolbar = plainroot_ui_toolbar_create_v1(context_, heading.data(), heading.size(), 0);
  plainroot_ui_widget* desktop_menu = nullptr;
  if (!toolbar || !create_menu(&desktop_menu, _("Page information"), app_bar_info_activated,
                               _("Change theme"), app_bar_theme_activated))
    return fail("desktop header menu", 8, PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  const std::string_view info = _("Page information");
  auto* details = plainroot_ui_icon_button_create_v1(context_, PLAINROOT_UI_ICON_INFO,
      info.data(), info.size(), 0, app_bar_info_activated, this);
  auto* more = plainroot_ui_icon_button_create_v1(context_, PLAINROOT_UI_ICON_MORE,
      global_menu_name, std::string_view(global_menu_name).size(), 0,
      [](void* data, plainroot_ui_widget*) {
        (void)plainroot_ui_menu_set_open_v1(static_cast<plainroot_ui_widget*>(data), 1);
      }, desktop_menu);
  if (!details || !more ||
      plainroot_ui_widget_add_child_v1(toolbar, details) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(toolbar, more) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_toolbar_set_end_slot_v1(toolbar, 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_anchor_v1(desktop_menu, more) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_owner_v1(desktop_menu, toolbar) != PLAINROOT_UI_RESULT_OK)
    return fail("desktop header controls", 8, PLAINROOT_TOOLKIT_RESULT_UI_ERROR);
  const plainroot_toolkit_app_bar_options_v2 desktop_options{
      sizeof(desktop_options),
      {sizeof(desktop_options.base), desktop_title.data(),
       static_cast<uint32_t>(desktop_title.size()), nullptr, 0},
      "PlainrootDE", 11, status.data(), static_cast<uint32_t>(status.size()),
      nullptr, toolbar};
  result = plainroot_toolkit_app_bar_create_v2(context_, &desktop_options, &desktop_header_);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK ||
      !add(plainroot_toolkit_app_bar_get_widget_v1(desktop_header_)))
    return fail("desktop header creation", 8, result);
  return true;
}
} // namespace showcase

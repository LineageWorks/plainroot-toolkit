#include "demo_ui.hpp"
#include "i18n.hpp"

#include <array>
#include <cstdio>
#include <string_view>

namespace showcase {
namespace {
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
void DemoUi::app_bar_two_actions(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(2);
}
void DemoUi::app_bar_disabled_action(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(3);
}
void DemoUi::app_bar_clear_actions(void* data, plainroot_ui_widget*) {
  static_cast<DemoUi*>(data)->update_app_bar_demo(0);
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
  std::array actions{
      action(2, PLAINROOT_UI_ICON_INFO, _("About this demo"), app_bar_info_activated, this),
      action(3, PLAINROOT_UI_ICON_SETTINGS, _("Change theme"), app_bar_theme_activated, this)};
  actions[1].enabled = mode == 3 ? 0 : 1;
  const uint32_t count = mode == 0 ? 0 : mode == 1 ? 1 : 2;
  if (plainroot_toolkit_navigation_host_set_destination_actions_v2(
          navigation_host_, 7, actions.data(), count) != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "showcase: %s\n", _("Unable to update app bar actions."));
}

bool DemoUi::configure_app_bar_demo(plainroot_ui_widget* parent, std::string* error) {
  app_bar_back_navigation_ = false;
  const auto home = action(1, PLAINROOT_UI_ICON_HOME, _("Text & forms"),
                           app_bar_home_activated, this);
  const auto info = action(2, PLAINROOT_UI_ICON_INFO, _("About this demo"),
                           app_bar_info_activated, this);
  const auto fail = [&] {
    if (error != nullptr) *error = _("Unable to configure the app bar.");
    return false;
  };
  if (plainroot_toolkit_navigation_host_set_navigation_action_v2(navigation_host_, &home) !=
      PLAINROOT_TOOLKIT_RESULT_OK) return fail();
  for (uint32_t id = 1; id <= 13; ++id)
    if (plainroot_toolkit_navigation_host_set_destination_actions_v2(
            navigation_host_, id, &info, 1) != PLAINROOT_TOOLKIT_RESULT_OK) return fail();
  std::array actions{
      info, action(3, PLAINROOT_UI_ICON_SETTINGS, _("Change theme"), app_bar_theme_activated, this)};
  if (plainroot_toolkit_navigation_host_set_destination_actions_v2(
          navigation_host_, 7, actions.data(), 2) != PLAINROOT_TOOLKIT_RESULT_OK) return fail();
  const auto add = [parent](plainroot_ui_widget* child) {
    return child != nullptr && plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK;
  };
  const std::string_view heading = _("App bar actions");
  const std::string_view description = _(
      "Change this page's top bar actions. Other destinations keep their own actions. The leading navigation action returns to Text & forms.");
  if (!add(plainroot_ui_label_create_v1(context_, heading.data(), heading.size(),
                                         PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0)) ||
      !add(plainroot_ui_label_create_v1(context_, description.data(), description.size(),
                                         PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0))) return fail();
  auto* buttons = plainroot_ui_wrap_create_v1(context_, 8, 8, 0);
  if (!add(buttons)) return fail();
  struct Example { const char* label; plainroot_toolkit_app_bar_action_fn activate; };
  const Example examples[] = {
      {_("Toggle Home/Back action"), app_bar_toggle_navigation},
      {_("One action"), app_bar_one_action},
      {_("Two actions"), app_bar_two_actions},
      {_("Disable theme action"), app_bar_disabled_action},
      {_("Clear actions"), app_bar_clear_actions}};
  for (const auto& example : examples) {
    auto* button = plainroot_ui_button_create_v1(context_, example.label,
        static_cast<uint32_t>(std::string_view(example.label).size()), 0, example.activate, this);
    if (button == nullptr || plainroot_ui_widget_add_child_v1(buttons, button) != PLAINROOT_UI_RESULT_OK)
      return fail();
  }
  return true;
}
} // namespace showcase

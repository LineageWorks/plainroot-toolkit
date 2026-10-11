#include "demo_side_panel.hpp"

#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the side panel showcase";
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                         uint32_t color) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color, 0.0F);
}

void change_view(void* user_data, plainroot_ui_widget* navigation) {
  auto* views = static_cast<plainroot_ui_widget*>(user_data);
  int32_t selected = 0;
  uint32_t has_selection = 0;
  if (plainroot_ui_list_box_get_value_v1(navigation, &selected, &has_selection) ==
          PLAINROOT_UI_RESULT_OK && has_selection != 0 && selected >= 0)
    (void)plainroot_ui_view_switcher_set_active_v1(
        views, static_cast<uint32_t>(selected));
}

}  // namespace

bool append_side_panel_view(plainroot_ui_context* context,
                            plainroot_ui_widget* parent, std::string* error) {
  auto* title = label(context, "Side panel navigation",
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* description = label(
      context, "Select a section to change the content view.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 20.0F, 1.0F);
  auto* navigation_panel = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* navigation_heading = label(
      context, "Sections", PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* views = plainroot_ui_view_switcher_create_v1(context, 1.0F);
  auto* navigation = plainroot_ui_list_box_create_v1(
      context, 4.0F, 0.0F, change_view, views);

  auto* general = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 0.0F);
  auto* advanced = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 0.0F);
  auto* performance = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 0.0F);
  auto* general_heading = label(
      context, "General preferences", PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* general_note = label(
      context, "Common settings live in this view.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* general_toggle = plainroot_ui_checkbox_create_v1(
      context, "Start with the desktop", 22, 1, 0.0F, nullptr, nullptr);
  auto* advanced_heading = label(
      context, "Advanced options", PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* advanced_note = label(
      context, "Choose a section on the left to switch views.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* advanced_toggle = plainroot_ui_switch_create_v1(
      context, "Enable diagnostics", 18, 0, 0.0F, nullptr, nullptr);
  auto* performance_heading = label(
      context, "Performance", PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* performance_slider = plainroot_ui_slider_create_v1(
      context, "Update rate", 11, 1.0, 60.0, 1.0, 30.0, 0.0F,
      nullptr, nullptr);

  if (title == nullptr || description == nullptr || row == nullptr ||
      navigation_panel == nullptr ||
      navigation_heading == nullptr || views == nullptr || navigation == nullptr ||
      general == nullptr || advanced == nullptr || performance == nullptr ||
      general_heading == nullptr || general_note == nullptr ||
      general_toggle == nullptr || advanced_heading == nullptr ||
      advanced_note == nullptr || advanced_toggle == nullptr ||
      performance_heading == nullptr || performance_slider == nullptr ||
      !add_child(parent, title, error) ||
      !add_child(parent, description, error) ||
      !add_child(parent, row, error) ||
      !add_child(row, navigation_panel, error) ||
      !add_child(row, views, error) ||
      !add_child(navigation_panel, navigation_heading, error) ||
      !add_child(navigation_panel, navigation, error) ||
      !add_child(general, general_heading, error) ||
      !add_child(general, general_note, error) ||
      !add_child(general, general_toggle, error) ||
      !add_child(advanced, advanced_heading, error) ||
      !add_child(advanced, advanced_note, error) ||
      !add_child(advanced, advanced_toggle, error) ||
      !add_child(performance, performance_heading, error) ||
      !add_child(performance, performance_slider, error) ||
      !add_child(views, general, error) ||
      !add_child(views, advanced, error) ||
      !add_child(views, performance, error)) {
    if (error != nullptr && error->empty())
      *error = "unable to create the side panel view";
    return false;
  }

  auto add_navigation_option = [&](const char* name, int32_t value) {
    auto* option = plainroot_ui_list_box_option_create_v1(
        context, name, static_cast<uint32_t>(std::string_view(name).size()),
        value, 0.0F);
    return add_child(navigation, option, error);
  };
  if (!add_navigation_option("General", 0) ||
      !add_navigation_option("Advanced", 1) ||
      !add_navigation_option("Performance", 2) ||
      plainroot_ui_list_box_set_value_v1(navigation, 0) !=
          PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr && error->empty())
      *error = "unable to populate the side panel navigation";
    return false;
  }
  return true;
}

}  // namespace showcase

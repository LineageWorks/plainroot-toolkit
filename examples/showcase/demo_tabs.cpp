#include "demo_tabs.hpp"

#include <string_view>

namespace showcase {
namespace {

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the tabs showcase";
  return false;
}

lattice_ui_widget* label(lattice_ui_context* context, const char* text,
                         uint32_t color) {
  return lattice_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color, 0.0F);
}

}  // namespace

bool append_tabs_demo(lattice_ui_context* context, lattice_ui_widget* parent,
                      std::string* error) {
  const char* heading = "Switchable views and tabs";
  const char* help = "Click a tab, then use Left or Right to switch views.";
  auto* title = label(context, heading, LATTICE_UI_COLOR_TEXT_PRIMARY);
  auto* description = label(context, help, LATTICE_UI_COLOR_TEXT_SECONDARY);
  auto* tabs = lattice_ui_tabs_create_v1(context, 0.0F);
  auto* general = lattice_ui_tab_create_v1(context, "General", 7);
  auto* details = lattice_ui_tab_create_v1(context, "Details", 7);
  auto* general_content = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* details_content = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* general_text = label(context, "General view: common application options.",
                             LATTICE_UI_COLOR_TEXT_PRIMARY);
  auto* general_toggle = lattice_ui_checkbox_create_v1(
      context, "Open this page at startup", 25, 1, 0.0F, nullptr, nullptr);
  auto* details_text = label(context, "Details view: additional configuration.",
                             LATTICE_UI_COLOR_TEXT_PRIMARY);
  auto* details_toggle = lattice_ui_switch_create_v1(
      context, "Enable detailed logging", 23, 0, 0.0F, nullptr, nullptr);

  if (title == nullptr || description == nullptr || tabs == nullptr ||
      general == nullptr || details == nullptr || general_content == nullptr ||
      details_content == nullptr || general_text == nullptr ||
      general_toggle == nullptr || details_text == nullptr ||
      details_toggle == nullptr ||
      !add_child(parent, title, error) ||
      !add_child(parent, description, error) ||
      !add_child(parent, tabs, error) ||
      !add_child(general, general_content, error) ||
      !add_child(details, details_content, error) ||
      !add_child(general_content, general_text, error) ||
      !add_child(general_content, general_toggle, error) ||
      !add_child(details_content, details_text, error) ||
      !add_child(details_content, details_toggle, error) ||
      !add_child(tabs, general, error) || !add_child(tabs, details, error)) {
    if (error != nullptr && error->empty())
      *error = "unable to create the tabs showcase";
    return false;
  }
  return true;
}

}  // namespace showcase

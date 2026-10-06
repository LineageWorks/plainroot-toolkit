#include "demo_styling.hpp"

#include <lattice/ui/style.h>

#include <string_view>

namespace showcase {
namespace {

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the styling showcase";
  return false;
}

lattice_ui_widget* label(lattice_ui_context* context, const char* text,
                         uint32_t color_role) {
  return lattice_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

}  // namespace

bool configure_styling(lattice_ui_context* context, std::string* error) {
  lattice_ui_style_rule_v1 rules[4]{};
  for (auto& rule : rules) rule.struct_size = sizeof(rule);
  rules[0].style_class_utf8 = "style-card";
  rules[0].style_class_length = 10;
  rules[0].properties = LATTICE_UI_STYLE_SURFACE_COLOR |
      LATTICE_UI_STYLE_BORDER_COLOR | LATTICE_UI_STYLE_BORDER_WIDTH |
      LATTICE_UI_STYLE_CORNER_RADIUS | LATTICE_UI_STYLE_PADDING;
  rules[0].surface_color_role = LATTICE_UI_COLOR_SURFACE_VARIANT;
  rules[0].border_color_role = LATTICE_UI_COLOR_FOCUS;
  rules[0].border_width = 1.0F;
  rules[0].corner_radius = 14.0F;
  rules[0].padding_left = 20.0F;
  rules[0].padding_top = 16.0F;
  rules[0].padding_right = 20.0F;
  rules[0].padding_bottom = 16.0F;
  rules[1].style_class_utf8 = "style-card";
  rules[1].style_class_length = 10;
  rules[1].required_state = LATTICE_UI_WIDGET_STATE_HOVERED;
  rules[1].properties = LATTICE_UI_STYLE_SURFACE_COLOR;
  rules[1].surface_color_role = LATTICE_UI_COLOR_SURFACE;
  rules[2].style_class_utf8 = "style-stack";
  rules[2].style_class_length = 11;
  rules[2].properties = LATTICE_UI_STYLE_GAP;
  rules[2].gap = 18.0F;
  rules[3].style_class_utf8 = "style-disabled";
  rules[3].style_class_length = 14;
  rules[3].required_state = LATTICE_UI_WIDGET_STATE_DISABLED;
  rules[3].properties = LATTICE_UI_STYLE_TEXT_COLOR;
  rules[3].text_color_role = LATTICE_UI_COLOR_TEXT_SECONDARY;
  if (lattice_ui_context_set_style_rules_v1(context, rules, 4) ==
      LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to configure showcase style rules";
  return false;
}

bool append_styling_view(lattice_ui_context* context,
                         lattice_ui_widget* parent, std::string* error) {
  auto* content = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* card = lattice_ui_padding_create_v1(context, 0, 0, 0, 0, 0.0F);
  auto* card_content = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* title = label(context, "Declarative style rules",
                      LATTICE_UI_COLOR_TEXT_PRIMARY);
  auto* detail = label(
      context,
      "This card uses a semantic surface, configurable padding, border, and "
      "radius. Move the pointer over it to see its hover rule.",
      LATTICE_UI_COLOR_TEXT_SECONDARY);
  auto* disabled = lattice_ui_button_create_v1(
      context, "Disabled control", 16, 0.0F, nullptr, nullptr);
  if (content == nullptr || card == nullptr || card_content == nullptr ||
      title == nullptr || detail == nullptr || disabled == nullptr ||
      lattice_ui_widget_set_style_class_v1(card, "style-card", 10) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_style_class_v1(content, "style-stack", 11) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_style_class_v1(disabled, "style-disabled", 14) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_enabled_v1(disabled, 0) != LATTICE_UI_RESULT_OK ||
      !add_child(parent, content, error) || !add_child(content, card, error) ||
      !add_child(card, card_content, error) ||
      !add_child(card_content, title, error) ||
      !add_child(card_content, detail, error) ||
      !add_child(content, disabled, error))
    return false;
  return true;
}

}  // namespace showcase

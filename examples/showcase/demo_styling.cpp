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
  lattice_ui_style_rule_v2 rules[8]{};
  for (auto& rule : rules) {
    rule.struct_size = sizeof(rule);
    rule.declarations.struct_size = sizeof(rule.declarations);
    rule.declarations.base.struct_size = sizeof(rule.declarations.base);
  }
  rules[0].classes_utf8 = "style-card";
  rules[0].classes_length = 10;
  rules[0].declarations.base.property_mask =
      LATTICE_UI_STYLE_CORNER_RADIUS;
  rules[0].declarations.base.corner_radius = 14.0F;
  rules[0].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2 |
      LATTICE_UI_STYLE_BORDER_COLOR_ROLE_V2 |
      LATTICE_UI_STYLE_BORDER_WIDTH_V2 | LATTICE_UI_STYLE_PADDING_V2;
  rules[0].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE_VARIANT;
  rules[0].declarations.border_color_role = LATTICE_UI_COLOR_FOCUS;
  rules[0].declarations.border_width = 1.0F;
  rules[0].declarations.padding_left = 20.0F;
  rules[0].declarations.padding_top = 16.0F;
  rules[0].declarations.padding_right = 20.0F;
  rules[0].declarations.padding_bottom = 16.0F;
  rules[1].classes_utf8 = "style-card";
  rules[1].classes_length = 10;
  rules[1].state_mask = LATTICE_UI_WIDGET_STATE_HOVERED;
  rules[1].state_values = LATTICE_UI_WIDGET_STATE_HOVERED;
  rules[1].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2;
  rules[1].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE;
  rules[2].classes_utf8 = "style-stack";
  rules[2].classes_length = 11;
  rules[2].declarations.property_mask = LATTICE_UI_STYLE_GAP_V2;
  rules[2].declarations.gap = 18.0F;
  rules[3].classes_utf8 = "style-disabled";
  rules[3].classes_length = 14;
  rules[3].state_mask = LATTICE_UI_WIDGET_STATE_DISABLED;
  rules[3].state_values = LATTICE_UI_WIDGET_STATE_DISABLED;
  rules[3].declarations.base.property_mask =
      LATTICE_UI_STYLE_TEXT_COLOR_ROLE;
  rules[3].declarations.base.text_color_role =
      LATTICE_UI_COLOR_TEXT_SECONDARY;
  rules[3].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2;
  rules[3].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE_VARIANT;
  rules[4].classes_utf8 = "style-action";
  rules[4].classes_length = 12;
  rules[4].declarations.base.property_mask =
      LATTICE_UI_STYLE_TEXT_COLOR_ROLE | LATTICE_UI_STYLE_CORNER_RADIUS;
  rules[4].declarations.base.text_color_role = LATTICE_UI_COLOR_ON_ACCENT;
  rules[4].declarations.base.corner_radius = 12.0F;
  rules[4].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2 |
      LATTICE_UI_STYLE_BORDER_COLOR_ROLE_V2 |
      LATTICE_UI_STYLE_BORDER_WIDTH_V2;
  rules[4].declarations.surface_color_role = LATTICE_UI_COLOR_ACCENT;
  rules[4].declarations.border_color_role = LATTICE_UI_COLOR_FOCUS;
  rules[4].declarations.border_width = 1.0F;
  rules[5].classes_utf8 = "style-action";
  rules[5].classes_length = 12;
  rules[5].state_mask = LATTICE_UI_WIDGET_STATE_HOVERED;
  rules[5].state_values = LATTICE_UI_WIDGET_STATE_HOVERED;
  rules[5].declarations.base.property_mask = LATTICE_UI_STYLE_TEXT_COLOR_ROLE;
  rules[5].declarations.base.text_color_role = LATTICE_UI_COLOR_TEXT_PRIMARY;
  rules[5].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2;
  rules[5].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE;
  rules[6].classes_utf8 = "style-action";
  rules[6].classes_length = 12;
  rules[6].state_mask = LATTICE_UI_WIDGET_STATE_FOCUSED;
  rules[6].state_values = LATTICE_UI_WIDGET_STATE_FOCUSED;
  rules[6].declarations.base.property_mask = LATTICE_UI_STYLE_TEXT_COLOR_ROLE;
  rules[6].declarations.base.text_color_role = LATTICE_UI_COLOR_TEXT_PRIMARY;
  rules[6].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2 |
      LATTICE_UI_STYLE_BORDER_WIDTH_V2;
  rules[6].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE_VARIANT;
  rules[6].declarations.border_width = 3.0F;
  rules[7].classes_utf8 = "style-action";
  rules[7].classes_length = 12;
  rules[7].state_mask = LATTICE_UI_WIDGET_STATE_PRESSED;
  rules[7].state_values = LATTICE_UI_WIDGET_STATE_PRESSED;
  rules[7].declarations.base.property_mask = LATTICE_UI_STYLE_TEXT_COLOR_ROLE;
  rules[7].declarations.base.text_color_role = LATTICE_UI_COLOR_TEXT_PRIMARY;
  rules[7].declarations.property_mask =
      LATTICE_UI_STYLE_SURFACE_COLOR_ROLE_V2;
  rules[7].declarations.surface_color_role = LATTICE_UI_COLOR_SURFACE_VARIANT;
  if (lattice_ui_context_set_style_rules_v2(context, rules, 8) ==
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
      "This card uses semantic theme colors, configurable padding, border, "
      "radius, and state rules. Tab to the action, then hover or press it.",
      LATTICE_UI_COLOR_TEXT_SECONDARY);
  auto* actions = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto* action = lattice_ui_button_create_v1(
      context, "Styled action", 13, 0.0F, nullptr, nullptr);
  auto* disabled = lattice_ui_button_create_v1(
      context, "Disabled control", 16, 0.0F, nullptr, nullptr);
  if (content == nullptr || card == nullptr || card_content == nullptr ||
      title == nullptr || detail == nullptr || actions == nullptr ||
      action == nullptr || disabled == nullptr ||
      lattice_ui_widget_set_style_classes_v1(card, "style-card", 10) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_style_classes_v1(content, "style-stack", 11) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_style_classes_v1(disabled, "style-disabled", 14) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_style_classes_v1(action, "style-action", 12) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_set_enabled_v1(disabled, 0) != LATTICE_UI_RESULT_OK ||
      !add_child(parent, content, error) || !add_child(content, card, error) ||
      !add_child(card, card_content, error) ||
      !add_child(card_content, title, error) ||
      !add_child(card_content, detail, error) ||
      !add_child(card_content, actions, error) ||
      !add_child(actions, action, error) || !add_child(actions, disabled, error))
    return false;
  return true;
}

}  // namespace showcase

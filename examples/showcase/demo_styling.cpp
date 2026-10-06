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
  constexpr char stylesheet[] = R"CSS(
.style-card {
  background-color: var(--lattice-color-surface-variant);
  border-color: var(--lattice-color-focus);
  border-width: 1px;
  border-radius: 14px;
  padding: 16px 20px;
}
.style-card:hover {
  background-color: var(--lattice-color-surface);
}
.style-stack { gap: 18px; }
.style-disabled:disabled {
  color: var(--lattice-color-text-secondary);
  background-color: var(--lattice-color-surface-variant);
}
button.style-action {
  color: var(--lattice-color-on-primary);
  background-color: var(--lattice-color-primary);
  border-color: var(--lattice-color-focus);
  border-width: 1px;
  border-radius: 12px;
}
button.style-action:hover {
  color: var(--lattice-color-text-primary);
  background-color: var(--lattice-color-surface);
}
button.style-action:focus {
  color: var(--lattice-color-text-primary);
  background-color: var(--lattice-color-surface);
}
button.style-action:active {
  color: var(--lattice-color-text-primary);
  background-color: var(--lattice-color-surface);
}
button.style-action:focus { border-width: 3px; }
button.style-action:active {
  background-color: var(--lattice-color-surface-variant);
}
)CSS";
  if (lattice_ui_context_set_stylesheet_v1(
          context, stylesheet, sizeof(stylesheet) - 1) ==
      LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to configure showcase stylesheet";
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

#include "demo_styling.hpp"

#include <plainroot/ui/style.h>

#include <algorithm>
#include <cstdlib>
#include <array>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>

#ifndef SHOWCASE_STYLESHEET_PATH
#define SHOWCASE_STYLESHEET_PATH "examples/showcase/styles/showcase.css"
#endif

namespace showcase {
namespace {

constexpr size_t kMaxStylesheetBytes = 1024 * 1024;

bool read_stylesheet(std::string* stylesheet, std::string* error) {
  const char* override_path =
      std::getenv("PLAINROOT_TOOLKIT_SHOWCASE_STYLESHEET");
  const char* path = override_path != nullptr && override_path[0] != '\0'
      ? override_path : SHOWCASE_STYLESHEET_PATH;
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    if (error != nullptr) *error = "unable to open showcase stylesheet: ";
    if (error != nullptr) error->append(path);
    return false;
  }
  file.seekg(0, std::ios::end);
  const auto length = static_cast<std::streamoff>(file.tellg());
  if (length < 0 ||
      length > static_cast<std::streamoff>(kMaxStylesheetBytes)) {
    if (error != nullptr) *error = "showcase stylesheet is too large";
    return false;
  }
  stylesheet->resize(static_cast<size_t>(length));
  file.seekg(0, std::ios::beg);
  if (!stylesheet->empty())
    file.read(stylesheet->data(),
              static_cast<std::streamsize>(stylesheet->size()));
  if (!file || static_cast<size_t>(file.gcount()) != stylesheet->size()) {
    if (error != nullptr) *error = "unable to read showcase stylesheet";
    return false;
  }
  return true;
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the styling showcase";
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                         uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

}  // namespace

bool configure_styling(plainroot_ui_context* context, std::string* error) {
  std::string stylesheet;
  if (!read_stylesheet(&stylesheet, error)) return false;
  if (plainroot_ui_context_set_stylesheet_v1(
          context, stylesheet.data(), stylesheet.size()) ==
      PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to parse showcase stylesheet";
  return false;
}

bool append_styling_view(plainroot_ui_context* context,
                         plainroot_ui_widget* parent, std::string* error) {
  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* card = plainroot_ui_padding_create_v1(context, 0, 0, 0, 0, 0.0F);
  auto* card_content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* title = label(context, "Declarative style rules",
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* detail = label(
      context,
      "This card uses semantic theme colors, configurable padding, border, "
      "radius, and state rules from a CSS file. Tab to the action, then hover "
      "or press it. Icon buttons have accessible names; the favorite button "
      "toggles its selected state.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* actions = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto* variants = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto* filled = plainroot_ui_button_create_v1(
      context, "Filled", 6, 0.0F, nullptr, nullptr);
  auto* tonal = plainroot_ui_button_create_v1(
      context, "Tonal", 5, 0.0F, nullptr, nullptr);
  auto* elevated = plainroot_ui_button_create_v1(
      context, "Elevated", 8, 0.0F, nullptr, nullptr);
  auto* outlined = plainroot_ui_button_create_v1(
      context, "Outlined", 8, 0.0F, nullptr, nullptr);
  auto* text = plainroot_ui_button_create_v1(
      context, "Text", 4, 0.0F, nullptr, nullptr);
  auto* action = plainroot_ui_button_create_v1(
      context, "Styled action", 13, 0.0F, nullptr, nullptr);
  auto* disabled = plainroot_ui_button_create_v1(
      context, "Disabled control", 16, 0.0F, nullptr, nullptr);
  auto* icon_heading = label(context, "Material Symbols Outlined",
                             PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* icon_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 20.0F, 0.0F);
  auto* icon_buttons_heading = label(context, "Icon buttons",
                                     PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* icon_buttons_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto* more_button = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_MORE, "More options", 12, 0.0F, nullptr,
      nullptr);
  auto* favorite_button = plainroot_ui_toggle_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_FAVORITE, "Favorite", 8, 0, 0.0F, nullptr,
      nullptr);
  constexpr std::array icons{
      std::pair{PLAINROOT_UI_ICON_HOME, "Home"},
      std::pair{PLAINROOT_UI_ICON_SEARCH, "Search"},
      std::pair{PLAINROOT_UI_ICON_SETTINGS, "Settings"},
      std::pair{PLAINROOT_UI_ICON_ADD, "Add"},
      std::pair{PLAINROOT_UI_ICON_CHECK, "Confirm"},
      std::pair{PLAINROOT_UI_ICON_CLOSE, "Close"},
      std::pair{PLAINROOT_UI_ICON_MORE, "More options"},
      std::pair{PLAINROOT_UI_ICON_ARROW_FORWARD, "Next"},
  };
  std::array<plainroot_ui_widget*, icons.size()> icon_widgets{};
  for (size_t index = 0; index < icons.size(); ++index) {
    const auto [icon, name] = icons[index];
    icon_widgets[index] = plainroot_ui_icon_create_v1(
        context, icon, 24.0F, PLAINROOT_UI_COLOR_PRIMARY_V3,
        name, static_cast<uint32_t>(std::string_view(name).size()), 0.0F);
  }
  if (content == nullptr || card == nullptr || card_content == nullptr ||
      title == nullptr || detail == nullptr || actions == nullptr ||
      variants == nullptr || filled == nullptr || tonal == nullptr ||
      elevated == nullptr || outlined == nullptr || text == nullptr ||
      action == nullptr || disabled == nullptr || icon_heading == nullptr ||
      icon_row == nullptr || icon_buttons_heading == nullptr ||
      icon_buttons_row == nullptr || more_button == nullptr ||
      favorite_button == nullptr ||
      std::any_of(icon_widgets.begin(), icon_widgets.end(),
                  [](const auto* widget) { return widget == nullptr; }) ||
      plainroot_ui_button_set_style_v1(filled,
          PLAINROOT_UI_BUTTON_STYLE_FILLED) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(tonal,
          PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(elevated,
          PLAINROOT_UI_BUTTON_STYLE_ELEVATED) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(outlined,
          PLAINROOT_UI_BUTTON_STYLE_OUTLINED) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(text,
          PLAINROOT_UI_BUTTON_STYLE_TEXT) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_style_classes_v1(card, "style-card", 10) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_style_classes_v1(content, "style-stack", 11) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_style_classes_v1(disabled, "style-disabled", 14) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_style_classes_v1(action, "style-action", 12) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_enabled_v1(disabled, 0) != PLAINROOT_UI_RESULT_OK ||
      !add_child(parent, content, error) || !add_child(content, card, error) ||
      !add_child(card, card_content, error) ||
      !add_child(card_content, title, error) ||
      !add_child(card_content, detail, error) ||
      !add_child(card_content, icon_heading, error) ||
      !add_child(card_content, icon_row, error) ||
      !std::all_of(icon_widgets.begin(), icon_widgets.end(),
                   [icon_row, error](auto* widget) {
                     return add_child(icon_row, widget, error);
                   }) ||
      !add_child(card_content, icon_buttons_heading, error) ||
      !add_child(card_content, icon_buttons_row, error) ||
      !add_child(icon_buttons_row, more_button, error) ||
      !add_child(icon_buttons_row, favorite_button, error) ||
      !add_child(card_content, variants, error) ||
      !add_child(variants, filled, error) ||
      !add_child(variants, tonal, error) ||
      !add_child(variants, elevated, error) ||
      !add_child(variants, outlined, error) ||
      !add_child(variants, text, error) ||
      !add_child(card_content, actions, error) ||
      !add_child(actions, action, error) || !add_child(actions, disabled, error))
    return false;
  return true;
}

}  // namespace showcase

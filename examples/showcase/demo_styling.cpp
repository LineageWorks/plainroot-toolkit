#include "demo_styling.hpp"

#include <lattice/ui/style.h>

#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

#ifndef SHOWCASE_STYLESHEET_PATH
#define SHOWCASE_STYLESHEET_PATH "examples/showcase/styles/showcase.css"
#endif

namespace showcase {
namespace {

constexpr size_t kMaxStylesheetBytes = 1024 * 1024;

bool read_stylesheet(std::string* stylesheet, std::string* error) {
  const char* override_path =
      std::getenv("LATTICE_TOOLKIT_SHOWCASE_STYLESHEET");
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
  std::string stylesheet;
  if (!read_stylesheet(&stylesheet, error)) return false;
  if (lattice_ui_context_set_stylesheet_v1(
          context, stylesheet.data(), stylesheet.size()) ==
      LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to parse showcase stylesheet";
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
                      LATTICE_UI_COLOR_ON_SURFACE_V3);
  auto* detail = label(
      context,
      "This card uses semantic theme colors, configurable padding, border, "
      "radius, and state rules from a CSS file. Tab to the action, then hover "
      "or press it.",
      LATTICE_UI_COLOR_ON_SURFACE_VARIANT_V3);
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

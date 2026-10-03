#include "demo_text_content.hpp"

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the text content showcase";
  return false;
}

lattice_ui_widget* label(lattice_ui_context* context, const char* text,
                         uint32_t role) {
  return lattice_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      role, 0.0F);
}

void link_activated(void*, const char* uri, uint32_t length) {
  std::fprintf(stderr, "lattice-toolkit-showcase: link activated: %.*s\n",
               static_cast<int>(length), uri);
}

}  // namespace

bool append_text_content_view(lattice_ui_context* context,
                              lattice_ui_widget* parent,
                              std::string* error) {
  auto* column = lattice_ui_box_create_v1(
      context, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* title = label(context, "Rich text and links",
                      LATTICE_UI_COLOR_TEXT_PRIMARY);
  auto* description = label(
      context,
      "Select text with the pointer or Shift+Arrow keys. Tab moves through "
      "links; Enter activates the focused link.",
      LATTICE_UI_COLOR_TEXT_SECONDARY);
  auto* paragraph = lattice_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (column == nullptr || title == nullptr || description == nullptr ||
      paragraph == nullptr || !add_child(parent, column, error) ||
      !add_child(column, title, error) ||
      !add_child(column, description, error) ||
      !add_child(column, paragraph, error))
    return false;

  const auto append = [paragraph](const char* text, uint32_t color,
                                  uint32_t decorations = 0,
                                  const char* uri = nullptr) {
    const auto text_length =
        static_cast<uint32_t>(std::string_view(text).size());
    const auto uri_length = uri == nullptr
        ? 0u : static_cast<uint32_t>(std::string_view(uri).size());
    return lattice_ui_rich_text_append_v1(
        paragraph, text, text_length, color, decorations, uri, uri_length,
        uri == nullptr ? nullptr : link_activated, nullptr);
  };

  if (append("Rich text joins ", LATTICE_UI_COLOR_TEXT_PRIMARY) !=
          LATTICE_UI_RESULT_OK ||
      append("styled spans", LATTICE_UI_COLOR_ACCENT,
             LATTICE_UI_RICH_TEXT_UNDERLINE) != LATTICE_UI_RESULT_OK ||
      append(" into one wrapping paragraph. Inline code looks like ",
             LATTICE_UI_COLOR_TEXT_PRIMARY) != LATTICE_UI_RESULT_OK ||
      append("lattice_ui_rich_text_append_v1",
             LATTICE_UI_COLOR_TEXT_PRIMARY, LATTICE_UI_RICH_TEXT_CODE) !=
          LATTICE_UI_RESULT_OK ||
      append(". Select part of this text to inspect selection behavior. ",
             LATTICE_UI_COLOR_TEXT_PRIMARY) != LATTICE_UI_RESULT_OK ||
      append("Activate the project link", LATTICE_UI_COLOR_ACCENT, 0,
             "https://example.org/lattice") != LATTICE_UI_RESULT_OK) {
    if (error != nullptr) *error = "unable to add rich text showcase spans";
    return false;
  }
  return true;
}

}  // namespace showcase

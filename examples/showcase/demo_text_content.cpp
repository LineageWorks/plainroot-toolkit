#include "demo_text_content.hpp"

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to build the text content showcase";
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                         uint32_t role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      role, 0.0F);
}

void link_activated(void*, const char* uri, uint32_t length) {
  std::fprintf(stderr, "plainroot-toolkit-showcase: link activated: %.*s\n",
               static_cast<int>(length), uri);
}

}  // namespace

bool append_text_content_view(plainroot_ui_context* context,
                              plainroot_ui_widget* parent,
                              std::string* error) {
  auto* column = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* title = label(context, "Rich text and links",
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* description = label(
      context,
      "Select text with the pointer or Shift+Arrow keys. Tab moves through "
      "links; Enter activates the focused link.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* paragraph = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  auto* note = plainroot_ui_callout_create_v1(
      context, PLAINROOT_UI_COLOR_PRIMARY_V3, 0.0F);
  auto* note_text = label(
      context, "Callouts can contain ordinary UI widgets.",
      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* divider = plainroot_ui_divider_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL,
      PLAINROOT_UI_COLOR_SURFACE_CONTAINER_V3, 0.0F);
  auto* disclosure = plainroot_ui_disclosure_create_v1(
      context, "Expandable details", 18, 1, 0.0F, nullptr, nullptr);
  auto* disclosure_text = label(
      context, "Disclosure content participates in normal layout.",
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const char* code = "int main() {\n  return 0;\n}";
  auto* code_block = plainroot_ui_code_block_create_v1(
      context, code, static_cast<uint32_t>(std::string_view(code).size()),
      540.0F, 3, 0.0F);
  auto* standalone_link = plainroot_ui_link_create_v1(
      context, "Standalone link", 15, "https://example.org/plainroot", 27,
      0.0F, link_activated, nullptr);
  if (column == nullptr || title == nullptr || description == nullptr ||
      paragraph == nullptr || note == nullptr || note_text == nullptr ||
      divider == nullptr || disclosure == nullptr || disclosure_text == nullptr ||
      code_block == nullptr || standalone_link == nullptr ||
      !add_child(parent, column, error) ||
      !add_child(column, title, error) ||
      !add_child(column, description, error) ||
      !add_child(column, paragraph, error) ||
      !add_child(column, note, error) ||
      !add_child(note, note_text, error) ||
      !add_child(column, divider, error) ||
      !add_child(column, disclosure, error) ||
      !add_child(disclosure, disclosure_text, error) ||
      !add_child(column, code_block, error) ||
      !add_child(column, standalone_link, error))
    return false;

  const auto append = [paragraph](const char* text, uint32_t color,
                                  uint32_t decorations = 0,
                                  const char* uri = nullptr) {
    const auto text_length =
        static_cast<uint32_t>(std::string_view(text).size());
    const auto uri_length = uri == nullptr
        ? 0u : static_cast<uint32_t>(std::string_view(uri).size());
    return plainroot_ui_rich_text_append_v1(
        paragraph, text, text_length, color, decorations, uri, uri_length,
        uri == nullptr ? nullptr : link_activated, nullptr);
  };

  if (append("Rich text joins ", PLAINROOT_UI_COLOR_ON_SURFACE_V3) !=
          PLAINROOT_UI_RESULT_OK ||
      append("styled spans", PLAINROOT_UI_COLOR_PRIMARY_V3,
             PLAINROOT_UI_RICH_TEXT_UNDERLINE) != PLAINROOT_UI_RESULT_OK ||
      append(" into one wrapping paragraph. Inline code looks like ",
             PLAINROOT_UI_COLOR_ON_SURFACE_V3) != PLAINROOT_UI_RESULT_OK ||
      append("plainroot_ui_rich_text_append_v1",
             PLAINROOT_UI_COLOR_ON_SURFACE_V3, PLAINROOT_UI_RICH_TEXT_CODE) !=
          PLAINROOT_UI_RESULT_OK ||
      append(". Select part of this text to inspect selection behavior. ",
             PLAINROOT_UI_COLOR_ON_SURFACE_V3) != PLAINROOT_UI_RESULT_OK ||
      append("Activate the project link", PLAINROOT_UI_COLOR_PRIMARY_V3, 0,
             "https://example.org/plainroot") != PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr) *error = "unable to add rich text showcase spans";
    return false;
  }
  return true;
}

}  // namespace showcase

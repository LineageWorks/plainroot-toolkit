#pragma once

#include <plainroot/ui/content.h>

#include <string_view>

namespace showcase::detail {

inline plainroot_ui_widget* make_paragraph(plainroot_ui_context* context,
                                           const char* text,
                                           uint32_t color_role) {
  if (context == nullptr || text == nullptr) return nullptr;
  auto* widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr) return nullptr;
  if (plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          color_role, 0, nullptr, 0, nullptr, nullptr) !=
      PLAINROOT_UI_RESULT_OK) {
    (void)plainroot_ui_widget_destroy_subtree_v1(widget);
    return nullptr;
  }
  return widget;
}

}  // namespace showcase::detail

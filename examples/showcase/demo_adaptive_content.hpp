#pragma once

#include <plainroot/ui/widgets.h>

#include <array>
#include <string>

namespace showcase {

class AdaptiveContentShowcase final {
public:
  struct ItemBinding {
    AdaptiveContentShowcase* owner = nullptr;
    uint32_t index = 0;
  };

  bool append(plainroot_ui_context* context, plainroot_ui_widget* parent,
              std::string* error);
  static void item_activated(void* user_data, plainroot_ui_widget* button);
  static void compact_item_activated(void* user_data,
                                     plainroot_ui_widget* button);
  static void compact_sheet_close_activated(void* user_data,
                                            plainroot_ui_widget* button);

private:
  void select_item(uint32_t index);
  void show_compact_details(uint32_t index);
  void close_compact_details();

  plainroot_ui_context* context_ = nullptr;
  std::array<ItemBinding, 3> item_bindings_{};
  plainroot_ui_widget* medium_detail_title_ = nullptr;
  plainroot_ui_widget* medium_detail_summary_ = nullptr;
  plainroot_ui_widget* wide_detail_title_ = nullptr;
  plainroot_ui_widget* wide_detail_summary_ = nullptr;
  plainroot_ui_widget* compact_sheet_title_ = nullptr;
  plainroot_ui_widget* compact_sheet_summary_ = nullptr;
  plainroot_ui_widget* compact_sheet_ = nullptr;
};

}  // namespace showcase

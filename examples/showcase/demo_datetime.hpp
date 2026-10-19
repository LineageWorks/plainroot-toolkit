#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

class DateTimeShowcase final {
 public:
  bool append(plainroot_ui_context* context, plainroot_ui_widget* parent,
              const std::string& language_tag, std::string* error);

 private:
  enum class ActivePicker { none, date, time };

  static void show_date_activated(void* data, plainroot_ui_widget* button);
  static void show_time_activated(void* data, plainroot_ui_widget* button);
  static void date_changed(void* data, plainroot_ui_widget* picker);
  static void calendar_changed(void* data, plainroot_ui_widget* dropdown);
  static void time_changed(void* data, plainroot_ui_widget* picker);
  static void date_cancel_activated(void* data, plainroot_ui_widget* button);
  static void date_done_activated(void* data, plainroot_ui_widget* button);
  static void time_cancel_activated(void* data, plainroot_ui_widget* button);
  static void time_done_activated(void* data, plainroot_ui_widget* button);
  static void modal_dismissed(void* data, uint32_t reason);

  void show_picker(ActivePicker picker);
  void dismiss_picker(const char* message);
  void update_date_summary();
  void update_time_summary();
  void set_status(const char* message);

  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* date_picker_ = nullptr;
  plainroot_ui_widget* calendar_dropdown_ = nullptr;
  plainroot_ui_widget* time_picker_ = nullptr;
  plainroot_ui_widget* date_dialog_ = nullptr;
  plainroot_ui_widget* time_dialog_ = nullptr;
  plainroot_ui_widget* date_scroll_ = nullptr;
  plainroot_ui_widget* time_scroll_ = nullptr;
  plainroot_ui_widget* date_summary_ = nullptr;
  plainroot_ui_widget* time_summary_ = nullptr;
  plainroot_ui_widget* status_ = nullptr;
  ActivePicker active_picker_ = ActivePicker::none;
  bool use_24_hour_time_ = true;
  std::string dismissal_message_;
};

}  // namespace showcase

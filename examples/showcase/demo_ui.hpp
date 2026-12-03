#pragma once

#include "demo_datetime.hpp"
#include "demo_range_media.hpp"
#include "demo_task_progress.hpp"

#include <plainroot/ui/widgets.h>
#include <plainroot/system_info/system_info.h>
#include <plainroot/toolkit/toolkit.h>
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
#include <plainroot/toolkit_lua/toolkit_lua.h>
#endif

#include <array>
#include <string_view>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace showcase {

class TreeShowcaseDemo;
class AdaptiveContentShowcase;

class DemoUi final {
public:
  DemoUi();
  ~DemoUi();
  DemoUi(const DemoUi&) = delete;
  DemoUi& operator=(const DemoUi&) = delete;

  bool initialize(const std::string& font_path, const char* language_tag,
                  std::string* error);
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  bool reload_lua_view(std::string* error);
#endif
  bool show_about_dialog(std::string* error);
  void update_system_info(const plainroot_system_info_snapshot_v1& snapshot);
  void set_snackbar_status(const char* message, bool announce = true);
  void show_snackbar(plainroot_ui_widget* snackbar, uint32_t duration_ms,
                     const char* success_message);
  void dismiss_snackbar();
  void set_window(plainroot_toolkit_window* window) noexcept {
    window_ = window;
  }
  bool start_sample_task(plainroot_toolkit_application* application);
  void stop_sample_task();
  plainroot_ui_context* context() const noexcept { return context_; }
  bool right_to_left() const noexcept { return rtl_; }
  plainroot_toolkit_navigation_host* navigation_host() const noexcept {
    return navigation_host_;
  }
  plainroot_ui_result_v1 set_image_resource(plainroot_render_image_id image_id);

private:
  enum class Action { change_theme };
  enum class ExampleDialog { none, alert, confirmation };
  struct ButtonBinding {
    DemoUi* owner;
    Action action;
  };

  bool configure_app_bar_demo(plainroot_ui_widget* parent, std::string* error);
  void update_app_bar_demo(uint32_t mode);
  struct PageInfo { std::string_view title; std::string_view description; };
  std::array<PageInfo, 19> page_info_{};
  static void app_bar_about_activated(void* data, plainroot_ui_widget* button);
  bool app_bar_back_navigation_ = false;
  static void app_bar_home_activated(void* data, plainroot_ui_widget* button);
  static void app_bar_info_activated(void* data, plainroot_ui_widget* button);
  static void app_bar_theme_activated(void* data, plainroot_ui_widget* button);
  static void app_bar_both_menus(void* data, plainroot_ui_widget* button);
  static void app_bar_one_action(void* data, plainroot_ui_widget* button);
  static void app_bar_disabled_action(void* data, plainroot_ui_widget* button);
  static void app_bar_global_only(void* data, plainroot_ui_widget* button);
  static void app_bar_toggle_navigation(void* data, plainroot_ui_widget* button);
  static void button_activated(void* data, plainroot_ui_widget* button);
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  static const char* translate_lua_message(
      void* data, const char* message_utf8, uint32_t message_length,
      const char* context_utf8, uint32_t context_length,
      uint32_t* translated_length);
  static void dispatch_lua_action(void* data, const char* action_id_utf8,
                                  uint32_t action_id_length);
  static void dispatch_lua_string_changed(
      void* data, const char* binding_id_utf8, uint32_t binding_id_length,
      const char* value_utf8, uint32_t value_length);
  static void dispatch_lua_boolean_changed(
      void* data, const char* binding_id_utf8, uint32_t binding_id_length,
      uint32_t checked);
  static void dispatch_lua_number_changed(
      void* data, const char* binding_id_utf8, uint32_t binding_id_length,
      double value);
  void sync_lua_view_values() noexcept;
#endif
  static void show_action_snackbar_activated(void* data,
                                             plainroot_ui_widget* button);
  static void show_persistent_snackbar_activated(void* data,
                                                plainroot_ui_widget* button);
  static void dismiss_snackbar_activated(void* data,
                                         plainroot_ui_widget* button);
  static void snackbar_action_activated(void* data,
                                        plainroot_ui_widget* button);
  static void toggle_indeterminate_progress_activated(
      void* data, plainroot_ui_widget* button);
  static void stop_indeterminate_progress_activated(
      void* data, plainroot_ui_widget* button);
  static void toggle_progress_activated(void* data,
                                       plainroot_ui_widget* button);
  static void restart_progress_activated(void* data,
                                        plainroot_ui_widget* button);
  static void progress_tick(void* data);
  static void show_alert_activated(void* data,
                                  plainroot_ui_widget* button);
  static void show_confirmation_activated(void* data,
                                          plainroot_ui_widget* button);
  static void acknowledge_alert_activated(void* data,
                                         plainroot_toolkit_window* window);
  static void cancel_confirmation_activated(void* data,
                                            plainroot_toolkit_window* window);
  static void confirm_confirmation_activated(void* data,
                                             plainroot_toolkit_window* window);
  static void example_dialog_dismissed(void* data,
                                      plainroot_toolkit_window* window,
                                      plainroot_toolkit_dialog_dismiss_reason_v1
                                          reason);
  static void show_bottom_sheet_activated(void* data,
                                          plainroot_ui_widget* button);
  static void show_end_sheet_activated(void* data,
                                       plainroot_ui_widget* button);
  static void motion_fade_in_activated(void* data,
                                       plainroot_ui_widget* button);
  static void motion_fade_out_activated(void* data,
                                        plainroot_ui_widget* button);
  static void motion_crossfade_activated(void* data,
                                         plainroot_ui_widget* button);
  static void motion_reduced_motion_changed(
      void* data, plainroot_ui_widget* control);
  static void motion_duration_scale_changed(
      void* data, plainroot_ui_widget* control);
  static void motion_navigate_forward_activated(
      void* data, plainroot_ui_widget* button);
  static void motion_navigate_backward_activated(
      void* data, plainroot_ui_widget* button);
  static void copy_link_activated(void* data, plainroot_ui_widget* button);
  static void close_sheet_activated(void* data, plainroot_ui_widget* button);
  static void example_sheet_dismissed(
      void* data, plainroot_toolkit_window* window,
      plainroot_toolkit_sheet_dismiss_reason_v1 reason);
  void sample_task_loop(std::stop_token stop_token);
  void toggle_sample_progress();
  void restart_sample_progress();
  void update_sample_progress();
  void set_indeterminate_progress_running(bool running);
  void set_sample_progress(float value);
  void set_progress_worker_running(bool running);
  void show_example_dialog(ExampleDialog kind, const char* failure_message);
  void show_example_sheet(plainroot_ui_widget* root, bool side_sheet,
                          const char* failure_message);
  void dismiss_example_sheet(const char* status_message);
  void set_dialog_status(const char* message);
  void set_sheet_status(const char* message);
  bool build_screen(std::string* error);
  bool create_button(plainroot_ui_widget* parent, const char* text, Action action,
                     std::string* error);
  bool apply_action(Action action, std::string* error);

  std::vector<std::unique_ptr<ButtonBinding>> button_bindings_;
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  plainroot_toolkit_lua_view* lua_view_ = nullptr;
  std::string lua_display_name_ = "Plainroot user";
  bool lua_notifications_enabled_ = false;
  double lua_notification_level_ = 50.0;
#endif
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_navigation_host* navigation_host_ = nullptr;
  plainroot_toolkit_app_bar* desktop_header_ = nullptr;
  plainroot_ui_widget* app_bar_global_menu_ = nullptr;
  plainroot_ui_widget* app_bar_demo_menu_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  bool rtl_ = false;
  std::string language_tag_ = "en";
  std::unique_ptr<DateTimeShowcase> date_time_demo_;
  std::unique_ptr<TreeShowcaseDemo> tree_demo_;
  std::unique_ptr<AdaptiveContentShowcase> adaptive_content_demo_;
  plainroot_ui_widget* cpu_info_label_ = nullptr;
  plainroot_ui_widget* memory_info_label_ = nullptr;
  plainroot_ui_widget* dialogs_status_label_ = nullptr;
  ExampleDialog active_example_dialog_ = ExampleDialog::none;
  plainroot_ui_widget* bottom_sheet_root_ = nullptr;
  plainroot_ui_widget* end_sheet_root_ = nullptr;
  plainroot_ui_widget* sheets_status_label_ = nullptr;
  plainroot_ui_widget* motion_presence_sample_ = nullptr;
  plainroot_ui_widget* motion_crossfade_switcher_ = nullptr;
  bool motion_presence_visible_ = true;
  bool motion_reduced_preview_ = false;
  double motion_duration_scale_ = 1.0;
  plainroot_ui_widget* action_snackbar_ = nullptr;
  plainroot_ui_widget* persistent_snackbar_ = nullptr;
  plainroot_ui_widget* snackbar_status_label_ = nullptr;
  plainroot_ui_widget* indeterminate_toggle_button_ = nullptr;
  plainroot_ui_widget* indeterminate_linear_indicator_ = nullptr;
  plainroot_ui_widget* indeterminate_circular_indicator_ = nullptr;
  plainroot_ui_widget* indeterminate_wavy_linear_indicator_ = nullptr;
  plainroot_ui_widget* indeterminate_wavy_circular_indicator_ = nullptr;
  plainroot_ui_widget* progress_indicator_ = nullptr;
  plainroot_ui_widget* determinate_circular_indicator_ = nullptr;
  plainroot_ui_widget* determinate_wavy_linear_indicator_ = nullptr;
  plainroot_ui_widget* determinate_wavy_circular_indicator_ = nullptr;
  plainroot_ui_widget* progress_label_ = nullptr;
  plainroot_ui_widget* wavy_progress_label_ = nullptr;
  plainroot_ui_widget* progress_toggle_button_ = nullptr;
  float sample_progress_ = 0.0F;
  bool sample_task_running_ = false;
  bool indeterminate_progress_running_ = true;
  plainroot_toolkit_application* progress_application_ = nullptr;
  std::mutex progress_mutex_;
  std::condition_variable_any progress_wake_;
  bool progress_worker_running_ = false;
  SampleTaskProgress sample_task_progress_;
  std::uint64_t sample_task_generation_ = 0U;
  std::jthread progress_thread_;
  plainroot_ui_theme_preset_v1 theme_preset_ = PLAINROOT_UI_THEME_DARK;
  RangeMediaShowcase range_media_showcase_;
  plainroot_ui_widget *image_icon_button_ = nullptr;
  plainroot_ui_widget *rich_text_sample_ = nullptr;
};

} // namespace showcase

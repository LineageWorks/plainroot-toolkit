#pragma once

#include "demo_media.hpp"

#include <plainroot/ui/widgets.h>
#include <plainroot/system_info/system_info.h>
#include <plainroot/toolkit/toolkit.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace showcase {

class DemoUi final {
public:
  DemoUi() = default;
  ~DemoUi();
  DemoUi(const DemoUi&) = delete;
  DemoUi& operator=(const DemoUi&) = delete;

  bool initialize(const std::string& font_path, const char* language_tag,
                  std::string* error);
  bool show_dialog(std::string* error);
  bool close_dialog(std::string* error);
  void update_system_info(const plainroot_system_info_snapshot_v1& snapshot);
  void set_snackbar_status(const char* message);
  void show_snackbar(plainroot_ui_widget* snackbar, uint32_t duration_ms,
                     const char* success_message);
  void dismiss_snackbar();
  bool start_media(plainroot_toolkit_application* application,
                   plainroot_toolkit_window* window);
  void stop_media();
  plainroot_ui_context* context() const noexcept { return context_; }
  plainroot_ui_result_v1 set_image_resource(plainroot_render_image_id image_id);

private:
  enum class Action { open_dialog, close_dialog, change_theme };
  struct ButtonBinding {
    DemoUi* owner;
    Action action;
  };

  static void button_activated(void* data, plainroot_ui_widget* button);
  static void show_action_snackbar_activated(void* data,
                                             plainroot_ui_widget* button);
  static void show_persistent_snackbar_activated(void* data,
                                                plainroot_ui_widget* button);
  static void dismiss_snackbar_activated(void* data,
                                         plainroot_ui_widget* button);
  static void snackbar_action_activated(void* data,
                                        plainroot_ui_widget* button);
  static void advance_progress_activated(void* data,
                                         plainroot_ui_widget* button);
  void advance_download_progress();
  bool build_screen(std::string* error);
  bool build_dialog(std::string* error);
  bool create_button(plainroot_ui_widget* parent, const char* text, Action action,
                     std::string* error);
  bool apply_action(Action action, std::string* error);

  std::vector<std::unique_ptr<ButtonBinding>> button_bindings_;
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  bool rtl_ = false;
  plainroot_ui_widget* image_widget_ = nullptr;
  plainroot_ui_widget* cpu_info_label_ = nullptr;
  plainroot_ui_widget* memory_info_label_ = nullptr;
  plainroot_render_image_id image_id_ = 0;
  plainroot_ui_widget* modal_root_ = nullptr;
  plainroot_ui_widget* action_snackbar_ = nullptr;
  plainroot_ui_widget* persistent_snackbar_ = nullptr;
  plainroot_ui_widget* snackbar_status_label_ = nullptr;
  plainroot_ui_widget* progress_indicator_ = nullptr;
  plainroot_ui_widget* progress_label_ = nullptr;
  float download_progress_ = 0.35F;
  plainroot_ui_theme_preset_v1 theme_preset_ = PLAINROOT_UI_THEME_DARK;
  MediaView media_view_;
};

} // namespace showcase

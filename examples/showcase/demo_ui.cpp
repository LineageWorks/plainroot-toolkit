#include "demo_ui.hpp"
#include "demo_cards.hpp"
#include "demo_dialogs.hpp"
#include "demo_icons_buttons.hpp"
#include "demo_markdown.hpp"
#include "demo_menus.hpp"
#include "demo_styling.hpp"
#include "demo_status.hpp"
#include "demo_system_info.hpp"
#include "demo_sheets.hpp"
#include "i18n.hpp"

#include <plainroot/i18n/i18n.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <new>
#include <string_view>
#include <system_error>

namespace showcase {
namespace {

void set_error(std::string *error, std::string_view message) {
  if (error != nullptr)
    *error = message;
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error, _("unable to add a widget to the showcase window"));
  return false;
}

} // namespace

void DemoUi::navigation_changed(void* data,
                                plainroot_ui_widget* navigation) {
  auto* self = static_cast<DemoUi*>(data);
  int32_t selected = 0;
  uint32_t has_selection = 0;
  uint32_t active = 0;
  if (self == nullptr ||
      plainroot_ui_list_box_get_value_v1(
          navigation, &selected, &has_selection) != PLAINROOT_UI_RESULT_OK ||
      has_selection == 0 || selected < 0 || self->views_ == nullptr ||
      plainroot_ui_view_switcher_get_active_v1(self->views_, &active) !=
          PLAINROOT_UI_RESULT_OK ||
      active == static_cast<uint32_t>(selected))
    return;

  if (plainroot_ui_view_switcher_set_active_v1(
          self->views_, static_cast<uint32_t>(selected)) ==
          PLAINROOT_UI_RESULT_OK &&
      self->scroll_area_ != nullptr)
    (void)plainroot_ui_scroll_area_set_offset_v1(self->scroll_area_, 0.0F,
                                                0.0F);
}

DemoUi::~DemoUi() {
  stop_progress_simulator();
  plainroot_toolkit_app_bar_destroy(app_bar_);
  app_bar_ = nullptr;
  if (context_ != nullptr)
    plainroot_ui_context_destroy(context_);
}

plainroot_ui_result_v1
DemoUi::set_image_resource(plainroot_render_image_id image_id) {
  image_id_ = image_id;
  return image_widget_ == nullptr ? PLAINROOT_UI_RESULT_OK
                                  : plainroot_ui_image_set_resource_v1(
                                        image_widget_, image_id_, 96, 64);
}

void DemoUi::update_system_info(
    const plainroot_system_info_snapshot_v1 &snapshot) {
  showcase::update_system_info_labels(
      cpu_info_label_, memory_info_label_, snapshot.valid_fields,
      snapshot.cpu_usage_percent, snapshot.memory_used_bytes,
      snapshot.memory_total_bytes);
}

bool DemoUi::start_media(plainroot_toolkit_application *application,
                         plainroot_toolkit_window *window) {
  window_ = window;
  return media_view_.start(application, window);
}

void DemoUi::stop_media() { media_view_.stop(); }

void DemoUi::set_indeterminate_progress_running(bool running) {
  const auto set_running = [running](plainroot_ui_widget* indicator) {
    if (indicator == nullptr) return;
    if (running)
      (void)plainroot_ui_progress_indicator_set_indeterminate_v1(indicator,
                                                                 1U);
    (void)plainroot_ui_progress_indicator_set_running_v1(
        indicator, running ? 1U : 0U);
  };
  set_running(indeterminate_linear_indicator_);
  set_running(indeterminate_circular_indicator_);
  set_running(indeterminate_wavy_linear_indicator_);
  set_running(indeterminate_wavy_circular_indicator_);
  indeterminate_progress_running_ = running;
  if (indeterminate_toggle_button_ != nullptr) {
    const char* text = running ? _("Pause") : _("Start");
    (void)plainroot_ui_widget_set_text_v1(
        indeterminate_toggle_button_, text,
        static_cast<uint32_t>(std::string_view(text).size()));
  }
}

bool DemoUi::start_progress_simulator(
    plainroot_toolkit_application* application) {
  if (application == nullptr || progress_thread_.joinable())
    return false;
  progress_application_ = application;
  try {
    progress_thread_ = std::jthread(
        [this](std::stop_token stop_token) {
          progress_simulation_loop(stop_token);
        });
  } catch (const std::system_error&) {
    progress_application_ = nullptr;
    return false;
  } catch (const std::bad_alloc&) {
    progress_application_ = nullptr;
    return false;
  }
  return true;
}

void DemoUi::stop_progress_simulator() {
  if (progress_thread_.joinable()) {
    progress_thread_.request_stop();
    progress_wake_.notify_all();
    progress_thread_.join();
  }
  set_progress_worker_running(false);
  progress_application_ = nullptr;
  download_running_ = false;
}

void DemoUi::progress_simulation_loop(std::stop_token stop_token) {
  while (!stop_token.stop_requested()) {
    std::unique_lock lock(progress_mutex_);
    progress_wake_.wait(lock, stop_token,
                        [this] { return progress_worker_running_; });
    if (stop_token.stop_requested())
      break;
    const bool paused = progress_wake_.wait_for(
        lock, stop_token, std::chrono::milliseconds(200),
        [this] { return !progress_worker_running_; });
    if (stop_token.stop_requested())
      break;
    if (paused)
      continue;
    auto* application = progress_application_;
    lock.unlock();
    if (application == nullptr)
      break;
    (void)plainroot_toolkit_application_post_v1(
        application, progress_tick, this, nullptr);
  }
}

bool DemoUi::show_dialog(std::string *error) {
  return apply_action(Action::open_dialog, error);
}

bool DemoUi::close_dialog(std::string *error) {
  return apply_action(Action::close_dialog, error);
}

bool DemoUi::initialize(const std::string &font_path, const char *language_tag,
                        std::string *error) {
  language_tag_ = language_tag == nullptr ? "en" : language_tag;

  plainroot_ui_theme_v3 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v3(theme_preset_, &theme) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to create the default UI theme"));
    return false;
  }
  plainroot_ui_context_options_v1 options_v1{};
  options_v1.struct_size = sizeof(options_v1);
  options_v1.font_data = nullptr;
  options_v1.font_data_size = 0;
  rtl_ = plainroot_i18n_get_layout_direction_for_tag_v1(language_tag_.c_str()) ==
         PLAINROOT_I18N_LAYOUT_DIRECTION_RTL;
  options_v1.text_direction =
      rtl_ ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  options_v1.language = language_tag_.c_str();
  plainroot_ui_context_options_v2 options_v2{};
  options_v2.struct_size = sizeof(options_v2);
  options_v2.base = options_v1;
  plainroot_ui_context_options_v3 options_v3{};
  options_v3.struct_size = sizeof(options_v3);
  options_v3.base = options_v2;
  options_v3.theme = &theme.base;
  plainroot_ui_context_options_v4 options_v4{};
  options_v4.struct_size = sizeof(options_v4);
  options_v4.base = options_v3;
  options_v4.theme = &theme;
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language_tag_.c_str();
  font_options.font_file_utf8 = font_path.empty() ? nullptr : font_path.c_str();
  auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0) {
    plainroot_toolkit_font_set_destroy(fonts);
    set_error(error,
              _("unable to resolve system fonts for the active language"));
    return false;
  }
  plainroot_ui_context_options_v5 options_v5{};
  options_v5.struct_size = sizeof(options_v5);
  options_v5.base = options_v4;
  context_ =
      plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options_v5);
  plainroot_toolkit_font_set_destroy(fonts);
  if (context_ == nullptr) {
    set_error(error, _("unable to create the UI context"));
    return false;
  }
  if (!showcase::configure_styling(context_, error))
    return false;
  if (build_screen(error))
    return true;
  if (error != nullptr && error->empty())
    *error = _("unable to build the showcase UI screen");
  return false;
}

void DemoUi::button_activated(void *data, plainroot_ui_widget *) {
  auto *binding = static_cast<ButtonBinding *>(data);
  std::string error;
  if (!binding->owner->apply_action(binding->action, &error))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
}

void DemoUi::set_snackbar_status(const char* message) {
  if (snackbar_status_label_ == nullptr || message == nullptr)
    return;
  (void)plainroot_ui_widget_set_text_v1(
      snackbar_status_label_, message,
      static_cast<uint32_t>(std::string_view(message).size()));
}

void DemoUi::set_progress_worker_running(bool running) {
  {
    std::lock_guard lock(progress_mutex_);
    progress_worker_running_ = running;
  }
  progress_wake_.notify_all();
}

void DemoUi::set_download_progress(float value) {
  download_progress_ = std::clamp(value, 0.0F, 1.0F);
  if (progress_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        progress_indicator_, download_progress_);
  if (determinate_circular_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_circular_indicator_, download_progress_);
  if (determinate_wavy_linear_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_wavy_linear_indicator_, download_progress_);
  if (determinate_wavy_circular_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_wavy_circular_indicator_, download_progress_);
  if (progress_label_ == nullptr && wavy_progress_label_ == nullptr)
    return;
  const auto percent = static_cast<unsigned int>(
      download_progress_ * 100.0F + 0.5F);
  const auto text = i18n::format_number(percent) + "%";
  if (progress_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        progress_label_, text.c_str(), static_cast<uint32_t>(text.size()));
  if (wavy_progress_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        wavy_progress_label_, text.c_str(), static_cast<uint32_t>(text.size()));
}

void DemoUi::toggle_download_progress() {
  if (progress_indicator_ == nullptr || progress_toggle_button_ == nullptr)
    return;
  if (download_running_) {
    download_running_ = false;
    set_progress_worker_running(false);
    const char* text = _("Start progress");
    (void)plainroot_ui_widget_set_text_v1(
        progress_toggle_button_, text,
        static_cast<uint32_t>(std::string_view(text).size()));
    return;
  }
  if (download_progress_ >= 1.0F)
    set_download_progress(0.0F);
  download_running_ = true;
  set_progress_worker_running(true);
  const char* text = _("Pause progress");
  (void)plainroot_ui_widget_set_text_v1(
      progress_toggle_button_, text,
      static_cast<uint32_t>(std::string_view(text).size()));
}

void DemoUi::restart_download_progress() {
  if (progress_indicator_ == nullptr || progress_toggle_button_ == nullptr)
    return;
  set_download_progress(0.0F);
  download_running_ = true;
  set_progress_worker_running(true);
  const char* text = _("Pause progress");
  (void)plainroot_ui_widget_set_text_v1(
      progress_toggle_button_, text,
      static_cast<uint32_t>(std::string_view(text).size()));
}

void DemoUi::advance_download_progress() {
  if (!download_running_ || progress_indicator_ == nullptr)
    return;
  const float next = download_progress_ + 0.02F;
  set_download_progress(next >= 0.995F ? 1.0F : next);
  if (download_progress_ >= 1.0F) {
    download_running_ = false;
    set_progress_worker_running(false);
    const char* text = _("Start progress");
    (void)plainroot_ui_widget_set_text_v1(
        progress_toggle_button_, text,
        static_cast<uint32_t>(std::string_view(text).size()));
  }
}

void DemoUi::show_snackbar(plainroot_ui_widget* snackbar,
                           uint32_t duration_ms,
                           const char* success_message) {
  if (window_ == nullptr || snackbar == nullptr ||
      plainroot_toolkit_window_show_snackbar_v1(
          window_, snackbar, duration_ms) != PLAINROOT_TOOLKIT_RESULT_OK) {
    set_snackbar_status(_("Unable to show the snackbar."));
    return;
  }
  set_snackbar_status(success_message);
}

void DemoUi::dismiss_snackbar() {
  if (window_ == nullptr ||
      plainroot_toolkit_window_dismiss_snackbar_v1(window_) !=
          PLAINROOT_TOOLKIT_RESULT_OK) {
    set_snackbar_status(_("Unable to dismiss the snackbar."));
    return;
  }
  set_snackbar_status(_("Snackbar dismissed."));
}

void DemoUi::show_action_snackbar_activated(void* data,
                                            plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_snackbar(self->action_snackbar_, 4000U, _("File saved"));
}

void DemoUi::show_persistent_snackbar_activated(void* data,
                                               plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_snackbar(self->persistent_snackbar_, 0U,
                        _("Synchronization complete"));
}

void DemoUi::dismiss_snackbar_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->dismiss_snackbar();
}

void DemoUi::snackbar_action_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->set_snackbar_status(_("Last save undone."));
}

void DemoUi::toggle_indeterminate_progress_activated(
    void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->set_indeterminate_progress_running(
        !self->indeterminate_progress_running_);
}

void DemoUi::stop_indeterminate_progress_activated(
    void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr) {
    self->set_indeterminate_progress_running(false);
    const auto stop = [](plainroot_ui_widget* indicator) {
      if (indicator != nullptr)
        (void)plainroot_ui_progress_indicator_set_indeterminate_v1(indicator,
                                                                   0U);
    };
    stop(self->indeterminate_linear_indicator_);
    stop(self->indeterminate_circular_indicator_);
    stop(self->indeterminate_wavy_linear_indicator_);
    stop(self->indeterminate_wavy_circular_indicator_);
  }
}

void DemoUi::toggle_progress_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->toggle_download_progress();
}

void DemoUi::restart_progress_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->restart_download_progress();
}

void DemoUi::progress_tick(void* data) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->advance_download_progress();
}

void DemoUi::show_alert_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_example_dialog(ExampleDialog::alert,
                              _("unable to show the alert dialog"));
}

void DemoUi::show_confirmation_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_example_dialog(ExampleDialog::confirmation,
        _("unable to show the confirmation dialog"));
}

void DemoUi::acknowledge_alert_activated(void* data,
                                         plainroot_toolkit_window*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->set_dialog_status(_("Alert acknowledged."));
}

void DemoUi::cancel_confirmation_activated(void* data,
                                            plainroot_toolkit_window*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->set_dialog_status(_("Draft kept."));
}

void DemoUi::confirm_confirmation_activated(void* data,
                                             plainroot_toolkit_window*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->set_dialog_status(_("Draft discarded in this demo."));
}

void DemoUi::example_dialog_dismissed(void* data, plainroot_toolkit_window*,
                                      plainroot_toolkit_dialog_dismiss_reason_v1
                                          reason) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr)
    return;
  const auto dismissed_dialog = self->active_example_dialog_;
  self->active_example_dialog_ = ExampleDialog::none;
  if (reason == PLAINROOT_TOOLKIT_DIALOG_DISMISS_PROGRAMMATIC)
    return;
  if (dismissed_dialog == ExampleDialog::alert)
    self->set_dialog_status(_("Alert dismissed."));
  else if (dismissed_dialog == ExampleDialog::confirmation)
    self->set_dialog_status(_("Draft kept."));
}

void DemoUi::set_dialog_status(const char* message) {
  if (dialogs_status_label_ == nullptr || message == nullptr)
    return;
  (void)plainroot_ui_widget_set_text_v1(
      dialogs_status_label_, message,
      static_cast<uint32_t>(std::string_view(message).size()));
}

void DemoUi::set_sheet_status(const char* message) {
  if (sheets_status_label_ == nullptr || message == nullptr)
    return;
  (void)plainroot_ui_widget_set_text_v1(
      sheets_status_label_, message,
      static_cast<uint32_t>(std::string_view(message).size()));
}

void DemoUi::show_bottom_sheet_activated(void* data,
                                         plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_example_sheet(self->bottom_sheet_root_,
                             false,
                             _("unable to open the bottom sheet"));
}

void DemoUi::show_end_sheet_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->show_example_sheet(self->end_sheet_root_, true,
                             _("unable to open the side sheet"));
}

void DemoUi::copy_link_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->dismiss_example_sheet(_("Link copied in this demo."));
}

void DemoUi::close_sheet_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->dismiss_example_sheet(_("Details closed."));
}

void DemoUi::example_sheet_dismissed(
    void* data, plainroot_toolkit_window*,
    plainroot_toolkit_sheet_dismiss_reason_v1 reason) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr)
    return;
  if (reason != PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC)
    self->set_sheet_status(_("Sheet dismissed."));
}

void DemoUi::show_example_sheet(plainroot_ui_widget* root, bool side_sheet,
                                const char* failure_message) {
  if (window_ == nullptr || root == nullptr) {
    set_sheet_status(failure_message);
    return;
  }
  plainroot_toolkit_sheet_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.width = side_sheet ? 420.0F : 560.0F;
  options.dismissed = example_sheet_dismissed;
  options.user_data = this;
  const auto result = side_sheet
      ? plainroot_toolkit_window_show_side_sheet_v1(window_, root, &options)
      : plainroot_toolkit_window_show_bottom_sheet_v1(window_, root, &options);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    set_sheet_status(failure_message);
  }
}

void DemoUi::dismiss_example_sheet(const char* status_message) {
  if (window_ == nullptr ||
      plainroot_toolkit_window_dismiss_sheet_v1(window_) !=
          PLAINROOT_TOOLKIT_RESULT_OK) {
    set_sheet_status(_("unable to close the sheet"));
    return;
  }
  set_sheet_status(status_message);
}

void DemoUi::show_example_dialog(ExampleDialog kind,
                                 const char* failure_message) {
  if (window_ == nullptr) {
    set_dialog_status(failure_message);
    return;
  }
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.text_direction = rtl_ ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.width = 560.0F;
  options.dismissed = example_dialog_dismissed;
  options.user_data = this;
  active_example_dialog_ = kind;
  plainroot_toolkit_result_v1 result = PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (kind == ExampleDialog::alert) {
    const char* title = _("Connection restored");
    const char* message = _("You're back online. Your changes are syncing.");
    const char* action = _("Got it");
    options.title_utf8 = title;
    options.title_length = static_cast<uint32_t>(std::string_view(title).size());
    options.message_utf8 = message;
    options.message_length =
        static_cast<uint32_t>(std::string_view(message).size());
    options.primary_action_utf8 = action;
    options.primary_action_length =
        static_cast<uint32_t>(std::string_view(action).size());
    options.primary_action = acknowledge_alert_activated;
    result = plainroot_toolkit_window_show_alert_dialog_v1(window_, &options);
  } else if (kind == ExampleDialog::confirmation) {
    const char* title = _("Discard this draft?");
    const char* message = _("Your unsaved changes will be permanently discarded.");
    const char* primary = _("Discard");
    const char* secondary = _("Keep editing");
    options.title_utf8 = title;
    options.title_length = static_cast<uint32_t>(std::string_view(title).size());
    options.message_utf8 = message;
    options.message_length =
        static_cast<uint32_t>(std::string_view(message).size());
    options.primary_action_utf8 = primary;
    options.primary_action_length =
        static_cast<uint32_t>(std::string_view(primary).size());
    options.secondary_action_utf8 = secondary;
    options.secondary_action_length =
        static_cast<uint32_t>(std::string_view(secondary).size());
    options.primary_action = confirm_confirmation_activated;
    options.secondary_action = cancel_confirmation_activated;
    result = plainroot_toolkit_window_show_confirmation_dialog_v1(
        window_, &options);
  }
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    active_example_dialog_ = ExampleDialog::none;
    set_dialog_status(failure_message);
  }
}

bool DemoUi::create_button(plainroot_ui_widget *parent, const char *text,
                           Action action, std::string *error) {
  auto binding = std::make_unique<ButtonBinding>(ButtonBinding{this, action});
  const auto *label = text == nullptr ? "" : text;
  const auto length = static_cast<uint32_t>(std::string_view(label).size());
  auto *button = plainroot_ui_button_create_v1(context_, label, length, 0.0F,
                                               button_activated, binding.get());
  if (button == nullptr || !add_child(parent, button, error))
    return false;
  button_bindings_.push_back(std::move(binding));
  return true;
}

bool DemoUi::build_screen(std::string *error) {
  date_time_demo_.reset();
  plainroot_toolkit_app_bar_destroy(app_bar_);
  app_bar_ = nullptr;
  if (plainroot_ui_context_clear(context_) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to clear the previous UI screen"));
    return false;
  }
  scroll_area_ = nullptr;
  views_ = nullptr;
  button_bindings_.clear();
  image_widget_ = nullptr;
  cpu_info_label_ = nullptr;
  memory_info_label_ = nullptr;
  action_snackbar_ = nullptr;
  persistent_snackbar_ = nullptr;
  snackbar_status_label_ = nullptr;
  dialogs_status_label_ = nullptr;
  active_example_dialog_ = ExampleDialog::none;
  indeterminate_toggle_button_ = nullptr;
  indeterminate_progress_running_ = true;
  indeterminate_linear_indicator_ = nullptr;
  indeterminate_circular_indicator_ = nullptr;
  indeterminate_wavy_linear_indicator_ = nullptr;
  indeterminate_wavy_circular_indicator_ = nullptr;
  determinate_circular_indicator_ = nullptr;
  determinate_wavy_linear_indicator_ = nullptr;
  determinate_wavy_circular_indicator_ = nullptr;
  set_progress_worker_running(false);
  download_running_ = false;
  progress_indicator_ = nullptr;
  progress_label_ = nullptr;
  wavy_progress_label_ = nullptr;
  progress_toggle_button_ = nullptr;
  download_progress_ = 0.35F;
  auto *root = plainroot_ui_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  auto *window_root = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto *page_padding = plainroot_ui_padding_create_v1(context_, 24.0F, 16.0F,
                                                      24.0F, 16.0F, 1.0F);
  auto *content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 14.0F, 1.0F);
  if (root == nullptr || window_root == nullptr || page_padding == nullptr ||
      content == nullptr ||
      !add_child(root, page_padding, error) ||
      !add_child(page_padding, content, error)) {
    set_error(error, _("unable to create the showcase window layout"));
    return false;
  }
  scroll_area_ = root;

  const char *app_title = _("PlainrootDE Toolkit Showcase");
  plainroot_toolkit_app_bar_options_v1 app_bar_options{};
  app_bar_options.struct_size = sizeof(app_bar_options);
  app_bar_options.title_utf8 = app_title;
  app_bar_options.title_length =
      static_cast<uint32_t>(std::string_view(app_title).size());
  if (plainroot_toolkit_app_bar_create_v1(context_, &app_bar_options,
                                          &app_bar_) !=
          PLAINROOT_TOOLKIT_RESULT_OK ||
      !add_child(window_root,
                 plainroot_toolkit_app_bar_get_widget_v1(app_bar_), error) ||
      !add_child(window_root, root, error)) {
    set_error(error, _("unable to create the showcase app bar"));
    return false;
  }

  const char *description = _("Choose a section from the sidebar to browse "
                              "widgets and toolkit features.");
  auto *detail = plainroot_ui_label_create_v1(
      context_, description,
      static_cast<uint32_t>(std::string_view(description).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!add_child(content, detail, error))
    return false;

  auto *workspace = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 20.0F, 1.0F);
  auto *navigation_panel = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto *navigation_heading = plainroot_ui_label_create_v1(
      context_, _("Sections"),
      static_cast<uint32_t>(std::string_view(_("Sections")).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *views = plainroot_ui_view_switcher_create_v1(context_, 1.0F);
  auto *navigation = plainroot_ui_list_box_create_v1(context_, 4.0F, 0.0F,
                                                     navigation_changed, this);
  views_ = views;
  auto *forms_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *choices_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *range_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *markdown_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *system_info_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *styling_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *icons_buttons_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *cards_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *menus_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *status_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *dialogs_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *sheets_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *date_time_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *forms_columns = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto *forms_left = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto *forms_right = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto *choices_columns = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto *choices_left = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto *choices_right = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto *range_columns = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto *range_left = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto *range_right = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  if (workspace == nullptr || navigation_panel == nullptr ||
      navigation_heading == nullptr || navigation == nullptr ||
      views == nullptr || forms_page == nullptr || choices_page == nullptr ||
      range_page == nullptr || markdown_page == nullptr ||
      system_info_page == nullptr || styling_page == nullptr ||
      icons_buttons_page == nullptr || cards_page == nullptr ||
      menus_page == nullptr ||
      status_page == nullptr || dialogs_page == nullptr ||
      sheets_page == nullptr || date_time_page == nullptr ||
      forms_columns == nullptr || forms_left == nullptr ||
      forms_right == nullptr || choices_columns == nullptr ||
      choices_left == nullptr || choices_right == nullptr ||
      range_columns == nullptr || range_left == nullptr ||
      range_right == nullptr || !add_child(content, workspace, error) ||
      // Horizontal boxes mirror their children for RTL, so keep the logical
      // navigation-before-content order in every locale.
      !add_child(workspace, navigation_panel, error) ||
      !add_child(workspace, views, error) ||
      !add_child(navigation_panel, navigation_heading, error) ||
      !add_child(navigation_panel, navigation, error) ||
      !add_child(views, forms_page, error) ||
      !add_child(views, choices_page, error) ||
      !add_child(views, range_page, error) ||
      !add_child(views, markdown_page, error) ||
      !add_child(views, system_info_page, error) ||
      !add_child(views, styling_page, error) ||
      !add_child(views, icons_buttons_page, error) ||
      !add_child(views, cards_page, error) ||
      !add_child(views, menus_page, error) ||
      !add_child(views, status_page, error) ||
      !add_child(views, dialogs_page, error) ||
      !add_child(views, sheets_page, error) ||
      !add_child(views, date_time_page, error) ||
      !add_child(forms_page, forms_columns, error) ||
      !add_child(forms_columns, forms_left, error) ||
      !add_child(forms_columns, forms_right, error) ||
      !add_child(choices_page, choices_columns, error) ||
      !add_child(choices_columns, choices_left, error) ||
      !add_child(choices_columns, choices_right, error) ||
      !add_child(range_page, range_columns, error) ||
      !add_child(range_columns, range_left, error) ||
      !add_child(range_columns, range_right, error) ||
      !showcase::append_markdown_view(context_, markdown_page, error) ||
      !showcase::append_system_info_view(context_, system_info_page,
                                         &cpu_info_label_, &memory_info_label_,
                                         error) ||
      !media_view_.append(context_, range_right, error))
    return false;
  if (!showcase::append_styling_view(context_, styling_page, error))
    return false;
  if (!showcase::append_icons_buttons_view(context_, icons_buttons_page, error))
    return false;
  if (!showcase::append_cards_view(context_, cards_page, error))
    return false;
  if (!showcase::append_menus_view(context_, menus_page, error))
    return false;
  if (!showcase::append_status_view(
          context_, status_page, show_action_snackbar_activated,
          show_persistent_snackbar_activated, dismiss_snackbar_activated,
          snackbar_action_activated,
          toggle_indeterminate_progress_activated,
          stop_indeterminate_progress_activated, toggle_progress_activated,
          restart_progress_activated, this,
          &action_snackbar_, &persistent_snackbar_, &snackbar_status_label_,
          &indeterminate_toggle_button_,
          &indeterminate_linear_indicator_,
          &indeterminate_circular_indicator_,
          &indeterminate_wavy_linear_indicator_,
          &indeterminate_wavy_circular_indicator_,
          &progress_indicator_, &determinate_circular_indicator_,
          &determinate_wavy_linear_indicator_,
          &determinate_wavy_circular_indicator_,
          &progress_label_, &wavy_progress_label_, &progress_toggle_button_,
          error))
    return false;
  if (!showcase::append_dialogs_view(
          context_, dialogs_page, show_alert_activated,
          show_confirmation_activated, this, &dialogs_status_label_, error))
    return false;
  if (!showcase::append_sheets_view(
          context_, sheets_page, show_bottom_sheet_activated,
          show_end_sheet_activated, copy_link_activated,
          close_sheet_activated, this, &bottom_sheet_root_, &end_sheet_root_,
          &sheets_status_label_, error))
    return false;

  try {
    date_time_demo_ = std::make_unique<DateTimeShowcase>();
  } catch (const std::bad_alloc&) {
    set_error(error, _("unable to create the date and time showcase"));
    return false;
  }
  if (!date_time_demo_->append(context_, date_time_page, language_tag_, error))
    return false;

  const auto add_navigation_option = [&](const char *label, int32_t value) {
    auto *option = plainroot_ui_list_box_option_create_v1(
        context_, label, static_cast<uint32_t>(std::string_view(label).size()),
        value, 0.0F);
    return add_child(navigation, option, error);
  };
  if (!add_navigation_option(_("Text & forms"), 0) ||
      !add_navigation_option(_("Choices"), 1) ||
      !add_navigation_option(_("Range & media"), 2) ||
      !add_navigation_option(_("Markdown"), 3) ||
      !add_navigation_option(_("System info"), 4) ||
      !add_navigation_option(_("Styling"), 5) ||
      !add_navigation_option(_("Icons & buttons"), 6) ||
      !add_navigation_option(_("Cards and chips"), 7) ||
      !add_navigation_option(_("Menus & tooltips"), 8) ||
      !add_navigation_option(_("Progress & feedback"), 9) ||
      !add_navigation_option(_("Dialogs"), 10) ||
      !add_navigation_option(_("Sheets"), 11) ||
      !add_navigation_option(_("Date & time"), 12) ||
      plainroot_ui_list_box_set_value_v1(navigation, 0) !=
          PLAINROOT_UI_RESULT_OK)
    return false;

  const char *name_label = _("Display name");
  const char *name_help = _("Enter a name for this device.");
  const char *name_hint = _("e.g. Workstation");
  auto *name_field = plainroot_ui_form_field_create_v1(
      context_, name_label,
      static_cast<uint32_t>(std::string_view(name_label).size()), name_help,
      static_cast<uint32_t>(std::string_view(name_help).size()), 6.0F, 0.0F);
  auto *text_input = plainroot_ui_text_field_create_v1(
      context_, "", 0, name_hint,
      static_cast<uint32_t>(std::string_view(name_hint).size()), 128, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_left, name_field, error) ||
      !add_child(name_field, text_input, error))
    return false;

  const char *notes_label = _("Notes");
  const char *notes_help = _(
      "Scroll to browse all lines. Double-click a word or triple-click a line, "
      "then drag to extend the selection.");
  const char *notes_hint = _("Write a few lines...");
  const char *notes_text =
      _("First line\nSecond line\nThird line\nFourth line\nFifth line\n"
        "Sixth line\nSeventh line\nEighth line");
  auto *notes_field = plainroot_ui_form_field_create_v1(
      context_, notes_label,
      static_cast<uint32_t>(std::string_view(notes_label).size()), notes_help,
      static_cast<uint32_t>(std::string_view(notes_help).size()), 6.0F, 0.0F);
  auto *notes_area = plainroot_ui_text_area_create_v1(
      context_, notes_text,
      static_cast<uint32_t>(std::string_view(notes_text).size()), notes_hint,
      static_cast<uint32_t>(std::string_view(notes_hint).size()), 2048, 4, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_left, notes_field, error) ||
      !add_child(notes_field, notes_area, error))
    return false;

  const char *checkbox_label = _("Start with the desktop");
  auto *checkbox = plainroot_ui_checkbox_create_v1(
      context_, checkbox_label,
      static_cast<uint32_t>(std::string_view(checkbox_label).size()), 1, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_right, checkbox, error))
    return false;

  const char *switch_label = _("Enable notifications");
  auto *toggle = plainroot_ui_switch_create_v1(
      context_, switch_label,
      static_cast<uint32_t>(std::string_view(switch_label).size()), 1, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_right, toggle, error))
    return false;

  const char *volume_label = _("Volume");
  auto *volume = plainroot_ui_slider_create_v1(
      context_, volume_label,
      static_cast<uint32_t>(std::string_view(volume_label).size()), 0.0, 100.0,
      1.0, 65.0, 0.0F, nullptr, nullptr);
  if (!add_child(range_left, volume, error))
    return false;

  const char *scale_label = _("Scale");
  auto *scale = plainroot_ui_number_stepper_create_v1(
      context_, scale_label,
      static_cast<uint32_t>(std::string_view(scale_label).size()), 0.5, 3.0,
      0.1, 1.0, 0.0F, nullptr, nullptr);
  if (!add_child(range_left, scale, error))
    return false;

  const char *list_heading = _("Startup behavior");
  auto *list_label = plainroot_ui_label_create_v1(
      context_, list_heading,
      static_cast<uint32_t>(std::string_view(list_heading).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *list_box =
      plainroot_ui_list_box_create_v1(context_, 4.0F, 0.0F, nullptr, nullptr);
  auto *list_item_a = plainroot_ui_list_box_option_create_v1(
      context_, _("Restore last session"),
      static_cast<uint32_t>(std::string_view(_("Restore last session")).size()),
      1, 0.0F);
  auto *list_item_b = plainroot_ui_list_box_option_create_v1(
      context_, _("Open a clean session"),
      static_cast<uint32_t>(std::string_view(_("Open a clean session")).size()),
      2, 0.0F);
  if (!add_child(choices_left, list_label, error) ||
      !add_child(choices_left, list_box, error) ||
      !add_child(list_box, list_item_a, error) ||
      !add_child(list_box, list_item_b, error) ||
      plainroot_ui_list_box_set_value_v1(list_box, 1) !=
          PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to create the list box example"));
    return false;
  }

  const char *dropdown_heading = _("Appearance preset");
  auto *dropdown_label = plainroot_ui_label_create_v1(
      context_, dropdown_heading,
      static_cast<uint32_t>(std::string_view(dropdown_heading).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *dropdown = plainroot_ui_dropdown_create_v1(
      context_, _("Choose a preset"),
      static_cast<uint32_t>(std::string_view(_("Choose a preset")).size()),
      0.0F, nullptr, nullptr);
  const char *presets[] = {_("Wallpaper colors"), _("Dark"), _("Light")};
  if (!add_child(choices_left, dropdown_label, error) ||
      !add_child(choices_left, dropdown, error))
    return false;
  for (int32_t index = 0; index < 3; ++index) {
    const auto *preset = presets[index];
    auto *option = plainroot_ui_list_box_option_create_v1(
        context_, preset,
        static_cast<uint32_t>(std::string_view(preset).size()), index, 0.0F);
    if (!add_child(dropdown, option, error))
      return false;
  }
  if (plainroot_ui_dropdown_set_value_v1(dropdown, 0) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to select the initial dropdown option"));
    return false;
  }

  const char *password_label = _("Password");
  const char *password_help = _("The value is masked while editing.");
  auto *password_field = plainroot_ui_form_field_create_v1(
      context_, password_label,
      static_cast<uint32_t>(std::string_view(password_label).size()),
      password_help,
      static_cast<uint32_t>(std::string_view(password_help).size()), 6.0F,
      0.0F);
  auto *password_input = plainroot_ui_password_field_create_v1(
      context_, "", 0, _("Enter a password"),
      static_cast<uint32_t>(std::string_view(_("Enter a password")).size()),
      128, 0.0F, nullptr, nullptr);
  if (!add_child(forms_left, password_field, error) ||
      !add_child(password_field, password_input, error))
    return false;

  const char *search_label = _("Search");
  const char *search_help =
      _("Search fields use the same UTF-8 editing contract.");
  auto *search_field = plainroot_ui_search_field_create_v1(
      context_, "", 0, _("Search settings"),
      static_cast<uint32_t>(std::string_view(_("Search settings")).size()), 256,
      0.0F, nullptr, nullptr);
  auto *search_form_field = plainroot_ui_form_field_create_v1(
      context_, search_label,
      static_cast<uint32_t>(std::string_view(search_label).size()), search_help,
      static_cast<uint32_t>(std::string_view(search_help).size()), 6.0F, 0.0F);
  if (!add_child(forms_left, search_form_field, error) ||
      !add_child(search_form_field, search_field, error))
    return false;

  const char *radio_heading = _("Color preference");
  auto *radio_label = plainroot_ui_label_create_v1(
      context_, radio_heading,
      static_cast<uint32_t>(std::string_view(radio_heading).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *radio_group = plainroot_ui_radio_group_create_v1(context_, 6.0F, 0.0F,
                                                         nullptr, nullptr);
  if (!add_child(choices_right, radio_label, error) ||
      !add_child(choices_right, radio_group, error))
    return false;
  const char *choices[] = {_("System"), _("Light"), _("Dark")};
  for (int32_t index = 0; index < 3; ++index) {
    const auto *choice = choices[index];
    auto *option = plainroot_ui_radio_button_create_v1(
        context_, choice,
        static_cast<uint32_t>(std::string_view(choice).size()), index, 0.0F);
    if (!add_child(radio_group, option, error))
      return false;
  }
  if (plainroot_ui_radio_group_set_value_v1(radio_group, 0) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to select the initial color preference"));
    return false;
  }

  const char *preview_label = _("Image widget");
  auto *preview_heading = plainroot_ui_label_create_v1(
      context_, preview_label,
      static_cast<uint32_t>(std::string_view(preview_label).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char *preview_accessible_name = _("Color gradient preview");
  image_widget_ = plainroot_ui_image_create_v1(
      context_, image_id_, 96, 64, 180.0F, 120.0F,
      PLAINROOT_UI_IMAGE_FIT_CONTAIN, preview_accessible_name,
      static_cast<uint32_t>(std::string_view(preview_accessible_name).size()),
      0.0F);
  if (!add_child(range_right, preview_heading, error) ||
      !add_child(range_right, image_widget_, error))
    return false;

  if (!create_button(range_right, _("Change theme"), Action::change_theme,
                     error)) {
    return false;
  }
  if (plainroot_ui_context_set_root_v1(context_, window_root) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to set the showcase window content"));
    return false;
  }
  return true;
}

bool DemoUi::build_dialog(std::string *error) {
  if (modal_root_ != nullptr)
    return true;
  modal_root_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL,
                                           14.0F, 0.0F);
  if (modal_root_ == nullptr) {
    set_error(error, _("unable to create the showcase modal dialog"));
    return false;
  }
  const char *heading = _("About this demo");
  const char *description =
      _("This in-window modal keeps focus here until you close it.");
  auto *title = plainroot_ui_label_create_v1(
      context_, heading,
      static_cast<uint32_t>(std::string_view(heading).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *detail = plainroot_ui_label_create_v1(
      context_, description,
      static_cast<uint32_t>(std::string_view(description).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!add_child(modal_root_, title, error) ||
      !add_child(modal_root_, detail, error) ||
      !create_button(modal_root_, _("Close dialog"), Action::close_dialog,
                     error))
    return false;
  return true;
}

bool DemoUi::apply_action(Action action, std::string *error) {
  switch (action) {
  case Action::open_dialog:
    if (!build_dialog(error))
      return false;
    {
      plainroot_ui_modal_options_v1 options{};
      options.struct_size = sizeof(options);
      options.dismiss_on_escape = 1;
      options.dismiss_on_backdrop = 0;
      if (plainroot_ui_context_show_modal_v1(context_, modal_root_, &options,
                                             nullptr, nullptr) !=
          PLAINROOT_UI_RESULT_OK) {
        set_error(error, _("unable to show the showcase modal dialog"));
        return false;
      }
    }
    return true;
  case Action::close_dialog:
    if (plainroot_ui_context_dismiss_modal_v1(context_) !=
        PLAINROOT_UI_RESULT_OK) {
      set_error(error, _("unable to close the showcase modal dialog"));
      return false;
    }
    return true;
  case Action::change_theme: {
    theme_preset_ = theme_preset_ == PLAINROOT_UI_THEME_DARK
                        ? PLAINROOT_UI_THEME_LIGHT
                    : theme_preset_ == PLAINROOT_UI_THEME_LIGHT
                        ? PLAINROOT_UI_THEME_HIGH_CONTRAST
                        : PLAINROOT_UI_THEME_DARK;
    plainroot_ui_theme_v3 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v3(theme_preset_, &theme) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v3(context_, &theme) !=
            PLAINROOT_UI_RESULT_OK) {
      set_error(error, _("unable to apply the selected theme"));
      return false;
    }
    return true;
  }
  }
  return false;
}

} // namespace showcase

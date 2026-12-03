#include "demo_ui.hpp"
#include "demo_adaptive_content.hpp"
#include "demo_cards.hpp"
#include "demo_dialogs.hpp"
#include "demo_icons_buttons.hpp"
#include "demo_markdown.hpp"
#include "demo_menus.hpp"
#include "demo_motion.hpp"
#include "demo_styling.hpp"
#include "demo_status.hpp"
#include "demo_system_info.hpp"
#include "demo_sheets.hpp"
#include "demo_tree.hpp"
#include "i18n.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/content.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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

plainroot_ui_result_v1 set_rich_text_sample(plainroot_ui_widget *widget,
                                           plainroot_render_image_id image_id) {
  const auto span = [](std::string_view text, uint32_t decorations = 0) {
    return plainroot_ui_rich_text_span_v2{sizeof(plainroot_ui_rich_text_span_v2),
        {sizeof(plainroot_ui_rich_text_span_v1), text.data(), static_cast<uint32_t>(text.size()),
         PLAINROOT_UI_COLOR_ON_SURFACE_V3, decorations, nullptr, 0, nullptr, nullptr},
        0, 0, 0, 0};
  };
  auto image = span(_("Sample track artwork"));
  image.image_id = image_id;
  image.image_width = 30;
  image.image_height = 20;
  const std::array spans{
      span(_("Bold text"), PLAINROOT_UI_RICH_TEXT_BOLD), span("\n"),
      span(_("Italic text"), PLAINROOT_UI_RICH_TEXT_ITALIC), span("\n"),
      span(_("Underlined text"), PLAINROOT_UI_RICH_TEXT_UNDERLINE), span(" "), image};
  const auto cleared = plainroot_ui_rich_text_clear_v1(widget);
  return cleared == PLAINROOT_UI_RESULT_OK
      ? plainroot_ui_rich_text_append_spans_v2(widget, spans.data(), spans.size()) : cleared;
}

constexpr size_t kSampleCopyChunkBytes = 64U * 1024U;
constexpr auto kSampleCopyInterval = std::chrono::milliseconds(180);

} // namespace

DemoUi::DemoUi() = default;

DemoUi::~DemoUi() {
  stop_sample_task();
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  if (lua_view_ != nullptr) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_destroy_v1(
        lua_view_, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.data());
    lua_view_ = nullptr;
  }
#endif
  plainroot_toolkit_app_bar_destroy(desktop_header_);
  plainroot_toolkit_navigation_host_destroy(navigation_host_);
  navigation_host_ = nullptr;
  if (context_ != nullptr)
    plainroot_ui_context_destroy(context_);
}

#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
bool DemoUi::reload_lua_view(std::string* error) {
  if (lua_view_ == nullptr) {
    set_error(error, "Lua UI view is unavailable");
    return false;
  }
  std::array<char, 512> reload_error{};
  const auto result = plainroot_toolkit_lua_view_reload_v1(
      lua_view_, reload_error.data(), reload_error.size());
  if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    set_error(error, reload_error.data());
    return false;
  }
  sync_lua_view_values();
  if (error != nullptr) error->clear();
  return true;
}

void DemoUi::sync_lua_view_values() noexcept {
  if (lua_view_ == nullptr) return;
  constexpr std::string_view display_name_binding = "display_name";
  constexpr std::string_view notifications_binding =
      "notifications_enabled";
  constexpr std::string_view notification_level_binding =
      "notification_level";
  std::array<char, 256> error{};
  const char* string_value = nullptr;
  uint32_t string_length = 0;
  if (plainroot_toolkit_lua_view_get_string_v1(
          lua_view_, display_name_binding.data(),
          static_cast<uint32_t>(display_name_binding.size()), &string_value,
          &string_length, error.data(), error.size()) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    try {
      lua_display_name_.assign(string_value == nullptr ? "" : string_value,
                               string_length);
    } catch (...) {
    }
  }
  uint32_t boolean_value = 0;
  if (plainroot_toolkit_lua_view_get_boolean_v1(
          lua_view_, notifications_binding.data(),
          static_cast<uint32_t>(notifications_binding.size()), &boolean_value,
          error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
    lua_notifications_enabled_ = boolean_value != 0;
  double number_value = 0.0;
  if (plainroot_toolkit_lua_view_get_number_v1(
          lua_view_, notification_level_binding.data(),
          static_cast<uint32_t>(notification_level_binding.size()),
          &number_value, error.data(), error.size()) ==
      PLAINROOT_TOOLKIT_LUA_RESULT_OK)
    lua_notification_level_ = number_value;
}
#endif

plainroot_ui_result_v1
DemoUi::set_image_resource(plainroot_render_image_id image_id) {
  const auto result = range_media_showcase_.set_artwork_resource(image_id);
  if (result != PLAINROOT_UI_RESULT_OK) return result;
  if (image_icon_button_ != nullptr) {
    const auto icon = plainroot_ui_icon_button_set_image_v1(image_icon_button_, image_id, 96, 64);
    if (icon != PLAINROOT_UI_RESULT_OK) return icon;
  }
  return rich_text_sample_ != nullptr ? set_rich_text_sample(rich_text_sample_, image_id)
                                      : PLAINROOT_UI_RESULT_OK;
}

void DemoUi::update_system_info(
    const plainroot_system_info_snapshot_v1 &snapshot) {
  showcase::update_system_info_labels(
      cpu_info_label_, memory_info_label_, snapshot.valid_fields,
      snapshot.cpu_usage_percent, snapshot.memory_used_bytes,
      snapshot.memory_total_bytes);
}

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

bool DemoUi::start_sample_task(
    plainroot_toolkit_application* application) {
  if (application == nullptr || progress_thread_.joinable())
    return false;
  {
    std::lock_guard lock(progress_mutex_);
    progress_application_ = application;
  }
  try {
    progress_thread_ = std::jthread(
        [this](std::stop_token stop_token) {
          sample_task_loop(stop_token);
        });
  } catch (const std::system_error&) {
    std::lock_guard lock(progress_mutex_);
    progress_application_ = nullptr;
    return false;
  } catch (const std::bad_alloc&) {
    std::lock_guard lock(progress_mutex_);
    progress_application_ = nullptr;
    return false;
  }
  return true;
}

void DemoUi::stop_sample_task() {
  if (progress_thread_.joinable()) {
    progress_thread_.request_stop();
    progress_wake_.notify_all();
    progress_thread_.join();
  }
  set_progress_worker_running(false);
  {
    std::lock_guard lock(progress_mutex_);
    progress_application_ = nullptr;
  }
  sample_task_running_ = false;
}

void DemoUi::sample_task_loop(std::stop_token stop_token) {
  std::array<uint8_t, kSampleCopyChunkBytes> source{};
  std::array<uint8_t, kSampleCopyChunkBytes> destination{};
  for (size_t index = 0; index < source.size(); ++index)
    source[index] = static_cast<uint8_t>((index * 37U + 11U) & 0xffU);

  while (!stop_token.stop_requested()) {
    std::unique_lock lock(progress_mutex_);
    progress_wake_.wait(lock, stop_token,
                        [this] { return progress_worker_running_; });
    if (stop_token.stop_requested())
      break;
    if (sample_task_progress_.complete()) {
      progress_worker_running_ = false;
      continue;
    }
    const uint64_t generation = sample_task_generation_;
    lock.unlock();

    std::copy(source.begin(), source.end(), destination.begin());
    const bool chunk_matches =
        std::equal(source.begin(), source.end(), destination.begin());

    lock.lock();
    if (generation != sample_task_generation_)
      continue;
    if (!chunk_matches) {
      progress_worker_running_ = false;
      continue;
    }
    sample_task_progress_.record_completed_work_unit();
    const bool complete = sample_task_progress_.complete();
    if (complete)
      progress_worker_running_ = false;
    auto* application = progress_application_;
    lock.unlock();

    if (application == nullptr)
      break;
    (void)plainroot_toolkit_application_post_v1(
        application, progress_tick, this, nullptr);

    if (complete)
      continue;
    lock.lock();
    progress_wake_.wait_for(
        lock, stop_token, kSampleCopyInterval,
        [this, generation] {
          return !progress_worker_running_ ||
                 generation != sample_task_generation_;
        });
  }
}

bool DemoUi::show_about_dialog(std::string *error) {
  if (window_ == nullptr) {
    set_error(error, _("unable to show the About dialog"));
    return false;
  }
  const char *title = _("About");
  const char *version = _("Version");
  const char *credits = _("Credits");
  const char *close = _("Close");
  plainroot_toolkit_about_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.text_direction = rtl_ ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  options.title_utf8 = title;
  options.title_length = static_cast<uint32_t>(std::string_view(title).size());
  options.version_label_utf8 = version;
  options.version_label_length =
      static_cast<uint32_t>(std::string_view(version).size());
  options.credits_heading_utf8 = credits;
  options.credits_heading_length =
      static_cast<uint32_t>(std::string_view(credits).size());
  options.close_action_utf8 = close;
  options.close_action_length =
      static_cast<uint32_t>(std::string_view(close).size());
  if (plainroot_toolkit_window_show_about_dialog_v1(window_, &options) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("unable to show the About dialog"));
    return false;
  }
  if (error != nullptr) error->clear();
  return true;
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
  auto *fonts = plainroot_toolkit_font_set_create_with_emphasis_v1(&font_options);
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

#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
const char* DemoUi::translate_lua_message(
    void*, const char* message_utf8, uint32_t message_length,
    const char* context_utf8, uint32_t context_length,
    uint32_t* translated_length) {
  if (message_utf8 == nullptr || context_utf8 == nullptr ||
      translated_length == nullptr)
    return nullptr;
  try {
    thread_local std::string translated_storage;
    const std::string message(message_utf8, message_length);
    const std::string context(context_utf8, context_length);
    const char* translated = plainroot_i18n_pgettext_v1(
        "plainroot-toolkit-showcase", context.c_str(), message.c_str());
    if (translated == nullptr) return nullptr;
    translated_storage.assign(translated);
    const size_t length = translated_storage.size();
    if (length > UINT32_MAX) return nullptr;
    *translated_length = static_cast<uint32_t>(length);
    return translated_storage.c_str();
  } catch (...) {
    return nullptr;
  }
}

void DemoUi::dispatch_lua_action(void* data, const char* action_id_utf8,
                                 uint32_t action_id_length) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || action_id_utf8 == nullptr) return;
  const std::string_view action(action_id_utf8, action_id_length);
  if (action == "settings.save") {
    self->sync_lua_view_values();
    std::array<char, 8192> message{};
    std::snprintf(message.data(), message.size(),
                  _("Settings saved for %s"),
                  self->lua_display_name_.c_str());
    self->show_snackbar(self->action_snackbar_, 4000U, message.data());
  } else if (action == "settings.cancel") {
    std::array<char, 256> error{};
    bool reset_succeeded = self->lua_view_ != nullptr;
    const auto reset_binding = [&](std::string_view binding) {
      if (!reset_succeeded) return;
      const auto result = plainroot_toolkit_lua_view_reset_binding_v1(
          self->lua_view_, binding.data(),
          static_cast<uint32_t>(binding.size()), error.data(), error.size());
      if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        reset_succeeded = false;
        std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                     error.data());
      }
    };
    reset_binding("display_name");
    reset_binding("notifications_enabled");
    reset_binding("notification_level");
    if (!reset_succeeded) return;
    self->sync_lua_view_values();
    self->show_snackbar(self->action_snackbar_, 4000U,
                        _("Changes discarded"));
  }
}

void DemoUi::dispatch_lua_string_changed(
    void* data, const char* binding_id_utf8, uint32_t binding_id_length,
    const char* value_utf8, uint32_t value_length) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || binding_id_utf8 == nullptr ||
      (value_length != 0 && value_utf8 == nullptr))
    return;
  if (std::string_view(binding_id_utf8, binding_id_length) != "display_name")
    return;
  try {
    self->lua_display_name_.assign(value_utf8 == nullptr ? "" : value_utf8,
                                   value_length);
  } catch (...) {
    // Do not let an exception cross the adapter's C callback boundary.
  }
}

void DemoUi::dispatch_lua_boolean_changed(
    void* data, const char* binding_id_utf8, uint32_t binding_id_length,
    uint32_t checked) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || binding_id_utf8 == nullptr || checked > 1 ||
      std::string_view(binding_id_utf8, binding_id_length) !=
          "notifications_enabled")
    return;
  self->lua_notifications_enabled_ = checked != 0;
}

void DemoUi::dispatch_lua_number_changed(
    void* data, const char* binding_id_utf8, uint32_t binding_id_length,
    double value) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || binding_id_utf8 == nullptr ||
      std::string_view(binding_id_utf8, binding_id_length) !=
          "notification_level" || !std::isfinite(value))
    return;
  self->lua_notification_level_ = value;
}
#endif

void DemoUi::set_snackbar_status(const char* message, bool announce) {
  if (snackbar_status_label_ == nullptr || message == nullptr)
    return;
  (void)showcase::set_feedback_status_message(
      context_, snackbar_status_label_, message, announce);
}

void DemoUi::set_progress_worker_running(bool running) {
  {
    std::lock_guard lock(progress_mutex_);
    progress_worker_running_ = running;
  }
  progress_wake_.notify_all();
}

void DemoUi::set_sample_progress(float value) {
  sample_progress_ = std::clamp(value, 0.0F, 1.0F);
  if (progress_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        progress_indicator_, sample_progress_);
  if (determinate_circular_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_circular_indicator_, sample_progress_);
  if (determinate_wavy_linear_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_wavy_linear_indicator_, sample_progress_);
  if (determinate_wavy_circular_indicator_ != nullptr)
    (void)plainroot_ui_progress_indicator_set_value_v1(
        determinate_wavy_circular_indicator_, sample_progress_);
  if (progress_label_ == nullptr && wavy_progress_label_ == nullptr)
    return;
  const auto percent = static_cast<unsigned int>(
      sample_progress_ * 100.0F + 0.5F);
  const auto text = i18n::format_number(percent) + "%";
  if (progress_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        progress_label_, text.c_str(), static_cast<uint32_t>(text.size()));
  if (wavy_progress_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        wavy_progress_label_, text.c_str(), static_cast<uint32_t>(text.size()));
}

void DemoUi::toggle_sample_progress() {
  if (progress_indicator_ == nullptr || progress_toggle_button_ == nullptr)
    return;
  if (sample_task_running_) {
    sample_task_running_ = false;
    set_progress_worker_running(false);
    const char* text = _("Start progress");
    (void)plainroot_ui_widget_set_text_v1(
        progress_toggle_button_, text,
        static_cast<uint32_t>(std::string_view(text).size()));
    return;
  }
  bool finished = false;
  {
    std::lock_guard lock(progress_mutex_);
    finished = sample_task_progress_.complete();
    if (finished) {
      ++sample_task_generation_;
      sample_task_progress_.reset();
    }
  }
  if (finished)
    set_sample_progress(0.0F);
  sample_task_running_ = true;
  set_progress_worker_running(true);
  const char* text = _("Pause progress");
  (void)plainroot_ui_widget_set_text_v1(
      progress_toggle_button_, text,
      static_cast<uint32_t>(std::string_view(text).size()));
}

void DemoUi::restart_sample_progress() {
  if (progress_indicator_ == nullptr || progress_toggle_button_ == nullptr)
    return;
  {
    std::lock_guard lock(progress_mutex_);
    ++sample_task_generation_;
    sample_task_progress_.reset();
    progress_worker_running_ = true;
  }
  progress_wake_.notify_all();
  set_sample_progress(0.0F);
  sample_task_running_ = true;
  const char* text = _("Pause progress");
  (void)plainroot_ui_widget_set_text_v1(
      progress_toggle_button_, text,
      static_cast<uint32_t>(std::string_view(text).size()));
}

void DemoUi::update_sample_progress() {
  if (progress_indicator_ == nullptr)
    return;
  float value = 0.0F;
  bool complete = false;
  {
    std::lock_guard lock(progress_mutex_);
    value = sample_task_progress_.value();
    complete = sample_task_progress_.complete();
  }
  set_sample_progress(value);
  if (complete) {
    sample_task_running_ = false;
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
  // The snackbar itself already queues a polite announcement.
  set_snackbar_status(success_message, false);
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
    self->toggle_sample_progress();
}

void DemoUi::restart_progress_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->restart_sample_progress();
}

void DemoUi::progress_tick(void* data) {
  auto* self = static_cast<DemoUi*>(data);
  if (self != nullptr)
    self->update_sample_progress();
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

void DemoUi::motion_fade_in_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || self->motion_presence_sample_ == nullptr) return;
  if (self->motion_reduced_preview_ || self->motion_duration_scale_ <= 0.0) {
    if (plainroot_ui_widget_set_visible_v1(self->motion_presence_sample_, 1U) ==
        PLAINROOT_UI_RESULT_OK)
      self->motion_presence_visible_ = true;
    return;
  }
  const plainroot_ui_transition_options_v1 options{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_FADE,
      PLAINROOT_UI_TRANSITION_AXIS_NONE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      static_cast<float>(0.15 * self->motion_duration_scale_)};
  if (plainroot_ui_widget_set_visible_transition_v1(
          self->motion_presence_sample_, 1U, &options) ==
      PLAINROOT_UI_RESULT_OK)
    self->motion_presence_visible_ = true;
}

void DemoUi::motion_fade_out_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || self->motion_presence_sample_ == nullptr) return;
  if (self->motion_reduced_preview_ || self->motion_duration_scale_ <= 0.0) {
    if (plainroot_ui_widget_set_visible_v1(self->motion_presence_sample_, 0U) ==
        PLAINROOT_UI_RESULT_OK)
      self->motion_presence_visible_ = false;
    return;
  }
  const plainroot_ui_transition_options_v1 options{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_FADE,
      PLAINROOT_UI_TRANSITION_AXIS_NONE,
      PLAINROOT_UI_TRANSITION_BACKWARD,
      0U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      static_cast<float>(0.15 * self->motion_duration_scale_)};
  if (plainroot_ui_widget_set_visible_transition_v1(
          self->motion_presence_sample_, 0U, &options) ==
      PLAINROOT_UI_RESULT_OK)
    self->motion_presence_visible_ = false;
}

void DemoUi::motion_crossfade_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || self->motion_crossfade_switcher_ == nullptr) return;
  uint32_t active = 0U;
  if (plainroot_ui_view_switcher_get_active_v1(
          self->motion_crossfade_switcher_, &active) != PLAINROOT_UI_RESULT_OK)
    return;
  const uint32_t next = active == 0U ? 1U : 0U;
  if (self->motion_reduced_preview_ || self->motion_duration_scale_ <= 0.0) {
    (void)plainroot_ui_view_switcher_set_active_v1(
        self->motion_crossfade_switcher_, next);
    return;
  }
  const plainroot_ui_transition_options_v1 options{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_CROSSFADE,
      PLAINROOT_UI_TRANSITION_AXIS_NONE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      static_cast<float>(0.30 * self->motion_duration_scale_)};
  (void)plainroot_ui_view_switcher_set_active_transition_v1(
      self->motion_crossfade_switcher_, next, &options);
}

void DemoUi::motion_reduced_motion_changed(void* data,
                                            plainroot_ui_widget* control) {
  auto* self = static_cast<DemoUi*>(data);
  uint32_t checked = 0U;
  if (self == nullptr || control == nullptr ||
      plainroot_ui_switch_get_checked_v1(control, &checked) !=
          PLAINROOT_UI_RESULT_OK)
    return;
  self->motion_reduced_preview_ = checked != 0U;
  if (!self->motion_reduced_preview_) return;

  if (self->motion_presence_sample_ != nullptr)
    (void)plainroot_ui_widget_set_visible_v1(
        self->motion_presence_sample_, self->motion_presence_visible_ ? 1U : 0U);
  if (self->motion_crossfade_switcher_ != nullptr) {
    uint32_t active = 0U;
    if (plainroot_ui_view_switcher_get_active_v1(
            self->motion_crossfade_switcher_, &active) ==
        PLAINROOT_UI_RESULT_OK)
      (void)plainroot_ui_view_switcher_set_active_v1(
          self->motion_crossfade_switcher_, active);
  }
}

void DemoUi::motion_duration_scale_changed(void* data,
                                            plainroot_ui_widget* control) {
  auto* self = static_cast<DemoUi*>(data);
  double value = 1.0;
  if (self != nullptr && control != nullptr &&
      plainroot_ui_number_stepper_get_value_v1(control, &value) ==
          PLAINROOT_UI_RESULT_OK)
    self->motion_duration_scale_ = value;
}

void DemoUi::motion_navigate_forward_activated(void* data,
                                              plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || self->navigation_host_ == nullptr) return;
  const bool immediate = self->motion_reduced_preview_ ||
                         self->motion_duration_scale_ <= 0.0;
  const plainroot_ui_transition_options_v1 options{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_SHARED_AXIS,
      PLAINROOT_UI_TRANSITION_AXIS_INLINE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      static_cast<float>(0.30 * self->motion_duration_scale_)};
  const auto result = immediate
                          ? plainroot_toolkit_navigation_host_set_active_v1(
                                self->navigation_host_, 12)
                          : plainroot_toolkit_navigation_host_navigate_v2(
                                self->navigation_host_, 12,
                                PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD,
                                &options);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to navigate forward from the motion showcase"));
}

void DemoUi::motion_navigate_backward_activated(void* data,
                                               plainroot_ui_widget*) {
  auto* self = static_cast<DemoUi*>(data);
  if (self == nullptr || self->navigation_host_ == nullptr) return;
  const bool immediate = self->motion_reduced_preview_ ||
                         self->motion_duration_scale_ <= 0.0;
  const plainroot_ui_transition_options_v1 options{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_SHARED_AXIS,
      PLAINROOT_UI_TRANSITION_AXIS_INLINE,
      PLAINROOT_UI_TRANSITION_BACKWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      static_cast<float>(0.30 * self->motion_duration_scale_)};
  const auto result = immediate
                          ? plainroot_toolkit_navigation_host_set_active_v1(
                                self->navigation_host_, 8)
                          : plainroot_toolkit_navigation_host_navigate_v2(
                                self->navigation_host_, 8,
                                PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD,
                                &options);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to navigate backward from the motion showcase"));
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
  plainroot_toolkit_sheet_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base.struct_size = sizeof(options.base);
  options.base.dismiss_on_escape = 1;
  options.base.dismiss_on_backdrop = 1;
  /* Let the shared UI layout select its responsive default width. */
  options.base.width = 0.0F;
  options.base.dismissed = example_sheet_dismissed;
  options.base.user_data = this;
  options.dismiss_on_drag = 1;
  const auto result = side_sheet
      ? plainroot_toolkit_window_show_side_sheet_v2(window_, root, &options)
      : plainroot_toolkit_window_show_bottom_sheet_v2(window_, root, &options);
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
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  if (lua_view_ != nullptr) {
    std::array<char, 512> destroy_error{};
    if (plainroot_toolkit_lua_view_destroy_v1(
            lua_view_, destroy_error.data(), destroy_error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      set_error(error, destroy_error.data());
      return false;
    }
    lua_view_ = nullptr;
  }
#endif
  date_time_demo_.reset();
  plainroot_toolkit_app_bar_destroy(desktop_header_);
  desktop_header_ = nullptr;
  plainroot_toolkit_navigation_host_destroy(navigation_host_);
  navigation_host_ = nullptr;
  app_bar_global_menu_ = nullptr;
  app_bar_demo_menu_ = nullptr;
  if (plainroot_ui_context_clear(context_) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to clear the previous UI screen"));
    return false;
  }
  button_bindings_.clear();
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
  sample_task_running_ = false;
  {
    std::lock_guard lock(progress_mutex_);
    ++sample_task_generation_;
    sample_task_progress_.reset();
  }
  progress_indicator_ = nullptr;
  progress_label_ = nullptr;
  wavy_progress_label_ = nullptr;
  progress_toggle_button_ = nullptr;
  motion_presence_sample_ = nullptr;
  motion_crossfade_switcher_ = nullptr;
  motion_presence_visible_ = true;
  motion_reduced_preview_ = false;
  motion_duration_scale_ = 1.0;
  sample_progress_ = 0.0F;
  const char *app_title = _("PlainrootDE Toolkit Showcase");
  plainroot_toolkit_navigation_host_options_v1 host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.application_title_utf8 = app_title;
  host_options.application_title_length =
      static_cast<uint32_t>(std::string_view(app_title).size());
  if (plainroot_toolkit_navigation_host_create_v1(
          context_, &host_options, &navigation_host_) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("unable to create the showcase navigation layout"));
    return false;
  }
  const plainroot_ui_transition_options_v1 navigation_transition{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_FADE_THROUGH,
      PLAINROOT_UI_TRANSITION_AXIS_NONE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      0.0F};
  if (plainroot_toolkit_navigation_host_set_transition_v1(
          navigation_host_, &navigation_transition) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("unable to create the showcase navigation layout"));
    return false;
  }
  const char* open_navigation = _("Open navigation");
  const char* close_navigation = _("Close navigation");
  const plainroot_toolkit_navigation_adaptive_options_v1 adaptive{
      sizeof(adaptive), open_navigation,
      static_cast<uint32_t>(std::string_view(open_navigation).size()),
      close_navigation, static_cast<uint32_t>(std::string_view(close_navigation).size())};
  if (plainroot_toolkit_navigation_host_set_adaptive_v1(navigation_host_, &adaptive) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("unable to create the showcase navigation layout"));
    return false;
  }
  auto *forms_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *choices_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *range_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *media_page = plainroot_ui_box_create_v1(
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
  auto *motion_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *tree_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *adaptive_content_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  auto *lua_page = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
#endif
  auto *forms_columns = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      600.0F, 24.0F, 0.0F);
  auto *forms_left = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto *forms_right = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto *choices_columns = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      600.0F, 24.0F, 0.0F);
  auto *choices_left = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto *choices_right = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  if (forms_page == nullptr || choices_page == nullptr ||
      range_page == nullptr || media_page == nullptr || markdown_page == nullptr ||
      system_info_page == nullptr || styling_page == nullptr ||
      icons_buttons_page == nullptr || cards_page == nullptr ||
      menus_page == nullptr ||
      status_page == nullptr || dialogs_page == nullptr ||
      sheets_page == nullptr || date_time_page == nullptr ||
      motion_page == nullptr || tree_page == nullptr ||
      adaptive_content_page == nullptr ||
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
      lua_page == nullptr ||
#endif
      forms_columns == nullptr || forms_left == nullptr ||
      forms_right == nullptr || choices_columns == nullptr ||
      choices_left == nullptr || choices_right == nullptr ||
      !add_child(forms_page, forms_columns, error) ||
      !add_child(forms_columns, forms_left, error) ||
      !add_child(forms_columns, forms_right, error) ||
      !add_child(choices_page, choices_columns, error) ||
      !add_child(choices_columns, choices_left, error) ||
      !add_child(choices_columns, choices_right, error) ||
      !showcase::append_markdown_view(context_, markdown_page, error) ||
      !showcase::append_system_info_view(context_, system_info_page,
                                         &cpu_info_label_, &memory_info_label_,
                                         error) ||
      !range_media_showcase_.append(context_, range_page, media_page, error))
    return false;
  try {
    tree_demo_ = std::make_unique<TreeShowcaseDemo>();
  } catch (const std::bad_alloc&) {
    set_error(error, _("unable to create the Tree showcase"));
    return false;
  }
  if (!tree_demo_->append(context_, tree_page, error)) return false;
  try {
    adaptive_content_demo_ = std::make_unique<AdaptiveContentShowcase>();
  } catch (const std::bad_alloc&) {
    set_error(error, _("unable to create the adaptive content showcase"));
    return false;
  }
  if (!adaptive_content_demo_->append(context_, adaptive_content_page, error))
    return false;
  const auto add_destination = [&](uint32_t id, const char *label,
                                   const char *description, uint32_t icon,
                                   plainroot_ui_widget *page) {
    page_info_.at(id) = {label, description};
    return plainroot_toolkit_navigation_host_add_destination_v2(
               navigation_host_, id, label,
               static_cast<uint32_t>(std::string_view(label).size()), icon,
               page) == PLAINROOT_TOOLKIT_RESULT_OK;
  };
  if (!add_destination(1, _("Text & forms"),
          _("Enter a name for this device."), PLAINROOT_UI_ICON_EDIT,
                       forms_page) ||
      !add_destination(2, _("Choices"),
          _("Compare single and multiple selection controls."), PLAINROOT_UI_ICON_CHECK,
                       choices_page) ||
      !add_destination(3, _("Range"),
          _("Change the value with arrow keys or the buttons."), PLAINROOT_UI_ICON_SETTINGS,
                       range_page) ||
      !add_destination(4, _("Media"),
          _("This player is an interactive demo. It does not play audio."), PLAINROOT_UI_ICON_FAVORITE,
                       media_page) ||
      !add_destination(5, _("Markdown"),
          _("Browse the toolkit README as Markdown source or as a rendered document."), PLAINROOT_UI_ICON_INFO,
                       markdown_page) ||
      !add_destination(6, _("System info"),
          _("Live, read-only host metrics sampled from Linux procfs."), PLAINROOT_UI_ICON_INFO,
                       system_info_page) ||
      !add_destination(7, _("Styling"),
          _("Resize the window to see the card padding change."), PLAINROOT_UI_ICON_EDIT,
                       styling_page) ||
      !add_destination(8, _("Icons & buttons"),
          _("The app bar has two trailing action slots. This example swaps the page menu for one direct page action while keeping application options visible."), PLAINROOT_UI_ICON_ADD,
                       icons_buttons_page) ||
      !add_destination(9, _("Cards and chips"),
          _("Activate a chip to see its action or filter state here."), PLAINROOT_UI_ICON_FAVORITE,
                       cards_page) ||
      !add_destination(10, _("Menus & tooltips"),
          _("Scroll with the wheel or use Up and Down; keyboard focus stays visible."), PLAINROOT_UI_ICON_MORE,
                       menus_page) ||
      !add_destination(11, _("Progress & feedback"),
          _("Snackbars provide brief updates and allow a single optional action."), PLAINROOT_UI_ICON_CHECK,
                       status_page) ||
      !add_destination(12, _("Dialogs"),
          _("Compare alerts and confirmations and try their keyboard actions."), PLAINROOT_UI_ICON_INFO,
                       dialogs_page) ||
      !add_destination(13, _("Sheets"),
          _("A modal sheet rises from the bottom for a focused, short task."), PLAINROOT_UI_ICON_MENU,
                       sheets_page) ||
      !add_destination(14, _("Date & time"),
          _("Choose a wall-clock time with a clock dial or text input."), PLAINROOT_UI_ICON_SETTINGS,
                       date_time_page) ||
      !add_destination(15, _("Motion"),
          _("Replay either direction to inspect the transition more than once."), PLAINROOT_UI_ICON_MORE,
                       motion_page) ||
      !add_destination(16, _("Tree"),
          _("Browse nested items with the keyboard or pointer. Expand lazy nodes to see loading, error, and retry behavior."), PLAINROOT_UI_ICON_FOLDER,
                       tree_page)) {
    set_error(error, _("unable to add a showcase destination"));
    return false;
  }
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  if (!add_destination(17, _("Lua UI"),
          _("Explore controls declared in Lua and connected to application state."), PLAINROOT_UI_ICON_EDIT, lua_page)) {
    set_error(error, _("unable to add a showcase destination"));
    return false;
  }
#endif
  if (!add_destination(18, _("Adaptive content"),
          _("The layout changes from a single feed to list and detail panes, then adds supporting content as the window grows."), PLAINROOT_UI_ICON_INFO,
                       adaptive_content_page)) {
    set_error(error, _("unable to add a showcase destination"));
    return false;
  }
  if (!showcase::append_styling_view(context_, styling_page, error))
    return false;
  if (!configure_app_bar_demo(icons_buttons_page, error) ||
      !showcase::append_icons_buttons_view(
          context_, icons_buttons_page, &image_icon_button_, error))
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

  if (!append_motion_view(context_, motion_page, motion_fade_in_activated,
                          motion_fade_out_activated,
                          motion_crossfade_activated,
                          motion_navigate_forward_activated,
                          motion_navigate_backward_activated,
                          motion_reduced_motion_changed,
                          motion_duration_scale_changed, this,
                          &motion_presence_sample_,
                          &motion_crossfade_switcher_, error))
    return false;

#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  plainroot_toolkit_lua_view_options_v1 lua_options{};
  lua_options.struct_size = sizeof(lua_options);
  lua_options.translate = translate_lua_message;
  lua_options.action = dispatch_lua_action;
  lua_options.user_data = this;
  std::array<char, 512> lua_error{};
  if (plainroot_toolkit_lua_view_create_v1(
          context_, lua_page, SHOWCASE_LUA_VIEW_PATH, &lua_options,
          &lua_view_, lua_error.data(), lua_error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    set_error(error, lua_error.data());
    return false;
  }
  if (plainroot_toolkit_lua_view_set_string_changed_v1(
          lua_view_, dispatch_lua_string_changed, this, lua_error.data(),
          lua_error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    (void)plainroot_toolkit_lua_view_destroy_v1(
        lua_view_, lua_error.data(), lua_error.size());
    lua_view_ = nullptr;
    set_error(error, lua_error.data());
    return false;
  }
  if (plainroot_toolkit_lua_view_set_boolean_changed_v1(
          lua_view_, dispatch_lua_boolean_changed, this, lua_error.data(),
          lua_error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    (void)plainroot_toolkit_lua_view_destroy_v1(
        lua_view_, lua_error.data(), lua_error.size());
    lua_view_ = nullptr;
    set_error(error, lua_error.data());
    return false;
  }
  if (plainroot_toolkit_lua_view_set_number_changed_v1(
          lua_view_, dispatch_lua_number_changed, this, lua_error.data(),
          lua_error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    (void)plainroot_toolkit_lua_view_destroy_v1(
        lua_view_, lua_error.data(), lua_error.size());
    lua_view_ = nullptr;
    set_error(error, lua_error.data());
    return false;
  }
  sync_lua_view_values();
#endif

  const char *name_label = _("Display name");
  const char *name_help = _("Enter a name for this device.");
  const char *name_hint = _("e.g. Workstation");
  auto *name_field = plainroot_ui_form_field_create_v1(
      context_, name_label,
      static_cast<uint32_t>(std::string_view(name_label).size()), name_help,
      static_cast<uint32_t>(std::string_view(name_help).size()), 6.0F, 0.0F);
  constexpr std::string_view device_hostname =
      "workstation-conference-room-display-north-building-floor-03";
  auto *text_input = plainroot_ui_text_field_create_v1(
      context_, device_hostname.data(), static_cast<uint32_t>(device_hostname.size()),
      name_hint,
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
  if (notes_area != nullptr &&
      (plainroot_ui_text_area_set_line_numbers_v1(notes_area, 1) != PLAINROOT_UI_RESULT_OK ||
       plainroot_ui_text_area_set_wrap_column_v1(notes_area, 9) != PLAINROOT_UI_RESULT_OK))
    return false;
  const std::string_view notes(notes_text);
  const plainroot_ui_text_color_range_v1 first_line_color{
      sizeof(first_line_color), PLAINROOT_UI_COLOR_PRIMARY_V3, 0,
      std::min(notes.size(), notes.find('\n'))};
  if (first_line_color.end_utf8_byte != 0 &&
      plainroot_ui_text_area_set_color_ranges_v1(notes_area, &first_line_color, 1) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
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

  rich_text_sample_ = plainroot_ui_rich_text_create_v1(context_, 0, 0);
  if (!add_child(forms_right, rich_text_sample_, error) ||
      set_rich_text_sample(rich_text_sample_, 0) != PLAINROOT_UI_RESULT_OK)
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

  if (plainroot_ui_context_set_root_v1(
          context_, plainroot_toolkit_navigation_host_get_widget_v1(
                        navigation_host_)) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to set the showcase window content"));
    return false;
  }
  return true;
}

bool DemoUi::apply_action(Action action, std::string *error) {
  switch (action) {
  case Action::change_theme: {
    std::array<char, 512> message{};
    if (plainroot_toolkit_application_toggle_theme_variant_v1(
            progress_application_, message.data(), message.size()) !=
        PLAINROOT_TOOLKIT_RESULT_OK) {
      set_error(error, _("unable to apply the selected theme"));
      return false;
    }
    return true;
  }
  }
  return false;
}

} // namespace showcase

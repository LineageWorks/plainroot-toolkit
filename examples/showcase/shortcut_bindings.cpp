#include "shortcut_bindings.hpp"

#include "demo_ui.hpp"
#include "i18n.hpp"

#include <array>
#include <cstdio>
#include <string_view>
#include <utility>

namespace showcase {
namespace {

constexpr std::string_view kHelpAction = "help";
constexpr std::string_view kAboutAction = "about";
constexpr std::string_view kReloadAction = "reload-shortcuts";

constexpr plainroot_toolkit_shortcut_config_default_v1 kDefaults[] = {
    {sizeof(plainroot_toolkit_shortcut_config_default_v1), "help", "F1"},
    {sizeof(plainroot_toolkit_shortcut_config_default_v1), "about", "Ctrl+Shift+A"},
    {sizeof(plainroot_toolkit_shortcut_config_default_v1), "reload", "Ctrl+Shift+R"},
};

std::string chord_label(const std::string &chord) {
  uint32_t key = 0;
  uint32_t modifiers = 0;
  if (plainroot_toolkit_shortcut_parse_v1(chord.c_str(), &key, &modifiers) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    return chord;
  std::array<char, 128> buffer{};
  size_t written = 0;
  if (plainroot_toolkit_shortcut_format_v1(
          key, modifiers, buffer.data(), buffer.size(),
          &written) != PLAINROOT_TOOLKIT_RESULT_OK)
    return chord;
  return std::string(buffer.data(), written);
}

bool dismiss_active_modal(plainroot_toolkit_window *window,
                          plainroot_ui_context *context) {
  uint8_t active = 0;
  if (context == nullptr ||
      plainroot_ui_context_has_modal_v1(context, &active) !=
          PLAINROOT_UI_RESULT_OK ||
      active == 0)
    return false;
  if (plainroot_toolkit_window_dismiss_dialog_v1(window) ==
      PLAINROOT_TOOLKIT_RESULT_OK)
    return true;
  return plainroot_toolkit_window_dismiss_sheet_v1(window) ==
         PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace

std::string default_shortcut_config_path() {
  constexpr char directory[] = "toolkit-showcase";
  const auto size =
      plainroot_toolkit_shortcut_config_default_path_v1(directory, nullptr, 0);
  if (size == 0) return {};
  std::string path(size, '\0');
  if (plainroot_toolkit_shortcut_config_default_path_v1(
          directory, path.data(), path.size()) != size)
    return {};
  path.pop_back();
  return path;
}

bool ShortcutBindings::initialize(plainroot_toolkit_application *application,
                                  plainroot_toolkit_window *window, DemoUi *ui,
                                  std::string config_path, std::string *error) {
  if (application == nullptr || window == nullptr || ui == nullptr) {
    if (error != nullptr)
      *error = "shortcut bindings need an app, window, and UI";
    return false;
  }
  application_ = application;
  ui_ = ui;
  config_path_ = std::move(config_path);
  return reload(error);
}

bool ShortcutBindings::apply_settings(
    const plainroot_toolkit_shortcut_config_binding_v1 *settings) {
  std::array<plainroot_toolkit_shortcut_v1, 3> bindings{};
  const std::array<std::string_view, 3> ids = {kHelpAction, kAboutAction,
                                               kReloadAction};
  const std::array<const char *, 3> descriptions = {
      _("Show help"), _("Show About information"),
      _("Reload keyboard shortcuts")};
  const std::array<plainroot_toolkit_shortcut_fn, 3> callbacks = {
      help_activated, about_activated, reload_activated};

  for (size_t index = 0; index < bindings.size(); ++index) {
    auto &binding = bindings[index];
    binding.struct_size = sizeof(binding);
    // The toolkit copies action IDs and labels synchronously during this call.
    binding.action_id = ids[index].data();
    binding.description = descriptions[index];
    binding.key = settings[index].key;
    binding.modifiers = settings[index].modifiers;
    binding.callback = callbacks[index];
    binding.user_data = this;
  }

  return plainroot_toolkit_application_set_shortcuts_v1(
             application_, bindings.data(), bindings.size()) ==
         PLAINROOT_TOOLKIT_RESULT_OK;
}

bool ShortcutBindings::reload(std::string *error) {
  std::array<char, 2048> diagnostic{};
  const auto result = plainroot_toolkit_shortcut_config_reload_v1(
      config_path_.c_str(), kDefaults, std::size(kDefaults),
      [](void *data,
         const plainroot_toolkit_shortcut_config_binding_v1 *bindings, size_t,
         uint32_t loaded_file) -> int {
        auto *self = static_cast<ShortcutBindings *>(data);
        Settings candidate{bindings[0].chord, bindings[1].chord, bindings[2].chord};
        if (!self->apply_settings(bindings)) return 0;
        self->active_settings_ = std::move(candidate);
        if (loaded_file)
          std::fprintf(stderr,
                       "plainroot-toolkit-showcase: loaded shortcuts from %s\n",
                       self->config_path_.c_str());
        return 1;
      },
      this, diagnostic.data(), diagnostic.size());

  if (!error) return result == PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK;
  switch (result) {
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK:
    error->clear();
    return true;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_STAT_FAILED:
    *error = "unable to inspect shortcut config: " + config_path_;
    break;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_NOT_REGULAR:
    *error = "shortcut config is not a regular file: " + config_path_;
    break;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_LOAD_FAILED:
    *error = diagnostic.data();
    break;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_SCHEMA_FAILED:
    *error = diagnostic.front() ? diagnostic.data() : "shortcut config validation failed";
    break;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_CHORD:
    *error = std::string("invalid shortcut chord: ") + diagnostic.data();
    break;
  case PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_CONFLICT:
    *error = std::string("shortcut chords must be unique within the application: ") +
             diagnostic.data();
    break;
  default:
    *error = "unable to apply shortcut bindings";
    break;
  }
  return false;
}

void ShortcutBindings::show_help(plainroot_toolkit_window *window) {
  if (dismiss_active_modal(window, ui_->context()))
    return;

  const std::string message =
      std::string(_("Help")) + ": " + chord_label(active_settings_.help) +
      "\n" + std::string(_("About")) + ": " +
      chord_label(active_settings_.about) + "\n" +
      std::string(_("Reload shortcuts")) + ": " +
      chord_label(active_settings_.reload) + "\n\n" +
      _("Edit shortcuts.lua, then press the reload shortcut to apply changes.");
  const char *title = _("Keyboard shortcuts");
  const char *close = _("Close");
  plainroot_toolkit_dialog_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = title;
  options.title_length = static_cast<uint32_t>(std::string_view(title).size());
  options.message_utf8 = message.c_str();
  options.message_length = static_cast<uint32_t>(message.size());
  options.primary_action_utf8 = close;
  options.primary_action_length =
      static_cast<uint32_t>(std::string_view(close).size());
  options.text_direction =
      ui_->right_to_left() ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  if (plainroot_toolkit_window_show_alert_dialog_v1(window, &options) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to show the Help dialog"));
}

void ShortcutBindings::show_about(plainroot_toolkit_window *window) {
  if (dismiss_active_modal(window, ui_->context()))
    return;
  std::string error;
  if (!ui_->show_about_dialog(&error))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
}

void ShortcutBindings::help_activated(void *user_data,
                                      plainroot_toolkit_application *,
                                      plainroot_toolkit_window *window,
                                      const char *) {
  static_cast<ShortcutBindings *>(user_data)->show_help(window);
}

void ShortcutBindings::about_activated(void *user_data,
                                       plainroot_toolkit_application *,
                                       plainroot_toolkit_window *window,
                                       const char *) {
  static_cast<ShortcutBindings *>(user_data)->show_about(window);
}

void ShortcutBindings::reload_activated(void *user_data,
                                        plainroot_toolkit_application *,
                                        plainroot_toolkit_window *,
                                        const char *) {
  auto *self = static_cast<ShortcutBindings *>(user_data);
  std::string error;
  if (!self->reload(&error))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
}

} // namespace showcase

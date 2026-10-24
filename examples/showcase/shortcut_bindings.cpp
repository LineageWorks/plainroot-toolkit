#include "shortcut_bindings.hpp"

#include "demo_ui.hpp"
#include "i18n.hpp"

#include <plainroot/config/config.hpp>
#include <plainroot/core/filesystem.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string_view>

namespace showcase {
namespace {

constexpr std::string_view kHelpAction = "help";
constexpr std::string_view kAboutAction = "about";
constexpr std::string_view kReloadAction = "reload-shortcuts";

const plainroot_config_schema_node_v1 &shortcut_schema() {
  static const plainroot_config_schema_node_v1 members[] = {
      {sizeof(plainroot_config_schema_node_v1), "help",
       PLAINROOT_CONFIG_VALUE_STRING,
       PLAINROOT_CONFIG_SCHEMA_HAS_MIN_COUNT |
           PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT,
       0.0, 0.0, 1, 64, nullptr, 0, nullptr},
      {sizeof(plainroot_config_schema_node_v1), "about",
       PLAINROOT_CONFIG_VALUE_STRING,
       PLAINROOT_CONFIG_SCHEMA_HAS_MIN_COUNT |
           PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT,
       0.0, 0.0, 1, 64, nullptr, 0, nullptr},
      {sizeof(plainroot_config_schema_node_v1), "reload",
       PLAINROOT_CONFIG_VALUE_STRING,
       PLAINROOT_CONFIG_SCHEMA_HAS_MIN_COUNT |
           PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT,
       0.0, 0.0, 1, 64, nullptr, 0, nullptr},
  };
  static const plainroot_config_schema_node_v1 root{
      sizeof(plainroot_config_schema_node_v1),
      nullptr,
      PLAINROOT_CONFIG_VALUE_OBJECT,
      PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT,
      0.0,
      0.0,
      0,
      3,
      members,
      std::size(members),
      nullptr};
  return root;
}

void format_diagnostics(const plainroot::config::Diagnostics &diagnostics,
                        std::string *error) {
  for (size_t index = 0; index < diagnostics.size(); ++index) {
    const auto [path, message] = diagnostics.at(index);
    if (!error->empty())
      *error += '\n';
    *error += std::string(path) + ": " + std::string(message);
  }
}

struct ParsedChord {
  uint32_t key = 0;
  uint32_t modifiers = 0;
};

bool parse_chord(std::string_view chord, ParsedChord *parsed,
                 std::string *error) {
  const std::string owned(chord);
  if (plainroot_toolkit_shortcut_parse_v1(owned.c_str(), &parsed->key,
                                          &parsed->modifiers) ==
      PLAINROOT_TOOLKIT_RESULT_OK)
    return true;
  *error = "invalid shortcut chord: " + owned;
  return false;
}

std::string chord_label(std::string_view chord) {
  ParsedChord parsed;
  std::string error;
  if (!parse_chord(chord, &parsed, &error))
    return std::string(chord);
  std::array<char, 128> buffer{};
  size_t written = 0;
  if (plainroot_toolkit_shortcut_format_v1(
          parsed.key, parsed.modifiers, buffer.data(), buffer.size(),
          &written) != PLAINROOT_TOOLKIT_RESULT_OK)
    return std::string(chord);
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
  std::string config_home;
  if (const char *xdg = std::getenv("XDG_CONFIG_HOME");
      xdg != nullptr && xdg[0] == '/') {
    config_home = xdg;
  } else if (const char *home = std::getenv("HOME");
             home != nullptr && home[0] != '\0') {
    config_home = home;
    config_home += "/.config";
  } else {
    return {};
  }
  config_home += "/plainroot/toolkit-showcase/shortcuts.lua";
  return config_home;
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

bool ShortcutBindings::load_settings(Settings *settings, bool *loaded_file,
                                     std::string *error) const {
  if (settings == nullptr || loaded_file == nullptr || error == nullptr)
    return false;
  *settings = Settings{};
  *loaded_file = false;
  error->clear();
  if (config_path_.empty())
    return true;

  plainroot::core::filesystem::Metadata metadata;
  const auto stat_result =
      plainroot::core::filesystem::stat(config_path_, metadata, true);
  if (stat_result == PLAINROOT_CORE_FS_NOT_FOUND)
    return true;
  if (stat_result != PLAINROOT_CORE_FS_OK) {
    *error = "unable to inspect shortcut config: " + config_path_;
    return false;
  }
  if (metadata.kind != PLAINROOT_CORE_FS_ENTRY_REGULAR_FILE) {
    *error = "shortcut config is not a regular file: " + config_path_;
    return false;
  }

  plainroot_config_load_options_v1 load_options{};
  load_options.struct_size = sizeof(load_options);
  load_options.max_memory_bytes = 2U * 1024U * 1024U;
  load_options.max_instructions = 100000;
  load_options.max_source_bytes = 64U * 1024U;
  load_options.max_include_depth = 4;
  plainroot::config::Document document;
  if (!plainroot::config::Document::load_lua(config_path_, &document, error,
                                             &load_options))
    return false;

  plainroot::config::Diagnostics diagnostics;
  if (!document.validate(shortcut_schema(), &diagnostics)) {
    format_diagnostics(diagnostics, error);
    if (error->empty())
      *error = "shortcut config validation failed";
    return false;
  }

  const auto root = document.root();
  const auto read_override = [&](std::string_view key, std::string *output) {
    const auto value = root.get(key);
    if (value.valid())
      output->assign(value.string());
  };
  read_override("help", &settings->help);
  read_override("about", &settings->about);
  read_override("reload", &settings->reload);

  std::array<ParsedChord, 3> parsed{};
  const std::array<std::string_view, 3> chords = {
      settings->help, settings->about, settings->reload};
  for (size_t index = 0; index < chords.size(); ++index) {
    if (!parse_chord(chords[index], &parsed[index], error))
      return false;
    for (size_t previous = 0; previous < index; ++previous) {
      if (parsed[index].key == parsed[previous].key &&
          parsed[index].modifiers == parsed[previous].modifiers) {
        *error = "shortcut chords must be unique within the application: " +
                 std::string(chords[index]);
        return false;
      }
    }
  }
  *loaded_file = true;
  return true;
}

bool ShortcutBindings::apply_settings(const Settings &settings,
                                      std::string *error) {
  std::array<plainroot_toolkit_shortcut_v1, 3> bindings{};
  const std::array<std::string_view, 3> ids = {kHelpAction, kAboutAction,
                                               kReloadAction};
  const std::array<std::string_view, 3> chords = {settings.help, settings.about,
                                                  settings.reload};
  const std::array<const char *, 3> descriptions = {
      _("Show help"), _("Show About information"),
      _("Reload keyboard shortcuts")};
  const std::array<plainroot_toolkit_shortcut_fn, 3> callbacks = {
      help_activated, about_activated, reload_activated};

  for (size_t index = 0; index < bindings.size(); ++index) {
    ParsedChord parsed;
    if (!parse_chord(chords[index], &parsed, error))
      return false;
    auto &binding = bindings[index];
    binding.struct_size = sizeof(binding);
    // The toolkit copies action IDs and labels synchronously during this call.
    binding.action_id = ids[index].data();
    binding.description = descriptions[index];
    binding.key = parsed.key;
    binding.modifiers = parsed.modifiers;
    binding.callback = callbacks[index];
    binding.user_data = this;
  }

  if (plainroot_toolkit_application_set_shortcuts_v1(
          application_, bindings.data(), bindings.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    *error = "unable to apply shortcut bindings";
    return false;
  }
  return true;
}

bool ShortcutBindings::reload(std::string *error) {
  Settings candidate;
  bool loaded_file = false;
  if (!load_settings(&candidate, &loaded_file, error))
    return false;
  if (!apply_settings(candidate, error))
    return false;
  active_settings_ = std::move(candidate);
  if (loaded_file)
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: loaded shortcuts from %s\n",
                 config_path_.c_str());
  if (error != nullptr)
    error->clear();
  return true;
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

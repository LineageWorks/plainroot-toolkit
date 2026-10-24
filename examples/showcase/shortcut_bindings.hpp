#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <string>

namespace showcase {

class DemoUi;

class ShortcutBindings final {
public:
  bool initialize(plainroot_toolkit_application *application,
                  plainroot_toolkit_window *window, DemoUi *ui,
                  std::string config_path, std::string *error);
  bool reload(std::string *error);

private:
  struct Settings {
    std::string help = "F1";
    std::string about = "Ctrl+Shift+A";
    std::string reload = "Ctrl+Shift+R";
  };

  bool load_settings(Settings *settings, bool *loaded_file,
                     std::string *error) const;
  bool apply_settings(const Settings &settings, std::string *error);
  void show_help(plainroot_toolkit_window *window);
  void show_about(plainroot_toolkit_window *window);

  static void help_activated(void *user_data,
                             plainroot_toolkit_application *application,
                             plainroot_toolkit_window *window,
                             const char *action_id);
  static void about_activated(void *user_data,
                              plainroot_toolkit_application *application,
                              plainroot_toolkit_window *window,
                              const char *action_id);
  static void reload_activated(void *user_data,
                               plainroot_toolkit_application *application,
                               plainroot_toolkit_window *window,
                               const char *action_id);

  plainroot_toolkit_application *application_ = nullptr;
  DemoUi *ui_ = nullptr;
  std::string config_path_;
  Settings active_settings_;
};

std::string default_shortcut_config_path();

} // namespace showcase

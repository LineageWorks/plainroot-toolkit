#include "demo_ui.hpp"
#include "i18n.hpp"
#include "system_info_poller.hpp"
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
#include "lua_view_hot_reload.hpp"
#endif

#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

namespace {

void show_help(void *user_data, plainroot_toolkit_application *,
               plainroot_toolkit_window *, const char *) {
  auto *ui = static_cast<showcase::DemoUi *>(user_data);
  std::string error;
  if (!ui->show_dialog(&error))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
}

void close_help(void *user_data, plainroot_toolkit_application *,
                plainroot_toolkit_window *, const char *) {
  auto *ui = static_cast<showcase::DemoUi *>(user_data);
  std::string error;
  if (!ui->close_dialog(&error))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
}

void window_ready(void *user_data, plainroot_toolkit_window *window) {
  constexpr uint32_t width = 96;
  constexpr uint32_t height = 64;
  std::array<uint8_t, width * height * 4> pixels{};
  for (uint32_t y = 0; y < height; ++y) {
    for (uint32_t x = 0; x < width; ++x) {
      const size_t offset = (static_cast<size_t>(y) * width + x) * 4;
      pixels[offset] = static_cast<uint8_t>(x * 255 / (width - 1));
      pixels[offset + 1] = static_cast<uint8_t>(y * 255 / (height - 1));
      pixels[offset + 2] = 180;
      pixels[offset + 3] = 255;
    }
  }
  plainroot_toolkit_image_data_v1 image{};
  image.struct_size = sizeof(image);
  image.width = width;
  image.height = height;
  image.rgba = pixels.data();
  image.byte_count = pixels.size();
  std::array<char, 512> error{};
  plainroot_render_image_id image_id = 0;
  const auto result = plainroot_toolkit_window_create_image_v1(
      window, &image, &image_id, error.data(), error.size());
  if (result != PLAINROOT_TOOLKIT_RESULT_OK ||
      static_cast<showcase::DemoUi *>(user_data)->set_image_resource(
          image_id) != PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 error[0] == '\0' ? _("unable to set the preview image")
                                  : error.data());
  }
}

void print_usage() {
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  std::fprintf(stderr,
               "Usage: plainroot-toolkit-showcase [FONT_PATH] [--page tasks] "
               "[--watch-lua | --no-watch-lua]\n");
#else
  std::fprintf(stderr,
               "Usage: plainroot-toolkit-showcase [FONT_PATH] [--page tasks]\n");
#endif
}

} // namespace

int main(int argc, char **argv) {
  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  std::array<char, 512> i18n_error{};
  if (plainroot_i18n_initialize_v1(&i18n_options, i18n_error.data(),
                                   i18n_error.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", i18n_error.data());
    return 1;
  }
  if (plainroot_i18n_bind_domain_v1("plainroot-toolkit-showcase", nullptr,
                                    i18n_error.data(), i18n_error.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", i18n_error.data());
    return 1;
  }
  std::string error;
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  bool watch_lua = true;
#endif
  bool open_tasks_page = false;
  bool font_path_provided = false;
  std::string font_path;
  for (int index = 1; index < argc; ++index) {
    const std::string argument = argv[index];
    if (argument == "--watch-lua") {
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
      watch_lua = true;
#else
      std::fprintf(stderr, "plainroot-toolkit-showcase: Lua UI hot reload is "
                           "not enabled in this build.\n");
      return 2;
#endif
    } else if (argument == "--no-watch-lua") {
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
      watch_lua = false;
#else
      std::fprintf(stderr, "plainroot-toolkit-showcase: Lua UI hot reload is "
                           "not enabled in this build.\n");
      return 2;
#endif
    } else if (argument == "--page") {
      if (index + 1 >= argc || std::string(argv[index + 1]) != "tasks") {
        print_usage();
        return 2;
      }
      ++index;
      open_tasks_page = true;
    } else if (!font_path_provided) {
      font_path = argument;
      font_path_provided = true;
    } else {
      print_usage();
      return 2;
    }
  }
  showcase::DemoUi ui;
  if (!ui.initialize(font_path, plainroot_i18n_language_tag_v1(), &error)) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
    return 1;
  }
  std::array<char, 512> message{};
  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  auto *application = plainroot_toolkit_application_create_v1(
      &application_options, message.data(), message.size());
  if (application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", message.data());
    return 1;
  }
  ui.set_application(application);
  if (plainroot_toolkit_application_follow_active_theme_v1(
          application, ui.context(), message.data(), message.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", message.data());

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = _("PlainrootDE Toolkit Showcase");
  window_options.app_id = "org.plainroot.ToolkitShowcase";
  window_options.initial_width = 1024;
  window_options.initial_height = 720;
  window_options.minimum_width = 320;
  window_options.minimum_height = 320;
  window_options.maximum_width = 1600;
  window_options.maximum_height = 1200;
  window_options.ui_context = ui.context();
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;
  plainroot_toolkit_window *window = nullptr;
  if (plainroot_toolkit_window_create_v1(
          application, &window_options, nullptr, nullptr, &window,
          message.data(), message.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", message.data());
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  ui.set_window(window);
  if (plainroot_toolkit_navigation_host_attach_window_v1(
          ui.navigation_host(), window) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n",
                 _("unable to attach the showcase navigation host"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  if (open_tasks_page &&
      plainroot_toolkit_navigation_host_set_active_v1(
          ui.navigation_host(), showcase::DemoUi::kTasksDestinationId) !=
          PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n", _("unable to open the Tasks page"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  if (plainroot_toolkit_window_set_ready_callback_v1(
          window, window_ready, &ui) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to register window ready callback"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  uint32_t help_key = 0;
  uint32_t help_modifiers = 0;
  if (plainroot_toolkit_shortcut_parse_v1("F1", &help_key, &help_modifiers) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("invalid Help shortcut"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  plainroot_toolkit_shortcut_v1 help{};
  help.struct_size = sizeof(help);
  help.action_id = "help";
  help.description = _("Show help and About information");
  help.key = help_key;
  help.modifiers = help_modifiers;
  help.callback = show_help;
  help.user_data = &ui;
  if (plainroot_toolkit_application_set_shortcuts_v1(application, &help, 1) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to register Help shortcut"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  plainroot_toolkit_shortcut_v1 close_help_binding = help;
  close_help_binding.action_id = "dismiss-help";
  close_help_binding.description = _("Close the help dialog");
  close_help_binding.callback = close_help;
  if (plainroot_toolkit_window_set_modal_shortcuts_v1(
          window, &close_help_binding, 1) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("unable to register modal Help shortcut"));
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }

#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  showcase::LuaViewHotReload lua_view_hot_reload;
  std::error_code lua_source_error;
  const bool lua_source_available = std::filesystem::is_regular_file(
      SHOWCASE_LUA_VIEW_PATH, lua_source_error);
  if (watch_lua && !lua_source_available) {
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: Lua UI source is unavailable; "
                 "hot reload is disabled (%s)\n",
                 SHOWCASE_LUA_VIEW_PATH);
  } else if (watch_lua && !lua_view_hot_reload.start(
                              application, SHOWCASE_LUA_VIEW_PATH, &ui,
                              &error)) {
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
    plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
#endif

  showcase::SystemInfoPoller system_info_poller;
  if (!system_info_poller.start(application, &ui))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("system information polling is unavailable"));
  if (!ui.start_progress_simulator(application))
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n",
                 _("progress simulator is unavailable"));

  const auto result = plainroot_toolkit_application_run_v1(
      application, message.data(), message.size());
#ifdef PLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI
  lua_view_hot_reload.stop();
#endif
  system_info_poller.stop();
  ui.stop_progress_simulator();
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", message.data());
  plainroot_toolkit_window_destroy(window);
  plainroot_toolkit_application_destroy(application);
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? 0 : 1;
}

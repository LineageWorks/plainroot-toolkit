#include "internal.hpp"

#include <plainroot/settings/client.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace {

std::filesystem::path bundle_path(std::string_view id) {
  if (id.empty() || !std::all_of(id.begin(), id.end(), [](char value) {
        const auto byte = static_cast<unsigned char>(value);
        return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
               (byte >= '0' && byte <= '9') || value == '-' || value == '_' ||
               value == '.' || value == ':';
      }))
    return {};
  const char *xdg_data = std::getenv("XDG_DATA_HOME");
  std::filesystem::path data_home;
  if (xdg_data != nullptr && xdg_data[0] == '/') {
    data_home = xdg_data;
  } else {
    const char *home = std::getenv("HOME");
    if (home == nullptr || home[0] != '/')
      return {};
    data_home = std::filesystem::path(home) / ".local" / "share";
  }
  return data_home / "plainroot" / "appearance" / "themes" /
         (std::string(id) + ".json");
}

bool read_bundle(std::string_view id, std::string *contents) {
  if (contents == nullptr)
    return false;
  const auto path = bundle_path(id);
  if (path.empty())
    return false;
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return false;
  file.seekg(0, std::ios::end);
  const auto size = file.tellg();
  if (size <= 0 || size > 1024 * 1024)
    return false;
  contents->resize(static_cast<std::size_t>(size));
  file.seekg(0, std::ios::beg);
  file.read(contents->data(), static_cast<std::streamsize>(contents->size()));
  return file.good() || (file.eof() && static_cast<std::size_t>(
                                           file.gcount()) == contents->size());
}

bool parse_theme(std::string_view id, plainroot_ui_theme_v3 *theme) {
  if (theme == nullptr)
    return false;
  theme->struct_size = sizeof(*theme);
  if (id.empty())
    return plainroot_ui_theme_default_v3(PLAINROOT_UI_THEME_DARK, theme) ==
           PLAINROOT_UI_RESULT_OK;
  std::string bundle;
  return read_bundle(id, &bundle) &&
         plainroot_ui_theme_parse_json_v1(bundle.data(), bundle.size(),
                                          theme) == PLAINROOT_UI_RESULT_OK;
}

void apply_theme(plainroot_toolkit_application *application,
                 std::string_view id) {
  plainroot_ui_theme_v3 theme{};
  if (!parse_theme(id, &theme))
    return;
  application->active_theme_loaded = true;
  for (auto *context : application->active_theme_contexts) {
    if (context != nullptr)
      (void)plainroot_ui_context_set_theme_v3(context, &theme);
  }
  float surface[4]{};
  if (plainroot_ui_theme_color_v3(&theme, PLAINROOT_UI_COLOR_SURFACE_V3,
                                  surface) == PLAINROOT_UI_RESULT_OK) {
    std::copy_n(surface, 4, application->active_theme_surface);
    for (const auto &window : application->windows) {
      if (window->ui_context == nullptr || window->closed ||
          std::find(application->active_theme_contexts.begin(),
                    application->active_theme_contexts.end(),
                    window->ui_context) ==
              application->active_theme_contexts.end())
        continue;
      std::copy_n(surface, 4, window->clear_color);
      window->ui_refresh_pending = true;
    }
  }
}

void active_theme_changed(void *data, plainroot_settings_key_v1 key,
                          const char *value) {
  auto *application = static_cast<plainroot_toolkit_application *>(data);
  if (application == nullptr || key != PLAINROOT_SETTINGS_KEY_ACTIVE_THEME ||
      value == nullptr)
    return;
  try {
    apply_theme(application, value);
  } catch (...) {
  }
}

} // namespace

namespace plainroot::toolkit {

void dispatch_settings(plainroot_toolkit_application *application) {
  if (application != nullptr && application->settings_client != nullptr)
    plainroot_settings_client_dispatch_v1(application->settings_client);
}

} // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_follow_active_theme_v1(
    plainroot_toolkit_application *application, plainroot_ui_context *context,
    char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  if (application == nullptr || context == nullptr ||
      !plainroot::toolkit::on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (std::find(application->active_theme_contexts.begin(),
                application->active_theme_contexts.end(),
                context) != application->active_theme_contexts.end())
    return PLAINROOT_TOOLKIT_RESULT_OK;
  try {
    std::array<char, 512> message{};
    if (application->settings_client == nullptr) {
      application->settings_client =
          plainroot_settings_client_create_v1(message.data(), message.size());
      if (application->settings_client == nullptr) {
        set_error(error_buffer, error_buffer_size, message.data());
        return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
      }
      if (plainroot_settings_client_subscribe_changes_v1(
              application->settings_client, active_theme_changed,
              application) != PLAINROOT_SETTINGS_RESULT_OK) {
        plainroot_settings_client_destroy(application->settings_client);
        application->settings_client = nullptr;
        set_error(error_buffer, error_buffer_size,
                  "unable to subscribe to appearance settings");
        return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
      }
    }
    std::array<char, 256> id{};
    const auto result = plainroot_settings_client_get_active_theme_v1(
        application->settings_client, id.data(), id.size(), message.data(),
        message.size());
    if (result != PLAINROOT_SETTINGS_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    plainroot_ui_theme_v3 theme{};
    if (!parse_theme(id.data(), &theme)) {
      set_error(error_buffer, error_buffer_size,
                "unable to load the selected appearance theme");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    application->active_theme_contexts.push_back(context);
    apply_theme(application, id.data());
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory loading the selected theme");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error loading the selected theme");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

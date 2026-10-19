#include "internal.hpp"

#include <plainroot/settings/client.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdio>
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

bool parse_theme_variant(std::string_view bundle, uint32_t variant,
                         plainroot_ui_theme_v3 *theme) {
  if (variant == PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE)
    return plainroot_ui_theme_parse_json_v1(bundle.data(), bundle.size(),
                                             theme) == PLAINROOT_UI_RESULT_OK;
  const std::string_view key = variant == PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT
                                   ? "\"ui_theme_light\""
                                   : "\"ui_theme_dark\"";
  const auto key_position = bundle.find(key);
  if (key_position == std::string_view::npos) return false;
  const auto begin = bundle.find('{', key_position + key.size());
  if (begin == std::string_view::npos) return false;
  size_t depth = 0;
  bool in_string = false;
  bool escaped = false;
  for (size_t index = begin; index < bundle.size(); ++index) {
    const char value = bundle[index];
    if (in_string) {
      if (escaped) escaped = false;
      else if (value == '\\') escaped = true;
      else if (value == '"') in_string = false;
      continue;
    }
    if (value == '"') in_string = true;
    else if (value == '{') ++depth;
    else if (value == '}' && --depth == 0) {
      theme->struct_size = sizeof(*theme);
      return plainroot_ui_theme_parse_json_v1(
                 bundle.data() + begin, index - begin + 1, theme) ==
             PLAINROOT_UI_RESULT_OK;
    }
  }
  return false;
}

bool parse_selected_theme(std::string_view id, uint32_t variant,
                          plainroot_ui_theme_v3 *theme) {
  if (variant == PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE)
    return parse_theme(id, theme);
  std::string bundle;
  if (!read_bundle(id, &bundle)) return false;
  return parse_theme_variant(bundle, variant, theme);
}

uint32_t selected_color_scheme_variant(
    plainroot_toolkit_application *application) {
  if (application == nullptr)
    return PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE;
  if (application->active_color_scheme == "prefer-dark")
    return PLAINROOT_TOOLKIT_THEME_VARIANT_DARK;
  if (application->active_color_scheme == "prefer-light")
    return PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT;
  return PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE;
}

bool parse_current_theme(plainroot_toolkit_application *application,
                         std::string_view id, plainroot_ui_theme_v3 *theme) {
  const auto variant = application->active_theme_variant ==
                               PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE
                           ? selected_color_scheme_variant(application)
                           : static_cast<uint32_t>(
                                 application->active_theme_variant);
  if (id.empty() && variant != PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE) {
    theme->struct_size = sizeof(*theme);
    return plainroot_ui_theme_default_v3(
               variant == PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT
                   ? PLAINROOT_UI_THEME_LIGHT
                   : PLAINROOT_UI_THEME_DARK,
               theme) == PLAINROOT_UI_RESULT_OK;
  }
  if (variant != PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE &&
      parse_selected_theme(id, variant, theme))
    return true;
  return parse_theme(id, theme);
}

bool apply_theme(plainroot_toolkit_application *application,
                 std::string_view id, std::string *error) {
  plainroot_ui_theme_v3 theme{};
  if (!parse_current_theme(application, id, &theme)) {
    if (error != nullptr)
      *error = "unable to parse the selected appearance theme snapshot";
    return false;
  }
  for (auto *context : application->active_theme_contexts) {
    if (context == nullptr) continue;
    const auto result = plainroot_ui_context_set_theme_v3(context, &theme);
    if (result != PLAINROOT_UI_RESULT_OK) {
      if (error != nullptr)
        *error = "the UI context rejected the selected appearance theme";
      return false;
    }
  }
  float surface[4]{};
  if (plainroot_ui_theme_color_v3(&theme, PLAINROOT_UI_COLOR_SURFACE_V3,
                                  surface) != PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr) *error = "the selected theme has no surface color";
    return false;
  }
  std::copy_n(surface, 4, application->active_theme_surface);
  application->active_theme_loaded = true;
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
  return true;
}

void report_theme_failure(const char *message) {
  std::fprintf(stderr, "plainroot-toolkit: active desktop theme update failed: %s\n",
               message == nullptr || message[0] == '\0'
                   ? "unknown theme error"
                   : message);
}

void active_theme_changed(void *data, plainroot_settings_key_v1 key,
                          const char *value) {
  auto *application = static_cast<plainroot_toolkit_application *>(data);
  if (application == nullptr || value == nullptr ||
      (key != PLAINROOT_SETTINGS_KEY_ACTIVE_THEME &&
       key != PLAINROOT_SETTINGS_KEY_COLOR_SCHEME))
    return;
  try {
    if (key == PLAINROOT_SETTINGS_KEY_ACTIVE_THEME)
      application->active_theme_id = value;
    else
      application->active_color_scheme = value;
    std::string error;
    if (!apply_theme(application, application->active_theme_id, &error))
      report_theme_failure(error.c_str());
  } catch (...) {
    report_theme_failure("unexpected error applying the selected snapshot");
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
    if (std::find(application->active_theme_contexts.begin(),
                  application->active_theme_contexts.end(), context) ==
        application->active_theme_contexts.end())
      application->active_theme_contexts.push_back(context);
    std::array<char, 256> id{};
    const auto result = plainroot_settings_client_get_active_theme_v1(
        application->settings_client, id.data(), id.size(), message.data(),
        message.size());
    if (result != PLAINROOT_SETTINGS_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    std::array<char, 64> color_scheme{};
    if (plainroot_settings_client_get_color_scheme_v1(
            application->settings_client, color_scheme.data(),
            color_scheme.size(), message.data(), message.size()) !=
        PLAINROOT_SETTINGS_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    application->active_theme_id = id.data();
    application->active_color_scheme = color_scheme.data();
    std::string theme_error;
    if (!apply_theme(application, application->active_theme_id, &theme_error)) {
      set_error(error_buffer, error_buffer_size, theme_error.c_str());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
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

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_theme_variant_v1(
    plainroot_toolkit_application *application, uint32_t variant,
    char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  if (application == nullptr || !plainroot::toolkit::on_owner_thread(application) ||
      variant > PLAINROOT_TOOLKIT_THEME_VARIANT_DARK)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!application->active_theme_loaded || application->settings_client == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "follow an active appearance theme before selecting its variant");
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  std::array<char, 256> id{};
  std::array<char, 512> message{};
  if (plainroot_settings_client_get_active_theme_v1(
          application->settings_client, id.data(), id.size(), message.data(),
          message.size()) != PLAINROOT_SETTINGS_RESULT_OK) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  const auto previous_variant = application->active_theme_variant;
  const auto previous_id = application->active_theme_id;
  application->active_theme_id = id.data();
  application->active_theme_variant = static_cast<int32_t>(variant);
  std::string theme_error;
  if (!apply_theme(application, application->active_theme_id, &theme_error)) {
    application->active_theme_variant = previous_variant;
    application->active_theme_id = previous_id;
    set_error(error_buffer, error_buffer_size, theme_error.c_str());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_toggle_theme_variant_v1(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) {
  if (application == nullptr || !plainroot::toolkit::on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (application->settings_client == nullptr ||
      application->active_theme_contexts.empty())
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  std::array<char, 256> id{};
  std::array<char, 512> message{};
  if (plainroot_settings_client_get_active_theme_v1(
          application->settings_client, id.data(), id.size(), message.data(),
          message.size()) != PLAINROOT_SETTINGS_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  uint32_t current = static_cast<uint32_t>(application->active_theme_variant);
  if (current == PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE) {
    current = selected_color_scheme_variant(application);
  }
  if (current == PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE) {
    std::string bundle;
    if (!read_bundle(id.data(), &bundle)) {
      plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                    "unable to read selected theme variant");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    const auto field = bundle.find("\"variant\"");
    const auto light = field == std::string::npos
                           ? std::string::npos
                           : bundle.find("\"light\"", field);
    current = light != std::string::npos
                  ? PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT
                  : PLAINROOT_TOOLKIT_THEME_VARIANT_DARK;
  }
  return plainroot_toolkit_application_set_theme_variant_v1(
      application,
      current == PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT
          ? PLAINROOT_TOOLKIT_THEME_VARIANT_DARK
          : PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT,
      error_buffer, error_buffer_size);
}

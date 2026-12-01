#include "internal.hpp"

#include <plainroot/core/filesystem.hpp>
#include <plainroot/settings/client.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <string_view>
#include <utility>

namespace {

bool accepts_theme_updates(const plainroot_toolkit_application *application) {
  return plainroot::toolkit::on_owner_thread(application) &&
         !application->shutting_down.load(std::memory_order_acquire);
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_unfollow_active_theme_v1(
    plainroot_toolkit_application *application, plainroot_ui_context *context) {
  if (!accepts_theme_updates(application) || context == nullptr ||
      std::any_of(application->windows.begin(), application->windows.end(),
                  [context](const auto &window) {
                    return window->ui_context == context;
                  }))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::erase(application->explicit_theme_contexts, context);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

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
  plainroot::core::filesystem::Buffer buffer;
  const auto result = plainroot::core::filesystem::read_bytes(
      path.native(), buffer,
      plainroot::core::filesystem::ReadOptions{1024U * 1024U});
  if (result != PLAINROOT_CORE_FS_OK || buffer.bytes().empty())
    return false;
  contents->assign(buffer.text());
  return true;
}

bool parse_theme(std::string_view id, plainroot_ui_theme_v5 *theme) {
  if (theme == nullptr)
    return false;
  theme->struct_size = sizeof(*theme);
  if (id.empty())
    return plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_DARK, theme) ==
           PLAINROOT_UI_RESULT_OK;
  std::string bundle;
  return read_bundle(id, &bundle) &&
         plainroot_ui_theme_parse_json_v3(bundle.data(), bundle.size(),
                                          theme) == PLAINROOT_UI_RESULT_OK;
}

bool parse_theme_variant(std::string_view bundle, uint32_t variant,
                         plainroot_ui_theme_v5 *theme) {
  const auto selected_variant =
      variant == PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT
          ? PLAINROOT_UI_THEME_VARIANT_LIGHT
          : variant == PLAINROOT_TOOLKIT_THEME_VARIANT_DARK
                ? PLAINROOT_UI_THEME_VARIANT_DARK
                : PLAINROOT_UI_THEME_VARIANT_FOLLOW_ACTIVE;
  theme->struct_size = sizeof(*theme);
  return plainroot_ui_theme_parse_bundle_json_v1(
             bundle.data(), bundle.size(), selected_variant, theme) ==
         PLAINROOT_UI_RESULT_OK;
}

bool parse_selected_theme(std::string_view id, uint32_t variant,
                          plainroot_ui_theme_v5 *theme) {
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
                         std::string_view id, plainroot_ui_theme_v5 *theme) {
  const auto variant = application->active_theme_variant ==
                               PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE
                           ? selected_color_scheme_variant(application)
                           : static_cast<uint32_t>(
                                 application->active_theme_variant);
  if (id.empty() && variant != PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE) {
    theme->struct_size = sizeof(*theme);
    return plainroot_ui_theme_default_v5(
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

void update_window_theme(plainroot_toolkit_window &window, const float surface[4]) {
  if (!window.transparent_layer) std::copy_n(surface, 4, window.clear_color);
  window.ui_refresh_pending = true;
}

bool explicitly_follows(const plainroot_toolkit_application &application,
                        const plainroot_ui_context *context) {
  return std::ranges::find(application.explicit_theme_contexts, context) !=
         application.explicit_theme_contexts.end();
}

bool has_live_theme_window(const plainroot_toolkit_application &application,
                           const plainroot_ui_context *context,
                           const plainroot_toolkit_window *except = nullptr) {
  return application.follows_active_theme &&
         std::ranges::any_of(application.windows, [&](const auto &window) {
           return window.get() != except && !window->closed && window->ui_context == context;
         });
}

bool apply_snapshot(plainroot_toolkit_application *application,
                    const plainroot_ui_theme_v5 &theme, std::string *error,
                    plainroot_ui_context *new_context = nullptr) {
  auto contexts = application->explicit_theme_contexts;
  const auto include = [&](plainroot_ui_context *context) {
    if (context != nullptr && std::ranges::find(contexts, context) == contexts.end())
      contexts.push_back(context);
  };
  include(new_context);
  if (application->follows_active_theme) {
    for (const auto &window : application->windows)
      if (!window->closed) include(window->ui_context);
  }
  for (auto *context : contexts) {
    if (context != new_context && !explicitly_follows(*application, context) &&
        !has_live_theme_window(*application, context))
      continue;
    const auto result = plainroot_ui_context_set_theme_v5(context, &theme);
    if (result != PLAINROOT_UI_RESULT_OK) {
      if (error != nullptr)
        *error = "the UI context rejected the selected appearance theme";
      return false;
    }
  }
  float surface[4]{};
  if (plainroot_ui_theme_color_v5(&theme, PLAINROOT_UI_COLOR_SURFACE_V3,
                                  surface) != PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr) *error = "the selected theme has no surface color";
    return false;
  }
  std::copy_n(surface, 4, application->active_theme_surface);
  application->active_theme_snapshot = theme;
  application->active_theme_loaded = true;
  for (const auto &window : application->windows) {
    if (window->closed || window->ui_context == nullptr ||
        (!application->follows_active_theme && window->ui_context != new_context &&
         !explicitly_follows(*application, window->ui_context)))
      continue;
    update_window_theme(*window, surface);
  }
  return true;
}

bool apply_theme(plainroot_toolkit_application *application,
                 std::string_view id, std::string *error,
                 plainroot_ui_context *new_context = nullptr) {
  if (!application->theme_override_id.empty()) id = application->theme_override_id;
  plainroot_ui_theme_v5 theme{};
  if (parse_current_theme(application, id, &theme))
    return apply_snapshot(application, theme, error, new_context);
  if (error != nullptr) *error = "unable to parse the selected appearance theme snapshot";
  return false;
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
  if (!accepts_theme_updates(application) || value == nullptr ||
      (key != PLAINROOT_SETTINGS_KEY_ACTIVE_THEME &&
       key != PLAINROOT_SETTINGS_KEY_COLOR_SCHEME))
    return;
  try {
    if (key == PLAINROOT_SETTINGS_KEY_ACTIVE_THEME) {
      application->active_theme_id = value;
      if (!application->theme_override_id.empty()) return;
    } else {
      application->active_color_scheme = value;
      if (application->active_theme_variant != PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE)
        return;
    }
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

namespace {

// A new explicit follower is borrowed by this call until the theme is loaded.
// Live windows already own their contexts and need no persistent registration.
plainroot_toolkit_result_v1 sync_context_theme(
    plainroot_toolkit_application *application, plainroot_ui_context *context,
    bool new_explicit_follower, char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  try {
    auto *candidate = new_explicit_follower ? context : nullptr;
    std::array<char, 512> message{};
    if (application->active_theme_loaded && application->desktop_theme_observed) {
      if (plainroot_ui_context_set_theme_v5(context, &application->active_theme_snapshot) ==
          PLAINROOT_UI_RESULT_OK) {
        for (const auto &window : application->windows)
          if (window->ui_context == context && !window->closed)
            update_window_theme(*window, application->active_theme_surface);
        return PLAINROOT_TOOLKIT_RESULT_OK;
      }
      set_error(error_buffer, error_buffer_size,
                "the UI context rejected the selected appearance theme");
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    const auto apply_local_selection = [&] {
      if (application->theme_override_id.empty() &&
          application->active_theme_variant == PLAINROOT_TOOLKIT_THEME_VARIANT_FOLLOW_ACTIVE)
        return false;
      return apply_theme(application, application->active_theme_id, nullptr, candidate);
    };
    if (application->settings_client == nullptr) {
      application->settings_client =
          plainroot_settings_client_create_v1(message.data(), message.size());
      if (application->settings_client == nullptr) {
        if (apply_local_selection()) return PLAINROOT_TOOLKIT_RESULT_OK;
        set_error(error_buffer, error_buffer_size, message.data());
        return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
      }
      if (plainroot_settings_client_subscribe_changes_v1(
              application->settings_client, active_theme_changed,
              application) != PLAINROOT_SETTINGS_RESULT_OK) {
        plainroot_settings_client_destroy(application->settings_client);
        application->settings_client = nullptr;
        if (apply_local_selection()) return PLAINROOT_TOOLKIT_RESULT_OK;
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
      if (apply_local_selection()) return PLAINROOT_TOOLKIT_RESULT_OK;
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    std::array<char, 64> color_scheme{};
    if (plainroot_settings_client_get_color_scheme_v1(
            application->settings_client, color_scheme.data(),
            color_scheme.size(), message.data(), message.size()) !=
        PLAINROOT_SETTINGS_RESULT_OK) {
      if (apply_local_selection()) return PLAINROOT_TOOLKIT_RESULT_OK;
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    application->active_theme_id = id.data();
    application->active_color_scheme = color_scheme.data();
    std::string theme_error;
    if (!apply_theme(application, application->active_theme_id, &theme_error, candidate)) {
      set_error(error_buffer, error_buffer_size, theme_error.c_str());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    application->desktop_theme_observed = true;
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

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_follow_active_theme_v1(
    plainroot_toolkit_application *application, plainroot_ui_context *context,
    char *error_buffer, size_t error_buffer_size) {
  if (!accepts_theme_updates(application) || context == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto result = sync_context_theme(application, context, true,
                                         error_buffer, error_buffer_size);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
  try {
    auto &contexts = application->explicit_theme_contexts;
    if (std::ranges::find(contexts, context) == contexts.end())
      contexts.push_back(context);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                 "out of memory tracking the UI context");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
}

void plainroot::toolkit::sync_window_theme(plainroot_toolkit_window &window) {
  auto &application = *window.application;
  if (!accepts_theme_updates(&application) || window.closed || window.ui_context == nullptr)
    return;
  const bool explicit_follow = explicitly_follows(application, window.ui_context);
  if (!application.follows_active_theme && !explicit_follow) return;
  if (application.active_theme_loaded &&
      (explicit_follow || has_live_theme_window(application, window.ui_context, &window))) {
    update_window_theme(window, application.active_theme_surface);
    return;
  }
  std::array<char, 512> message{};
  if (sync_context_theme(&application, window.ui_context, false, message.data(), message.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    report_theme_failure(message.data());
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_theme_variant_v1(
    plainroot_toolkit_application *application, uint32_t variant,
    char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  if (!accepts_theme_updates(application) ||
      variant > PLAINROOT_TOOLKIT_THEME_VARIANT_DARK)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!application->theme_override_id.empty())
    return plainroot_toolkit_application_set_theme_selection_v1(
        application, application->theme_override_id.c_str(), variant,
        error_buffer, error_buffer_size);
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
plainroot_toolkit_application_set_theme_selection_v1(
    plainroot_toolkit_application *application, const char *theme_id, uint32_t variant,
    char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  if (!accepts_theme_updates(application) ||
      theme_id == nullptr || variant > PLAINROOT_TOOLKIT_THEME_VARIANT_DARK)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto previous_variant = application->active_theme_variant;
  try {
    std::string id(theme_id);
    application->active_theme_variant = static_cast<int32_t>(variant);
    plainroot_ui_theme_v5 theme{};
    std::string error;
    if (!parse_current_theme(application, id.empty() ? application->active_theme_id : id,
                             &theme)) {
      error = "unable to parse the selected appearance theme snapshot";
    } else if (apply_snapshot(application, theme, &error)) {
      application->theme_override_id = std::move(id);
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    application->active_theme_variant = previous_variant;
    set_error(error_buffer, error_buffer_size, error.c_str());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  } catch (...) {
    application->active_theme_variant = previous_variant;
    set_error(error_buffer, error_buffer_size, "unable to apply the application theme");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_toggle_theme_variant_v1(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) {
  if (!accepts_theme_updates(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (application->settings_client == nullptr ||
      (application->explicit_theme_contexts.empty() &&
       (!application->follows_active_theme ||
        std::ranges::none_of(application->windows, [](const auto &window) {
          return !window->closed && window->ui_context != nullptr;
        }))))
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
    const auto selected = application->theme_override_id.empty()
        ? std::string_view(id.data()) : std::string_view(application->theme_override_id);
    if (!read_bundle(selected, &bundle)) {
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

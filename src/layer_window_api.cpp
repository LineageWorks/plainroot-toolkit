#include "internal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <new>

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_layer_window_set_bounds_v1(
    plainroot_toolkit_window *window, uint32_t width, uint32_t height,
    const int32_t margins[4]) {
  if (window == nullptr || !plainroot::toolkit::on_owner_thread(window->application) || window->closed)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::lock_guard lock(window->renderer_api_mutex);
  if (!plainroot_wayland_layer_surface_set_bounds_v1(window->wayland_window, width, height, margins))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_layer_window_set_keyboard_interactivity_v1(
    plainroot_toolkit_window *window, uint32_t interactivity) {
  if (window == nullptr || window->closed ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      interactivity > PLAINROOT_TOOLKIT_LAYER_KEYBOARD_ON_DEMAND)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::lock_guard lock(window->renderer_api_mutex);
  return plainroot_wayland_layer_surface_set_keyboard_interactivity_v1(
             window->wayland_window, interactivity)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_create_layer_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_layer_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer,
    size_t error_buffer_size) {
  constexpr auto minimum_options_size =
      offsetof(plainroot_toolkit_layer_window_options_v1, margins);
  const bool has_margin =
      options != nullptr &&
      options->struct_size >= minimum_options_size + sizeof(options->margins);
  if (!plainroot::toolkit::on_owner_thread(application) || options == nullptr ||
      options->struct_size < minimum_options_size || out_window == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_window = nullptr;
  for (float component : options->clear_color)
    if (!std::isfinite(component) || component < 0.0F || component > 1.0F)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  std::unique_ptr<plainroot_toolkit_window> window;
  try {
    if (application->follows_active_theme && options->ui_context != nullptr &&
        std::find(application->active_theme_contexts.begin(),
                  application->active_theme_contexts.end(), options->ui_context) ==
            application->active_theme_contexts.end()) {
      std::array<char, 512> theme_message{};
      const auto theme_result = plainroot_toolkit_application_follow_active_theme_v1(
          application, options->ui_context, theme_message.data(),
          theme_message.size());
      if (theme_result != PLAINROOT_TOOLKIT_RESULT_OK)
        std::fprintf(stderr,
                     "plainroot-toolkit: unable to apply the selected desktop theme: %s\n",
                     theme_message[0] == '\0' ? "unknown theme error"
                                               : theme_message.data());
    }
    const char *surface_name = options->namespace_name;
    if (surface_name == nullptr || surface_name[0] == '\0')
      surface_name = "org.plainroot.Panel";

    window = std::make_unique<plainroot_toolkit_window>();
    window->application = application;
    window->title = surface_name;
    window->app_id = surface_name;
    window->ui_context = options->ui_context;
    window->close_requested = close_requested;
    window->user_data = user_data;
    window->transparent_layer =
        options->struct_size >= offsetof(plainroot_toolkit_layer_window_options_v1, transparent) +
                                    sizeof(options->transparent) && options->transparent != 0;
    std::copy(options->clear_color, options->clear_color + 4,
              window->clear_color);
    if (!window->transparent_layer && application->active_theme_loaded && options->ui_context != nullptr &&
        std::find(application->active_theme_contexts.begin(),
                  application->active_theme_contexts.end(), options->ui_context) !=
            application->active_theme_contexts.end())
      std::copy_n(application->active_theme_surface, 4, window->clear_color);

    plainroot_wayland_layer_surface_options_v1 wayland_options{};
    wayland_options.struct_size = sizeof(wayland_options);
    wayland_options.output_id = options->output_id;
    wayland_options.namespace_name = surface_name;
    wayland_options.layer = options->layer;
    wayland_options.anchors = options->anchors;
    wayland_options.width = options->width;
    wayland_options.height = options->height;
    wayland_options.exclusive_zone = options->exclusive_zone;
    wayland_options.keyboard_interactivity = options->keyboard_interactivity;
    if (has_margin)
      std::copy(options->margins, options->margins + 4,
                wayland_options.margins);
    std::array<char, 512> message{};
    if (!plainroot_wayland_layer_surface_create_v1(
            application->display, &wayland_options, &window->wayland_window,
            message.data(), message.size())) {
      plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->id = plainroot_wayland_window_id(window->wayland_window);
    auto *raw = window.get();
    application->windows.push_back(std::move(window));
    *out_window = raw;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    if (window != nullptr)
      plainroot::toolkit::close_window_backend(window.get());
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "out of memory creating a layer window");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    if (window != nullptr)
      plainroot::toolkit::close_window_backend(window.get());
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "unexpected error creating a layer window");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

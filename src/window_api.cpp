#include "internal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <new>

namespace {

bool erase_window(lattice_toolkit_application *application,
                  lattice_toolkit_window *window) {
  auto &windows = application->windows;
  const auto it =
      std::find_if(windows.begin(), windows.end(), [window](const auto &value) {
        return value.get() == window;
      });
  if (it == windows.end())
    return false;
  windows.erase(it);
  return true;
}

} // namespace

extern "C" lattice_toolkit_result_v1 lattice_toolkit_window_create_v1(
    lattice_toolkit_application *application,
    const lattice_toolkit_window_options_v1 *options,
    lattice_toolkit_window_close_fn close_requested, void *user_data,
    lattice_toolkit_window **out_window, char *error_buffer,
    size_t error_buffer_size) {
  if (!lattice::toolkit::on_owner_thread(application) || options == nullptr ||
      options->struct_size < sizeof(*options) || out_window == nullptr ||
      options->title == nullptr || options->app_id == nullptr ||
      options->ui_context == nullptr || options->initial_width == 0 ||
      options->initial_height == 0)
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_window = nullptr;
  for (float component : options->clear_color)
    if (!std::isfinite(component) || component < 0.0F || component > 1.0F)
      return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto window = std::make_unique<lattice_toolkit_window>();
    window->application = application;
    window->title = options->title;
    window->app_id = options->app_id;
    window->minimum_width = options->minimum_width;
    window->minimum_height = options->minimum_height;
    window->ui_context = options->ui_context;
    window->close_requested = close_requested;
    window->user_data = user_data;
    std::copy(options->clear_color, options->clear_color + 4,
              window->clear_color);

    lattice_wayland_window_options_v1 wayland_options{};
    wayland_options.struct_size = sizeof(wayland_options);
    wayland_options.title = window->title.c_str();
    wayland_options.app_id = window->app_id.c_str();
    wayland_options.initial_width = options->initial_width;
    wayland_options.initial_height = options->initial_height;
    wayland_options.minimum_width = options->minimum_width;
    wayland_options.minimum_height = options->minimum_height;
    std::array<char, 512> message{};
    if (!lattice_wayland_window_create(application->display, &wayland_options,
                                       &window->wayland_window, message.data(),
                                       message.size())) {
      lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
      return LATTICE_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->id = lattice_wayland_window_id(window->wayland_window);
    auto *raw = window.get();
    application->windows.push_back(std::move(window));

    *out_window = raw;
    return LATTICE_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "out of memory creating the window");
    return LATTICE_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "unexpected error creating the window");
    return LATTICE_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_destroy(lattice_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !lattice::toolkit::on_owner_thread(window->application) ||
      window->application->running || window->application->dispatching)
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return erase_window(window->application, window)
             ? LATTICE_TOOLKIT_RESULT_OK
             : LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_get_state(const lattice_toolkit_window *window,
                                 lattice_toolkit_window_state_v1 *state) {
  if (window == nullptr || window->application == nullptr || state == nullptr ||
      !lattice::toolkit::on_owner_thread(window->application) ||
      state->struct_size < sizeof(*state))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  state->flags =
      (window->configured ? LATTICE_TOOLKIT_WINDOW_CONFIGURED : 0) |
      (window->close_request_received ? LATTICE_TOOLKIT_WINDOW_CLOSE_REQUESTED
                                      : 0) |
      (window->keyboard_focused ? LATTICE_TOOLKIT_WINDOW_KEYBOARD_FOCUSED : 0) |
      (window->closed ? LATTICE_TOOLKIT_WINDOW_CLOSED : 0);
  state->window_id = window->id;
  state->generation = window->generation;
  state->width = window->width;
  state->height = window->height;
  state->scale = window->scale;
  return LATTICE_TOOLKIT_RESULT_OK;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_set_ready_callback_v1(
    lattice_toolkit_window *window, lattice_toolkit_window_ready_fn callback,
    void *user_data) {
  if (window == nullptr || window->application == nullptr ||
      !lattice::toolkit::on_owner_thread(window->application) ||
      window->application->running || window->renderer != nullptr ||
      window->ready_callback_called)
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->ready_callback = callback;
  window->ready_user_data = user_data;
  return LATTICE_TOOLKIT_RESULT_OK;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_request_redraw(lattice_toolkit_window *window) {
  if (window == nullptr || window->closed || window->application == nullptr ||
      !lattice::toolkit::on_owner_thread(window->application))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!window->configured || window->commands == nullptr) {
    window->dirty = true;
    return LATTICE_TOOLKIT_RESULT_OK;
  }
  std::array<char, 512> message{};
  return lattice::toolkit::refresh_window_ui(window, message.data(),
                                             message.size());
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_request_close(lattice_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !lattice::toolkit::on_owner_thread(window->application))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->closed)
    return LATTICE_TOOLKIT_RESULT_OK;
  window->closed = true;
  window->dirty = false;
  if (window->application->dispatching) {
    window->close_deferred = true;
  } else {
    lattice::toolkit::close_window_backend(window);
  }
  return LATTICE_TOOLKIT_RESULT_OK;
}

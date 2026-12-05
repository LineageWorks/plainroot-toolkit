#include "internal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <new>
#include <string>
#include <string_view>

extern "C" int plainroot_toolkit_window_activate_v1(
    plainroot_toolkit_window *window, const char *token) {
  return window && plainroot::toolkit::on_owner_thread(window->application) &&
         !window->closed && plainroot_wayland_window_activate_v1(window->wayland_window, token);
}

extern "C" uint64_t plainroot_toolkit_window_request_activation_token_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_activation_token_fn callback,
    void *user_data) {
  auto *application = window == nullptr ? nullptr : window->application;
  if (!plainroot::toolkit::on_owner_thread(application) || window->closed ||
      application->input_window != window)
    return 0;
  return plainroot_wayland_window_request_activation_token_v1(
      window->wayland_window, application->input_serial, callback, user_data);
}

extern "C" void plainroot_toolkit_application_cancel_activation_token_v1(
    plainroot_toolkit_application *application, uint64_t request_id) {
  if (plainroot::toolkit::on_owner_thread(application))
    plainroot_wayland_display_cancel_activation_token_v1(application->display, request_id);
}

namespace {

bool erase_window(plainroot_toolkit_application *application,
                  plainroot_toolkit_window *window) {
  auto &windows = application->windows;
  const auto it =
      std::find_if(windows.begin(), windows.end(), [window](const auto &value) {
        return value.get() == window;
      });
  if (it == windows.end())
    return false;
  auto removed = std::move(*it);
  windows.erase(it);
  return true;
}

} // namespace

static plainroot_toolkit_result_v1 create_toplevel(
    plainroot_toolkit_application *application, plainroot_toolkit_window *parent,
    const plainroot_toolkit_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer,
    size_t error_buffer_size) {
  constexpr auto legacy_options_size =
      offsetof(plainroot_toolkit_window_options_v1, maximum_width);
  if (!plainroot::toolkit::on_owner_thread(application) || options == nullptr ||
      options->struct_size < legacy_options_size || out_window == nullptr ||
      options->title == nullptr || options->app_id == nullptr ||
      options->initial_width == 0 || options->initial_height == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_window = nullptr;
  constexpr size_t size_limits_size =
      offsetof(plainroot_toolkit_window_options_v1, maximum_height) +
      sizeof(uint32_t);
  constexpr size_t content_max_width_size =
      offsetof(plainroot_toolkit_window_options_v1, content_max_width) +
      sizeof(float);
  constexpr size_t parent_window_size =
      offsetof(plainroot_toolkit_window_options_v1,
               parent_window_identifier) +
      sizeof(const char *);
  constexpr size_t modal_size =
      offsetof(plainroot_toolkit_window_options_v1, modal) + sizeof(uint32_t);
  const bool has_size_limits = options->struct_size >= size_limits_size;
  const bool has_content_max_width =
      options->struct_size >= content_max_width_size;
  const bool has_parent_window = options->struct_size >= parent_window_size;
  const bool has_modal = options->struct_size >= modal_size;
  const uint32_t maximum_width =
      has_size_limits ? options->maximum_width : 0;
  const uint32_t maximum_height =
      has_size_limits ? options->maximum_height : 0;
  const float content_max_width =
      has_content_max_width ? options->content_max_width : 0.0F;
  if (parent != nullptr &&
      (application->shutting_down || parent->closed ||
       plainroot::toolkit::transient_blocks_input(parent) || parent->wayland_window == nullptr ||
       (has_parent_window && options->parent_window_identifier && *options->parent_window_identifier))) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size, "the local dialog parent is unavailable");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  for (auto *ancestor = parent; ancestor && options->ui_context; ancestor = ancestor->modal_parent_window)
    if (ancestor->ui_context == options->ui_context) {
      plainroot::toolkit::set_error(error_buffer, error_buffer_size, "the dialog requires a separate UI context");
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
  if (has_modal && options->modal > 1U)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if ((maximum_width != 0 && maximum_width < options->minimum_width) ||
      (maximum_height != 0 && maximum_height < options->minimum_height) ||
      !std::isfinite(content_max_width) || content_max_width < 0.0F ||
      content_max_width > 1.0e7F)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (float component : options->clear_color)
    if (!std::isfinite(component) || component < 0.0F || component > 1.0F)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto window = std::make_unique<plainroot_toolkit_window>();
    window->application = application;
    window->title = options->title;
    window->app_id = options->app_id;
    window->minimum_width = options->minimum_width;
    window->minimum_height = options->minimum_height;
    window->content_max_width = content_max_width;
    window->ui_context = options->ui_context;
    window->clear_color_uses_ui_theme = options->ui_context == nullptr;
    window->close_requested = close_requested;
    window->user_data = user_data;
    std::copy(options->clear_color, options->clear_color + 4,
              window->clear_color);
    plainroot_wayland_window_options_v1 wayland_options{};
    wayland_options.struct_size = sizeof(wayland_options);
    wayland_options.title = window->title.c_str();
    wayland_options.app_id = window->app_id.c_str();
    wayland_options.initial_width = options->initial_width;
    wayland_options.initial_height = options->initial_height;
    wayland_options.minimum_width = options->minimum_width;
    wayland_options.minimum_height = options->minimum_height;
    wayland_options.maximum_width = maximum_width;
    wayland_options.maximum_height = maximum_height;
    std::string parent_handle;
    if (has_parent_window && options->parent_window_identifier != nullptr) {
      const std::string_view identifier(options->parent_window_identifier);
      constexpr std::string_view wayland_prefix = "wayland:";
      if (identifier.starts_with(wayland_prefix) &&
          identifier.size() > wayland_prefix.size() &&
          identifier.size() <= wayland_prefix.size() + 4096U)
        parent_handle = identifier.substr(wayland_prefix.size());
    }
    wayland_options.parent_window_handle =
        parent_handle.empty() ? nullptr : parent_handle.c_str();
    wayland_options.modal = parent != nullptr || (has_modal && options->modal != 0U);
    std::array<char, 512> message{};
    const bool created = parent
        ? plainroot_wayland_window_create_transient_v1(parent->wayland_window, &wayland_options,
              &window->wayland_window, message.data(), message.size())
        : plainroot_wayland_window_create(application->display, &wayland_options,
              &window->wayland_window, message.data(), message.size());
    if (!created) {
      plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->id = plainroot_wayland_window_id(window->wayland_window);
    auto *raw = window.get();
    application->windows.push_back(std::move(window));

    const auto renderer_result = plainroot::toolkit::initialize_window_renderer(
        raw, error_buffer, error_buffer_size);
    if (renderer_result != PLAINROOT_TOOLKIT_RESULT_OK) {
      (void)erase_window(application, raw);
      return renderer_result;
    }

    plainroot::toolkit::sync_window_theme(*raw);
    if (parent) {
      plainroot::toolkit::attach_modal_dialog(parent, raw);
      if (raw->closed || parent->closed) {
        raw->closed = true;
        raw->destroy_deferred = true;
        if (!application->dispatching)
          plainroot::toolkit::finalize_deferred_closes(application);
        plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                     "dialog closed during focus transfer");
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      }
    }
    *out_window = raw;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "out of memory creating the window");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "unexpected error creating the window");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_create_v1(
    plainroot_toolkit_application *application, const plainroot_toolkit_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer, size_t error_buffer_size) {
  return create_toplevel(application, nullptr, options, close_requested, user_data,
                         out_window, error_buffer, error_buffer_size);
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_create_modal_dialog_v1(
    plainroot_toolkit_window *parent, const plainroot_toolkit_window_options_v1 *options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer, size_t error_buffer_size) {
  if (out_window) *out_window = nullptr;
  return create_toplevel(parent ? parent->application : nullptr, parent, options,
                         close_requested, user_data, out_window, error_buffer, error_buffer_size);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_ui_context_v1(
    plainroot_toolkit_window *window, plainroot_ui_context *context,
    char *error_buffer, size_t error_buffer_size) {
  using plainroot::toolkit::set_error;
  if (window == nullptr || context == nullptr || window->application == nullptr ||
      window->closed || window->ui_context != nullptr || window->configured ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->application->running || window->application->dispatching) {
    set_error(error_buffer, error_buffer_size,
              "attach a UI context once, before the window is configured or the application runs");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }

  for (auto *ancestor = window->modal_parent_window; ancestor; ancestor = ancestor->modal_parent_window)
    if (ancestor->ui_context == context) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (auto *child = window->modal_child_window; child; child = child->modal_child_window)
    if (child->ui_context == context) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->ui_context = context;
  if (window->clear_color_uses_ui_theme) {
    float surface[4]{};
    if (plainroot_ui_context_theme_color_v5(
            context, PLAINROOT_UI_COLOR_SURFACE_V3, surface) ==
        PLAINROOT_UI_RESULT_OK)
      std::copy_n(surface, 4, window->clear_color);
    window->clear_color_uses_ui_theme = false;
  }
  plainroot::toolkit::sync_window_theme(*window);
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_destroy(plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  auto *application = window->application;
  if (application->dispatching) {
    window->destroy_deferred = true;
    window->closed = true;
    window->dirty = false;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  if (application->running && !application->notifying_outputs_changed)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return erase_window(application, window)
             ? PLAINROOT_TOOLKIT_RESULT_OK
             : PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_get_state(const plainroot_toolkit_window *window,
                                 plainroot_toolkit_window_state_v1 *state) {
  if (window == nullptr || window->application == nullptr || state == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      state->struct_size < sizeof(*state))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  state->flags =
      (window->configured ? PLAINROOT_TOOLKIT_WINDOW_CONFIGURED : 0) |
      (window->close_request_received ? PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED
                                      : 0) |
      (window->keyboard_focused ? PLAINROOT_TOOLKIT_WINDOW_KEYBOARD_FOCUSED : 0) |
      (window->closed ? PLAINROOT_TOOLKIT_WINDOW_CLOSED : 0) |
      (window->suspended ? PLAINROOT_TOOLKIT_WINDOW_SUSPENDED : 0) |
      (plainroot_wayland_display_has_presentation_feedback_v1(
           window->application->display)
           ? PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_FEEDBACK_AVAILABLE
           : 0);
  state->window_id = window->id;
  state->generation = window->generation;
  state->width = window->width;
  state->height = window->height;
  state->scale = window->scale;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" uint64_t plainroot_toolkit_window_last_frame_sequence_v1(
    const plainroot_toolkit_window *window) {
  if (window == nullptr || window->wayland_window == nullptr ||
      window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return 0;
  return plainroot_wayland_window_last_frame_sequence_v1(
      window->wayland_window);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_get_content_bounds_v1(
    const plainroot_toolkit_window *window, plainroot_ui_rect_v1 *bounds) {
  if (window == nullptr || window->application == nullptr || bounds == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      bounds->struct_size < sizeof(*bounds))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *bounds = plainroot::toolkit::window_content_bounds(window);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_resize_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_resize_fn callback, void *user_data) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->configured)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->resize_callback = callback;
  window->resize_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_ready_callback_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_window_ready_fn callback,
    void *user_data) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->ready_callback_called)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->ready_callback = callback;
  window->ready_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_frame_ready_callback_v1(
    plainroot_toolkit_window *window, plainroot_toolkit_window_ready_fn callback,
    void *user_data) {
  if (window == nullptr || window->closed || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->frame_ready_callback = callback;
  window->frame_ready_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_first_frame_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_ready_fn callback, void *user_data) {
  if (window == nullptr || window->closed || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->has_presented_frame)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->first_frame_callback = callback;
  window->first_frame_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_keyboard_focus_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_keyboard_focus_fn callback, void *user_data) {
  if (window == nullptr || window->closed ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->keyboard_focus_callback = callback;
  window->keyboard_focus_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_pointer_presence_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_pointer_presence_fn callback, void *user_data) {
  if (window == nullptr || window->closed ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->pointer_presence_callback = callback;
  window->pointer_presence_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_context_menu_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_context_menu_fn callback, void *user_data) {
  if (window == nullptr || window->closed ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->context_menu_callback = callback;
  window->context_menu_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_presentation_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_presentation_fn callback, void *user_data) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->application->running || window->application->dispatching)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  window->presentation_callback = callback;
  window->presentation_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_request_redraw(plainroot_toolkit_window *window) {
  if (window == nullptr || window->closed || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  // An explicit redraw must reach the renderer even if emission compares
  // equal (for example after exposing a window or updating external content).
  window->dirty = true;
  if (!window->configured || window->commands == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  std::array<char, 512> message{};
  return plainroot::toolkit::request_window_ui_refresh(window, message.data(),
                                             message.size());
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_request_close(plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->closed)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  window->closed = true;
  window->dirty = false;
  if (window->application->dispatching) {
    window->close_deferred = true;
  } else {
    plainroot::toolkit::close_window_backend(window);
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

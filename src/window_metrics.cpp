#include "internal.hpp"

#include <algorithm>

namespace plainroot::toolkit {

plainroot_ui_rect_v1 window_content_bounds(
    const plainroot_toolkit_window *window) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  if (window == nullptr) return bounds;

  const float window_width = static_cast<float>(window->width);
  bounds.width = window_width;
  bounds.height = static_cast<float>(window->height);
  if (window->content_max_width > 0.0F &&
      window->content_max_width < window_width) {
    bounds.width = std::min(window->content_max_width, window_width);
    bounds.x = (window_width - bounds.width) * 0.5F;
  }
  return bounds;
}

void notify_window_resize(plainroot_toolkit_window *window) {
  if (window == nullptr) return;
  navigation_host_on_resize(window->navigation_host,
      static_cast<uint32_t>(window_content_bounds(window).width));
  if (window->resize_callback == nullptr) return;

  plainroot_toolkit_window_state_v1 state{};
  state.struct_size = sizeof(state);
  state.flags = PLAINROOT_TOOLKIT_WINDOW_CONFIGURED;
  if (window->close_request_received)
    state.flags |= PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED;
  if (window->keyboard_focused)
    state.flags |= PLAINROOT_TOOLKIT_WINDOW_KEYBOARD_FOCUSED;
  if (window->closed) state.flags |= PLAINROOT_TOOLKIT_WINDOW_CLOSED;
  state.window_id = window->id;
  state.generation = window->generation;
  state.width = window->width;
  state.height = window->height;
  state.scale = window->scale;
  const auto bounds = window_content_bounds(window);
  window->resize_callback(window->resize_user_data, window, &state, &bounds);
}

} // namespace plainroot::toolkit

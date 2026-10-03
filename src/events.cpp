#include "internal.hpp"

#include <array>
#include <cmath>

#include <linux/input-event-codes.h>

namespace {

lattice_toolkit_window *find_window(lattice_toolkit_application *application,
                                    uint64_t id) {
  for (const auto &window : application->windows)
    if (window->id == id)
      return window.get();
  return nullptr;
}

uint32_t map_key(uint32_t code) {
  switch (code) {
  case KEY_ESC:
    return LATTICE_UI_KEY_ESCAPE;
  case KEY_TAB:
    return LATTICE_UI_KEY_TAB;
  case KEY_ENTER:
  case KEY_KPENTER:
    return LATTICE_UI_KEY_ENTER;
  case KEY_SPACE:
    return LATTICE_UI_KEY_SPACE;
  default:
    return 0;
  }
}

uint32_t map_modifiers(uint32_t modifiers) {
  uint32_t mapped = 0;
  if ((modifiers & LATTICE_WAYLAND_MODIFIER_SHIFT) != 0)
    mapped |= LATTICE_UI_MODIFIER_SHIFT;
  return mapped;
}

lattice_toolkit_result_v1 send_ui_event(lattice_toolkit_window *window,
                                        uint32_t type, uint32_t key,
                                        uint32_t modifiers, float x, float y,
                                        char *error_buffer,
                                        size_t error_buffer_size) {
  lattice_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = type;
  event.key = key;
  event.modifiers = modifiers;
  event.x = x;
  event.y = y;
  if (lattice_ui_context_handle_event_v1(window->ui_context, &event) !=
      LATTICE_UI_RESULT_OK) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected an input event");
    return LATTICE_TOOLKIT_RESULT_UI_ERROR;
  }
  return lattice::toolkit::refresh_window_ui(window, error_buffer,
                                             error_buffer_size);
}

} // namespace

namespace lattice::toolkit {

lattice_toolkit_result_v1
process_event(lattice_toolkit_application *application,
              const lattice_wayland_event_v1 &event, char *error_buffer,
              size_t error_buffer_size) {
  auto *window = find_window(application, event.window_id);
  if (window == nullptr || window->closed)
    return LATTICE_TOOLKIT_RESULT_OK;

  switch (event.type) {
  case LATTICE_WAYLAND_EVENT_WINDOW_CONFIGURED:
  case LATTICE_WAYLAND_EVENT_WINDOW_SCALE_CHANGED: {
    lattice_wayland_window_state_v1 state{};
    state.struct_size = sizeof(state);
    if (!lattice_wayland_window_get_state(window->wayland_window, &state)) {
      set_error(error_buffer, error_buffer_size,
                "unable to read configured window state");
      return LATTICE_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    const uint64_t previous_generation = window->generation;
    const uint32_t previous_width = window->width;
    const uint32_t previous_height = window->height;
    const float previous_scale = window->scale;
    window->configured = (state.flags & LATTICE_WAYLAND_WINDOW_CONFIGURED) != 0;
    window->generation = state.generation;
    window->width = state.width;
    window->height = state.height;
    window->scale =
        std::isfinite(state.scale) && state.scale > 0.0F ? state.scale : 1.0F;
    window->keyboard_focused =
        (state.flags & LATTICE_WAYLAND_WINDOW_KEYBOARD_FOCUSED) != 0;
    if (window->renderer != nullptr && window->configured) {
      std::array<char, 512> message{};
      const bool target_changed = previous_generation != window->generation ||
                                  previous_width != window->width ||
                                  previous_height != window->height ||
                                  previous_scale != window->scale;
      if (previous_generation != 0 && target_changed &&
          !lattice_gfx_vulkan_renderer_reconcile(
              window->renderer, message.data(), message.size())) {
        set_error(error_buffer, error_buffer_size, message.data());
        return LATTICE_TOOLKIT_RESULT_GRAPHICS_ERROR;
      }
      return refresh_window_ui(window, error_buffer, error_buffer_size);
    }
    if (window->configured) {
      const auto result =
          initialize_window_renderer(window, error_buffer, error_buffer_size);
      if (result != LATTICE_TOOLKIT_RESULT_OK)
        return result;
      return refresh_window_ui(window, error_buffer, error_buffer_size);
    }
    window->dirty = true;
    return LATTICE_TOOLKIT_RESULT_OK;
  }
  case LATTICE_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED: {
    window->close_request_received = true;
    const int accepted =
        window->close_requested == nullptr
            ? 1
            : window->close_requested(window->user_data, window);
    window->close_request_received = false;
    if (accepted != 0) {
      window->closed = true;
      window->dirty = false;
      window->close_deferred = true;
    }
    return LATTICE_TOOLKIT_RESULT_OK;
  }
  case LATTICE_WAYLAND_EVENT_WINDOW_FRAME_READY:
    window->frame_pending = false;
    return LATTICE_TOOLKIT_RESULT_OK;
  case LATTICE_WAYLAND_EVENT_KEYBOARD_FOCUS_IN:
    window->keyboard_focused = true;
    return LATTICE_TOOLKIT_RESULT_OK;
  case LATTICE_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT:
    window->keyboard_focused = false;
    return send_ui_event(window, LATTICE_UI_EVENT_FOCUS_LOST, 0, 0, 0.0F, 0.0F,
                         error_buffer, error_buffer_size);
  case LATTICE_WAYLAND_EVENT_KEY:
    if ((event.flags & LATTICE_WAYLAND_EVENT_FLAG_PRESSED) != 0) {
      const uint32_t key = map_key(event.code);
      if (key != 0)
        return send_ui_event(window, LATTICE_UI_EVENT_KEY_DOWN, key,
                             map_modifiers(event.modifiers), 0.0F, 0.0F,
                             error_buffer, error_buffer_size);
    }
    return LATTICE_TOOLKIT_RESULT_OK;
  case LATTICE_WAYLAND_EVENT_POINTER_ENTER:
  case LATTICE_WAYLAND_EVENT_POINTER_MOTION:
    window->pointer_x = event.x;
    window->pointer_y = event.y;
    return LATTICE_TOOLKIT_RESULT_OK;
  case LATTICE_WAYLAND_EVENT_POINTER_LEAVE:
    return send_ui_event(window, LATTICE_UI_EVENT_POINTER_UP, 0, 0, -1.0F,
                         -1.0F, error_buffer, error_buffer_size);
  case LATTICE_WAYLAND_EVENT_POINTER_BUTTON:
    if (event.code == BTN_LEFT) {
      window->pointer_x = event.x;
      window->pointer_y = event.y;
      return send_ui_event(window,
                           (event.flags & LATTICE_WAYLAND_EVENT_FLAG_PRESSED) !=
                                   0
                               ? LATTICE_UI_EVENT_POINTER_DOWN
                               : LATTICE_UI_EVENT_POINTER_UP,
                           0, 0, event.x, event.y, error_buffer,
                           error_buffer_size);
    }
    return LATTICE_TOOLKIT_RESULT_OK;
  default:
    return LATTICE_TOOLKIT_RESULT_OK;
  }
}

lattice_toolkit_result_v1
dispatch_events(lattice_toolkit_application *application,
                int timeout_milliseconds, char *error_buffer,
                size_t error_buffer_size) {
  if (application == nullptr || application->dispatching ||
      !on_owner_thread(application))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  application->dispatching = true;
  struct DispatchGuard {
    lattice_toolkit_application *application;
    ~DispatchGuard() {
      lattice::toolkit::finalize_deferred_closes(application);
      application->dispatching = false;
    }
  } guard{application};

  std::array<char, 512> message{};
  if (!lattice_wayland_display_dispatch(application->display,
                                        timeout_milliseconds, message.data(),
                                        message.size())) {
    set_error(error_buffer, error_buffer_size, message.data());
    return LATTICE_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  lattice_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  while (lattice_wayland_display_next_event(application->display, &event)) {
    const auto result =
        process_event(application, event, error_buffer, error_buffer_size);
    if (result != LATTICE_TOOLKIT_RESULT_OK)
      return result;
  }
  return LATTICE_TOOLKIT_RESULT_OK;
}

} // namespace lattice::toolkit

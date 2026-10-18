#include "internal.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <limits>

#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

namespace {

constexpr uint32_t kSyntheticKeyRepeat = 1u << 31;

plainroot_toolkit_window *find_window(plainroot_toolkit_application *application,
                                    uint64_t id) {
  for (const auto &window : application->windows)
    if (window->id == id)
      return window.get();
  return nullptr;
}

uint32_t map_ui_modifiers(uint32_t modifiers) {
  uint32_t mapped = 0;
  if ((modifiers & PLAINROOT_WAYLAND_MODIFIER_SHIFT) != 0)
    mapped |= PLAINROOT_UI_MODIFIER_SHIFT;
  if ((modifiers & PLAINROOT_WAYLAND_MODIFIER_CONTROL) != 0)
    mapped |= PLAINROOT_UI_MODIFIER_CONTROL;
  if ((modifiers & PLAINROOT_WAYLAND_MODIFIER_ALT) != 0)
    mapped |= PLAINROOT_UI_MODIFIER_ALT;
  if ((modifiers & PLAINROOT_WAYLAND_MODIFIER_SUPER) != 0)
    mapped |= PLAINROOT_UI_MODIFIER_SUPER;
  return mapped;
}

plainroot_toolkit_result_v1 send_ui_key(plainroot_toolkit_window *window,
                                      uint32_t key, uint32_t modifiers,
                                      uint32_t event_type,
                                      uint8_t *handled, char *error_buffer,
                                      size_t error_buffer_size) {
  if (window->ui_context == nullptr) {
    if (handled != nullptr) *handled = 0;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = event_type;
  event.key = key;
  event.modifiers = map_ui_modifiers(modifiers);
  if (plainroot_ui_context_handle_event_v2(window->ui_context, &event, handled) !=
      PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected a key event");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 send_ui_event(plainroot_toolkit_window *window,
                                        uint32_t type, uint32_t key,
                                        uint32_t modifiers, float x, float y,
                                        char *error_buffer,
                                        size_t error_buffer_size) {
  if (window->ui_context == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = type;
  event.key = key;
  event.modifiers = modifiers;
  event.x = x;
  event.y = y;
  if (plainroot_ui_context_handle_event_v1(window->ui_context, &event) !=
      PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected an input event");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 send_ui_scroll(plainroot_toolkit_window *window,
                                         float delta_x, float delta_y,
                                         char *error_buffer,
                                         size_t error_buffer_size) {
  if (window->ui_context == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  if (plainroot_ui_context_handle_scroll_v1(
          window->ui_context, window->pointer_x, window->pointer_y,
          delta_x, delta_y) != PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected pointer scrolling");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

} // namespace

namespace plainroot::toolkit {

plainroot_toolkit_result_v1
process_event(plainroot_toolkit_application *application,
              const plainroot_wayland_event_v1 &event, char *error_buffer,
              size_t error_buffer_size) {
  if (event.type == PLAINROOT_WAYLAND_EVENT_KEYBOARD_REPEAT_INFO) {
    application->key_repeat_rate = std::max(0, event.width);
    application->key_repeat_delay = std::max(0, event.height);
    if (application->key_repeat_rate == 0) {
      for (const auto &candidate : application->windows)
        candidate->key_repeat_active = false;
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  auto *window = find_window(application, event.window_id);
  if (window == nullptr || window->closed)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  switch (event.type) {
  case PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED:
  case PLAINROOT_WAYLAND_EVENT_WINDOW_SCALE_CHANGED: {
    plainroot_wayland_window_state_v1 state{};
    state.struct_size = sizeof(state);
    if (!plainroot_wayland_window_get_state(window->wayland_window, &state)) {
      set_error(error_buffer, error_buffer_size,
                "unable to read configured window state");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    const uint64_t previous_generation = window->generation;
    const uint32_t previous_width = window->width;
    const uint32_t previous_height = window->height;
    const float previous_scale = window->scale;
    const bool previously_configured = window->configured;
    window->configured = (state.flags & PLAINROOT_WAYLAND_WINDOW_CONFIGURED) != 0;
    window->generation = state.generation;
    window->width = state.width;
    window->height = state.height;
    window->scale =
        std::isfinite(state.scale) && state.scale > 0.0F ? state.scale : 1.0F;
    window->keyboard_focused =
        (state.flags & PLAINROOT_WAYLAND_WINDOW_KEYBOARD_FOCUSED) != 0;
    const bool size_changed = !previously_configured ||
                              previous_width != window->width ||
                              previous_height != window->height;
    if (window->renderer != nullptr && window->configured) {
      const bool target_changed = !previously_configured ||
                                  previous_generation != window->generation ||
                                  previous_width != window->width ||
                                  previous_height != window->height ||
                                  previous_scale != window->scale;
      if (target_changed) {
        // UI commands can stay identical across scale/generation changes.
        // The replacement target still needs a commit. Keep the existing
        // callback armed, but allow drawing without waiting for the old frame.
        window->dirty = true;
        window->frame_pending = false;
        window->renderer_reconcile_pending = true;
      }
      if (size_changed) notify_window_resize(window);
      return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    }
    if (window->configured) {
      const auto result =
          initialize_window_renderer(window, error_buffer, error_buffer_size);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK)
        return result;
      window->ready_callback_called = true;
      if (window->ready_callback != nullptr)
        window->ready_callback(window->ready_user_data, window);
      notify_window_resize(window);
      return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    }
    window->dirty = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED: {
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
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY:
    window->frame_callback_armed = false;
    window->frame_pending = false;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN:
    window->keyboard_focused = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT:
    window->keyboard_focused = false;
    window->held_key_codes.clear();
    window->key_repeat_active = false;
    return send_ui_event(window, PLAINROOT_UI_EVENT_FOCUS_LOST, 0, 0, 0.0F, 0.0F,
                         error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_KEY: {
    const uint32_t ui_key = ui_key_from_wayland(event);
    if ((event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) == 0) {
      window->held_key_codes.erase(event.code);
      if (window->key_repeat_active &&
          window->repeating_key.code == event.code)
        window->key_repeat_active = false;
      if (ui_key == PLAINROOT_UI_KEY_TAB ||
          ui_key == PLAINROOT_UI_KEY_ENTER ||
          ui_key == PLAINROOT_UI_KEY_SPACE) {
        uint8_t ui_handled = 0;
        return send_ui_key(window, ui_key, event.modifiers,
                           PLAINROOT_UI_EVENT_KEY_UP, &ui_handled,
                           error_buffer, error_buffer_size);
      }
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    const bool repeated = !window->held_key_codes.insert(event.code).second;
    if ((event.flags & kSyntheticKeyRepeat) == 0 &&
        application->key_repeat_rate > 0) {
      window->repeating_key = event;
      window->key_repeat_active = true;
      window->key_repeat_deadline =
          std::chrono::steady_clock::now() +
          std::chrono::milliseconds(application->key_repeat_delay);
    }
    const uint32_t shortcut_key = shortcut_key_from_wayland(event);
    const uint32_t shortcut_modifiers =
        shortcut_modifiers_from_wayland(event.modifiers);
    const bool has_shortcut_modifier =
        (event.modifiers & (PLAINROOT_WAYLAND_MODIFIER_CONTROL |
                            PLAINROOT_WAYLAND_MODIFIER_ALT |
                            PLAINROOT_WAYLAND_MODIFIER_SUPER)) != 0;
    const bool printable = shortcut_key >= 0x20 && shortcut_key <= 0x10ffff;
    const bool clipboard_key =
        ui_key == PLAINROOT_UI_KEY_COPY || ui_key == PLAINROOT_UI_KEY_CUT ||
        ui_key == PLAINROOT_UI_KEY_PASTE;
    if (clipboard_key && window->ui_context != nullptr) {
      uint8_t ui_handled = 0;
      const auto result = send_ui_key(window, ui_key, event.modifiers,
                                      PLAINROOT_UI_EVENT_KEY_DOWN,
                                      &ui_handled, error_buffer,
                                      error_buffer_size);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
      if (ui_handled != 0) {
        if (ui_key == PLAINROOT_UI_KEY_COPY ||
            ui_key == PLAINROOT_UI_KEY_CUT) {
          const char *selected_text = nullptr;
          uint32_t selected_length = 0;
          if (plainroot_ui_context_get_selection_v1(
                  window->ui_context, &selected_text, &selected_length) !=
              PLAINROOT_UI_RESULT_OK) {
            set_error(error_buffer, error_buffer_size,
                      "unable to read the focused text selection");
            return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
          }
          if (selected_length != 0) {
            std::array<char, 512> clipboard_error{};
            if (!plainroot_wayland_display_set_clipboard_text_v1(
                    application->display, selected_text, selected_length,
                    clipboard_error.data(), clipboard_error.size())) {
              set_error(error_buffer, error_buffer_size,
                        clipboard_error.data());
              return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
            }
            if (ui_key == PLAINROOT_UI_KEY_CUT &&
                plainroot_ui_context_insert_text_v1(window->ui_context, "", 0) !=
                    PLAINROOT_UI_RESULT_OK) {
              set_error(error_buffer, error_buffer_size,
                        "unable to remove the focused text selection");
              return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
            }
          }
        } else {
          const char *clipboard_text = nullptr;
          size_t clipboard_length = 0;
          std::array<char, 512> clipboard_error{};
          if (!plainroot_wayland_display_get_clipboard_text_v1(
                  application->display, 1000, &clipboard_text,
                  &clipboard_length, clipboard_error.data(),
                  clipboard_error.size())) {
            set_error(error_buffer, error_buffer_size, clipboard_error.data());
            return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
          }
          if (clipboard_length > UINT32_MAX ||
              plainroot_ui_context_insert_text_v1(
                  window->ui_context, clipboard_text,
                  static_cast<uint32_t>(clipboard_length)) !=
                  PLAINROOT_UI_RESULT_OK) {
            set_error(error_buffer, error_buffer_size,
                      "unable to insert clipboard text");
            return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
          }
        }
        return request_window_ui_refresh(window, error_buffer, error_buffer_size);
      }
    }

    if (printable && !has_shortcut_modifier &&
        invoke_shortcut(
            application, window, shortcut_key, shortcut_modifiers, repeated,
            PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE)) {
      window->dirty = true;
      if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
      return request_window_ui_refresh(window, error_buffer,
                                       error_buffer_size);
    }

    if (window->ui_context != nullptr && printable && !has_shortcut_modifier) {
      std::array<char, 8> utf8{};
      const int length = xkb_keysym_to_utf8(event.keysym, utf8.data(), utf8.size());
      if (length > 1) {
        const auto inserted = plainroot_ui_context_insert_text_v1(
            window->ui_context, utf8.data(), static_cast<uint32_t>(length - 1));
        if (inserted != PLAINROOT_UI_RESULT_OK) {
          plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                      "the UI context rejected text input");
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
        }
        return request_window_ui_refresh(window, error_buffer,
                                         error_buffer_size);
      }
    }

    bool handled = false;
    if (ui_key != 0) {
      uint8_t ui_handled = 0;
      const auto result = send_ui_key(window, ui_key, event.modifiers,
                                      PLAINROOT_UI_EVENT_KEY_DOWN,
                                      &ui_handled, error_buffer,
                                      error_buffer_size);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
      handled = ui_handled != 0;
    }
    if (!handled && shortcut_key != 0 &&
        (has_shortcut_modifier || !printable) &&
        invoke_shortcut(application, window, shortcut_key,
                        shortcut_modifiers, repeated)) {
      window->dirty = true;
      if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
      return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_POINTER_ENTER:
    window->pointer_x = event.x;
    window->pointer_y = event.y;
    return send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0,
                         event.x, event.y, error_buffer,
                         error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_MOTION:
    window->pointer_x = event.x;
    window->pointer_y = event.y;
    return send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0,
                         event.x, event.y, error_buffer,
                         error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_AXIS:
    return send_ui_scroll(window, event.delta_x, event.delta_y,
                          error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE:
    window->pointer_button_down = false;
    return send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_UP, 0, 0, -1.0F,
                         -1.0F, error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON:
    if (event.code == BTN_LEFT) {
      window->pointer_x = event.x;
      window->pointer_y = event.y;
      window->pointer_button_down =
          (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) != 0;
      return send_ui_event(window,
                           (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) !=
                                   0
                               ? PLAINROOT_UI_EVENT_POINTER_DOWN
                               : PLAINROOT_UI_EVENT_POINTER_UP,
                           0, 0, event.x, event.y, error_buffer,
                           error_buffer_size);
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  default:
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
}

plainroot_toolkit_result_v1
dispatch_events(plainroot_toolkit_application *application,
                int timeout_milliseconds, char *error_buffer,
                size_t error_buffer_size) {
  if (application == nullptr || application->dispatching ||
      !on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  application->dispatching = true;
  struct DispatchGuard {
    plainroot_toolkit_application *application;
    ~DispatchGuard() {
      plainroot::toolkit::finalize_deferred_closes(application);
      application->dispatching = false;
    }
  } guard{application};

  auto now = std::chrono::steady_clock::now();
  auto effective_timeout = timeout_milliseconds;
  for (const auto &window : application->windows) {
    if (!window->key_repeat_active || window->closed) continue;
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        window->key_repeat_deadline - now).count();
    const int until_repeat = remaining <= 0 ? 0 :
        remaining > std::numeric_limits<int>::max()
            ? std::numeric_limits<int>::max()
            : static_cast<int>(remaining);
    if (effective_timeout < 0 || until_repeat < effective_timeout)
      effective_timeout = until_repeat;
  }

  std::array<char, 512> message{};
  if (!plainroot_wayland_display_dispatch(application->display,
                                        effective_timeout, message.data(),
                                        message.size())) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  while (plainroot_wayland_display_next_event(application->display, &event)) {
    const auto result =
        process_event(application, event, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK)
      return result;
  }
  now = std::chrono::steady_clock::now();
  const auto repeat_interval = application->key_repeat_rate > 0
      ? std::chrono::milliseconds(std::max(1, 1000 / application->key_repeat_rate))
      : std::chrono::milliseconds(0);
  for (const auto &window : application->windows) {
    if (!window->key_repeat_active || window->closed ||
        now < window->key_repeat_deadline)
      continue;
    auto repeated_event = window->repeating_key;
    repeated_event.flags |= kSyntheticKeyRepeat;
    window->key_repeat_deadline += repeat_interval;
    const auto repeat_result = process_event(
        application, repeated_event, error_buffer, error_buffer_size);
    if (repeat_result != PLAINROOT_TOOLKIT_RESULT_OK) return repeat_result;
  }
  const auto tasks_result =
      run_posted_tasks(application, error_buffer, error_buffer_size);
  if (tasks_result != PLAINROOT_TOOLKIT_RESULT_OK) return tasks_result;
  dispatch_settings(application);
  for (const auto &window : application->windows) {
    if (!window->ui_refresh_pending || window->closed) continue;
    window->ui_refresh_pending = false;
    if (!window->configured || window->ui_context == nullptr) continue;
    const auto refresh_result =
        refresh_window_ui(window.get(), error_buffer, error_buffer_size);
    if (refresh_result != PLAINROOT_TOOLKIT_RESULT_OK) return refresh_result;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace plainroot::toolkit

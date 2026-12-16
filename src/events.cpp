#include "internal.hpp"

#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unistd.h>
#include <vector>

#include <glib.h>
#include <plainroot/core/log.hpp>
#include <plainroot/ui/text_input.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <clocale>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

namespace {

void reset_compose(plainroot_toolkit_window *window) {
  if (window->compose) xkb_compose_state_reset(window->compose.get());
  window->compose_field = 0;
}

xkb_compose_state *compose_state(plainroot_toolkit_window *window) {
  if (window->compose_initialized) return window->compose.get();
  window->compose_initialized = true;
  auto *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!ctx) return nullptr;
  const char *locale = std::setlocale(LC_CTYPE, nullptr);
  if (!locale || std::string_view(locale) == "C") {
    for (const char *name : {"LC_ALL", "LC_CTYPE", "LANG"}) {
      const char *value = std::getenv(name);
      if (value && *value) { locale = value; break; }
    }
  }
  auto *table = xkb_compose_table_new_from_locale(ctx, locale ? locale : "C",
                                                   XKB_COMPOSE_COMPILE_NO_FLAGS);
  xkb_context_unref(ctx);
  if (!table) return nullptr;
  auto *state = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
  xkb_compose_table_unref(table);
  if (state) window->compose.reset(state, xkb_compose_state_unref);
  return state;
}

plainroot_toolkit_result_v1 clipboard_error(const char *message) {
  plainroot::core::logging::write(PLAINROOT_LOG_LEVEL_WARN, "toolkit.clipboard", message);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

bool suppresses_ui_defaults(uint8_t handling) {
  return handling == PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT ||
         handling == PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW;
}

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

uint32_t wayland_poll_events(gushort events) {
  uint32_t mapped = 0;
  if ((events & G_IO_IN) != 0)
    mapped |= PLAINROOT_WAYLAND_POLL_READABLE;
  if ((events & G_IO_OUT) != 0)
    mapped |= PLAINROOT_WAYLAND_POLL_WRITABLE;
  if ((events & G_IO_PRI) != 0)
    mapped |= PLAINROOT_WAYLAND_POLL_PRIORITY;
  return mapped;
}

gushort glib_poll_revents(uint32_t events) {
  gushort mapped = 0;
  if ((events & PLAINROOT_WAYLAND_POLL_READABLE) != 0)
    mapped |= G_IO_IN;
  if ((events & PLAINROOT_WAYLAND_POLL_WRITABLE) != 0)
    mapped |= G_IO_OUT;
  if ((events & PLAINROOT_WAYLAND_POLL_PRIORITY) != 0)
    mapped |= G_IO_PRI;
  if ((events & PLAINROOT_WAYLAND_POLL_ERROR) != 0)
    mapped |= G_IO_ERR;
  if ((events & PLAINROOT_WAYLAND_POLL_HANGUP) != 0)
    mapped |= G_IO_HUP;
  if ((events & PLAINROOT_WAYLAND_POLL_INVALID) != 0)
    mapped |= G_IO_NVAL;
  return mapped;
}

int milliseconds_until(std::chrono::steady_clock::time_point deadline,
                       std::chrono::steady_clock::time_point now) {
  if (deadline <= now)
    return 0;
  const auto remaining = deadline - now;
  auto milliseconds =
      std::chrono::duration_cast<std::chrono::milliseconds>(remaining);
  if (milliseconds < remaining)
    ++milliseconds;
  return static_cast<int>(std::min<int64_t>(
      milliseconds.count(), std::numeric_limits<int>::max()));
}

void drain_wakeup_fd(plainroot_toolkit_application *application) noexcept {
  if (application == nullptr || application->wake_fd < 0)
    return;
  uint64_t wake_count = 0;
  for (;;) {
    const auto read_count =
        read(application->wake_fd, &wake_count, sizeof(wake_count));
    if (read_count == static_cast<ssize_t>(sizeof(wake_count)))
      continue;
    if (read_count < 0 && errno == EINTR)
      continue;
    break;
  }
}

void close_after_event(plainroot_toolkit_window *window) {
  window->closed = true;
  window->dirty = false;
  window->close_deferred = true;
}

void request_user_close(plainroot_toolkit_window *window) {
  window->close_request_received = true;
  const bool is_popup = window->popup_parent != nullptr;
  const int accepted =
      window->close_requested == nullptr
          ? 1
          : window->close_requested(window->user_data, window);
  window->close_request_received = false;
  if (accepted != 0 || is_popup) close_after_event(window);
}

plainroot_toolkit_result_v1 dismiss_popup(plainroot_toolkit_window *popup) {
  if (popup->close_requested != nullptr)
    popup->close_requested(popup->user_data, popup);
  close_after_event(popup);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

bool popup_menu_closed(plainroot_toolkit_window *window) {
  uint32_t open = 1;
  return !window->closed && window->popup_menu != nullptr &&
         plainroot_ui_menu_get_open_v1(window->popup_menu, &open) == PLAINROOT_UI_RESULT_OK &&
         open == 0;
}

plainroot_toolkit_result_v1 send_ui_key(plainroot_toolkit_window *window,
                                      uint32_t key, uint32_t modifiers,
                                      uint32_t event_type,
                                      uint8_t *handled, char *error_buffer,
                                      size_t error_buffer_size) {
  if (window->ui_context == nullptr ||
      (window->popup_parent != nullptr && !window->popup_has_layout)) {
    if (handled != nullptr) *handled = 0;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = event_type;
  event.key = key;
  event.modifiers = map_ui_modifiers(modifiers);
  uint8_t local_handling = PLAINROOT_UI_EVENT_UNHANDLED;
  uint8_t *const handling = handled == nullptr ? &local_handling : handled;
  if (plainroot_ui_context_handle_event_v2(window->ui_context, &event,
                                           handling) != PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected a key event");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (popup_menu_closed(window)) return dismiss_popup(window);
  if (*handling == PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW ||
      *handling == PLAINROOT_UI_EVENT_UNHANDLED_NO_REDRAW)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 send_ui_event(plainroot_toolkit_window *window,
                                        uint32_t type, uint32_t key,
                                        uint32_t modifiers, float x, float y,
                                        char *error_buffer,
                                        size_t error_buffer_size) {
  if (window->ui_context == nullptr ||
      (window->popup_parent != nullptr && !window->popup_has_layout))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = type;
  event.key = key;
  event.modifiers = modifiers;
  event.x = x;
  event.y = y;
  uint8_t handling = PLAINROOT_UI_EVENT_UNHANDLED;
  if (plainroot_ui_context_handle_event_v2(window->ui_context, &event,
                                           &handling) != PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected an input event");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (popup_menu_closed(window)) return dismiss_popup(window);
  if (handling == PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW ||
      handling == PLAINROOT_UI_EVENT_UNHANDLED_NO_REDRAW)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 send_ui_scroll(plainroot_toolkit_window *window,
                                         const plainroot_wayland_event_v1 &axis,
                                         char *error_buffer,
                                         size_t error_buffer_size) {
  if (window->ui_context == nullptr ||
      (window->popup_parent != nullptr && !window->popup_has_layout))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  // Pointer motion and enter carry the same surface-local position. Use the
  // cache so the default route also works with previous Wayland builds.
  const plainroot_ui_scroll_input_v1 event{
      sizeof(event), map_ui_modifiers(axis.modifiers), window->pointer_x,
      window->pointer_y, axis.delta_x, axis.delta_y};
  if (plainroot_ui_context_handle_scroll_v2(window->ui_context, &event) !=
      PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "the UI context rejected pointer scrolling");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
  return plainroot::toolkit::request_window_ui_refresh(
      window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 send_ui_middle(
    plainroot_toolkit_window *window, uint32_t phase, float x, float y,
    char *error_buffer, std::size_t error_buffer_size) {
  if (window->ui_context == nullptr ||
      (window->popup_parent != nullptr && !window->popup_has_layout))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  uint8_t delivered = 0;
  if (plainroot_ui_context_handle_middle_v1(window->ui_context, phase, x, y,
                                           &delivered) != PLAINROOT_UI_RESULT_OK) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                 "the UI context rejected middle-button input");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (!delivered || window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
  return plainroot::toolkit::request_window_ui_refresh(window, error_buffer,
                                                        error_buffer_size);
}

bool input_profile_enabled() {
  const char *profile = std::getenv("PLAINROOT_PROFILE_INPUT");
  return profile != nullptr && profile[0] != '\0' && profile[0] != '0';
}

} // namespace

namespace plainroot::toolkit {

void cancel_middle_interaction(plainroot_toolkit_window *window) {
  if (window->ui_context != nullptr)
    (void)plainroot_ui_context_handle_middle_v1(window->ui_context,
        PLAINROOT_UI_MIDDLE_CANCEL, 0.0F, 0.0F, nullptr);
}

void sync_text_input(plainroot_toolkit_window *window, bool from_ime) {
  if (transient_blocks_input(window)) {
    if (window->ime_entered && window->wayland_window)
      plainroot_wayland_window_set_text_input_v1(window->wayland_window, nullptr);
    return;
  }
  if (window->closed || !window->ui_context || (!window->ime_entered && !window->compose_field)) return;
  plainroot_ui_text_input_state_v1 field{};
  field.struct_size = sizeof(field);
  if (plainroot_ui_context_get_text_input_v1(window->ui_context, &field) != PLAINROOT_UI_RESULT_OK)
    return;
  if (window->compose_field && field.field_id != window->compose_field) reset_compose(window);
  if (!window->ime_entered || !window->wayland_window) return;
  plainroot_wayland_text_input_state_v1 state{};
  state.struct_size = sizeof(state);
  state.field_id = field.field_id;
  state.surrounding = field.has_surrounding ? field.surrounding : nullptr;
  state.cursor = field.cursor;
  state.anchor = field.anchor;
  state.x = std::floor(field.caret.x);
  state.y = std::floor(field.caret.y);
  state.width = std::max(1.0F, std::ceil(field.caret.width));
  state.height = std::max(1.0F, std::ceil(field.caret.height));
  state.password = field.password;
  state.multiline = field.multiline;
  state.input_method_change = from_ime;
  plainroot_wayland_window_set_text_input_v1(window->wayland_window, field.field_id ? &state : nullptr);
}


void record_profile_frame_ready(plainroot_toolkit_window *window) {
  if (window == nullptr) return;
  const char *profile = std::getenv("PLAINROOT_PROFILE_RENDER");
  if (profile == nullptr || profile[0] == '\0' || profile[0] == '0') return;
  const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
  std::fprintf(stderr,
               "plainroot-toolkit-frame event=ready steady_ns=%llu target=%llu "
               "sequence=%llu dirty=%u pending=%u callback_armed=%u\n",
               static_cast<unsigned long long>(steady_ns),
               static_cast<unsigned long long>(window->id),
               static_cast<unsigned long long>(
                   window->profile_frame_callback_sequence),
               window->dirty ? 1U : 0U, window->frame_pending ? 1U : 0U,
               window->frame_callback_armed ? 1U : 0U);
  window->profile_frame_callback_sequence = 0;
}

void record_profile_window_configured(plainroot_toolkit_window *window) {
  if (window == nullptr || window->profile_initial_configure_logged) return;
  const char *profile = std::getenv("PLAINROOT_PROFILE_RENDER");
  if (profile == nullptr || profile[0] == '\0' || profile[0] == '0') return;
  const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
  std::fprintf(stderr,
               "plainroot-toolkit-frame event=configured steady_ns=%llu "
               "target=%llu width=%u height=%u\n",
               static_cast<unsigned long long>(steady_ns),
               static_cast<unsigned long long>(window->id), window->width,
               window->height);
  window->profile_initial_configure_logged = true;
}

plainroot_toolkit_result_v1
process_event(plainroot_toolkit_application *application,
              const plainroot_wayland_event_v1 &event, char *error_buffer,
              size_t error_buffer_size) {
  if (event.type == PLAINROOT_WAYLAND_EVENT_OUTPUT_ADDED ||
      event.type == PLAINROOT_WAYLAND_EVENT_OUTPUT_CHANGED ||
      event.type == PLAINROOT_WAYLAND_EVENT_OUTPUT_REMOVED) {
    application->outputs_changed = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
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

  if (transient_blocks_input(window)) {
    // Lifecycle and seat focus continue even when the compositor sends parent
    // input despite the modal hint. All other events, including gestures and
    // shortcuts, are suppressed before acquiring an input serial.
    switch (event.type) {
      case PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED:
      case PLAINROOT_WAYLAND_EVENT_WINDOW_SCALE_CHANGED:
      case PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY:
      case PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED:
      case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN:
      case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT:
      case PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_ENTER:
      case PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_LEAVE:
        break;
      default:
        return PLAINROOT_TOOLKIT_RESULT_OK;
    }
  }

  if (input_profile_enabled() && event.type == PLAINROOT_WAYLAND_EVENT_KEY &&
      (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) != 0) {
    const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                               std::chrono::steady_clock::now().time_since_epoch())
                               .count();
    std::fprintf(stderr,
                 "plainroot-toolkit-input event=key-down steady_ns=%llu "
                 "target=%llu keycode=%u keysym=0x%x modifiers=%u "
                 "time_ms=%u repeat=%u\n",
                 static_cast<unsigned long long>(steady_ns),
                 static_cast<unsigned long long>(window->id), event.code,
                 event.keysym, event.modifiers, event.time_milliseconds,
                 (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED) != 0 ? 1U : 0U);
  }

  struct InputScope {
    plainroot_toolkit_application *application;
    plainroot_toolkit_window *window;
    bool from_ime;
    ~InputScope() {
      sync_text_input(window, from_ime);
      application->input_serial = 0;
      application->input_window = nullptr;
    }
  } input_scope{application, window, event.type == PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE};
  if (event.input_serial != 0 && (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED) == 0 &&
      (event.type == PLAINROOT_WAYLAND_EVENT_KEY ||
       event.type == PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON)) {
    application->input_serial = event.input_serial;
    application->input_window = window;
  }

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
    const bool previously_suspended = window->suspended;
    window->suspended = (state.flags & PLAINROOT_WAYLAND_WINDOW_SUSPENDED) != 0;
    if (previously_suspended && !window->suspended) {
      window->animation_tick_initialized = false;
      window->dirty = true;
      window->frame_pending = false;
      window->reset_unavailable_frame_retry();
    }
    window->configured = (state.flags & PLAINROOT_WAYLAND_WINDOW_CONFIGURED) != 0;
    window->generation = state.generation;
    window->width = state.width;
    window->height = state.height;
    if (window->configured && !plainroot_wayland_window_get_buffer_size_v1(
            window->wayland_window, &window->buffer_width, &window->buffer_height)) {
      set_error(error_buffer, error_buffer_size, "invalid Wayland buffer extent");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->scale =
        std::isfinite(state.scale) && state.scale > 0.0F ? state.scale : 1.0F;
    window->keyboard_focused =
        (state.flags & PLAINROOT_WAYLAND_WINDOW_KEYBOARD_FOCUSED) != 0;
    if (profile_enabled()) {
      const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count();
      std::fprintf(stderr,
          "plainroot-toolkit-frame event=configure steady_ns=%llu target=%llu "
          "previously_configured=%u previous_generation=%llu generation=%llu "
          "previous_width=%u previous_height=%u width=%u height=%u "
          "previous_scale=%.4f scale=%.4f suspended=%u\n",
          static_cast<unsigned long long>(steady_ns),
          static_cast<unsigned long long>(window->id),
          previously_configured ? 1U : 0U,
          static_cast<unsigned long long>(previous_generation),
          static_cast<unsigned long long>(window->generation),
          previous_width, previous_height, window->width, window->height,
          previous_scale, window->scale, window->suspended ? 1U : 0U);
    }
    if (!previously_configured && window->configured)
      record_profile_window_configured(window);
    const bool size_changed = !previously_configured ||
                              previous_width != window->width ||
                              previous_height != window->height;
    if (window->configured) {
      if (window->renderer == nullptr) {
        const auto start_result = initialize_window_renderer(
            window, error_buffer, error_buffer_size);
        if (start_result != PLAINROOT_TOOLKIT_RESULT_OK)
          return start_result;
      } else if (window->renderer_surfaces_prepared) {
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
          window->reset_unavailable_frame_retry();
        }
      } else if (window->renderer_instance_ready) {
        const auto prepare_result = prepare_window_renderer_surfaces(
            window, error_buffer, error_buffer_size);
        if (prepare_result != PLAINROOT_TOOLKIT_RESULT_OK)
          return prepare_result;
      }
      if (size_changed) notify_window_resize(window);
      return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    }
    window->dirty = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED:
    request_user_close(window);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY:
    record_profile_frame_ready(window);
    if (++window->frame_ready_sequence == 0)
      ++window->frame_ready_sequence;
    window->frame_callback_armed = false;
    window->frame_pending = false;
    window->reset_unavailable_frame_retry();
    notify_first_frame(window);
    if (!window->closed && window->frame_ready_callback)
      window->frame_ready_callback(window->frame_ready_user_data, window);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_ENTER:
    window->ime_entered = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_LEAVE:
    window->ime_entered = false;
    if (!window->ui_context) return PLAINROOT_TOOLKIT_RESULT_OK;
    plainroot_ui_context_clear_preedit_v1(window->ui_context);
    return request_window_ui_refresh(window, error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE: {
    if (!window->ime_entered || !window->ui_context) return PLAINROOT_TOOLKIT_RESULT_OK;
    plainroot_wayland_text_edit_v1 edit{};
    edit.struct_size = sizeof(edit);
    if (!plainroot_wayland_display_get_text_edit_v1(application->display, &edit))
      return PLAINROOT_TOOLKIT_RESULT_OK;
    plainroot_ui_text_edit_v1 ui_edit{sizeof(ui_edit), edit.field_id, edit.preedit, edit.commit,
        edit.cursor_begin, edit.cursor_end, edit.delete_before, edit.delete_after};
    if (plainroot_ui_context_apply_text_edit_v1(window->ui_context, &ui_edit) != PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, "the focused control rejected an input method edit");
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
    return request_window_ui_refresh(window, error_buffer, error_buffer_size);
  }
  case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN: {
    window->keyboard_focused = true;
    const auto chooser_focus = std::exchange(window->file_chooser_restore_focus_id, 0);
    if (!transient_blocks_input(window)) {
      if (chooser_focus && !focused_control_id(window->ui_context))
        focus_control(window->ui_context, chooser_focus);
      if (!window->closed && window->modal_parent_window) initialize_dialog_focus(window);
    }
    if (!window->closed && window->keyboard_focus_callback != nullptr)
      window->keyboard_focus_callback(window->keyboard_focus_user_data, window, 1);
    if (window->configured && !window->closed && window->ui_context && window->commands)
      return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT: {
    if (window->active_file_chooser || window->file_chooser_completed_before_wayland_dispatch) {
      if (const auto focused = focused_control_id(window->ui_context))
        window->file_chooser_restore_focus_id = focused;
    }
    window->keyboard_focused = false;
    reset_compose(window);
    if (window->ime_entered && window->ui_context) plainroot_ui_context_clear_preedit_v1(window->ui_context);
    window->held_key_codes.clear();
    window->key_repeat_active = false;
    const auto result = send_ui_event(window, PLAINROOT_UI_EVENT_FOCUS_LOST,
                                     0, 0, 0.0F, 0.0F, error_buffer,
                                     error_buffer_size);
    if (!window->closed && window->keyboard_focus_callback != nullptr)
      window->keyboard_focus_callback(window->keyboard_focus_user_data, window, 0);
    return result;
  }
  case PLAINROOT_WAYLAND_EVENT_KEY: {
    const uint32_t ui_key = ui_key_from_wayland(event);
    if ((event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) == 0) {
      window->held_key_codes.erase(event.code);
      if (window->key_repeat_active &&
          window->repeating_key.code == event.code)
        window->key_repeat_active = false;
      if (ui_key == PLAINROOT_UI_KEY_TAB ||
          ui_key == PLAINROOT_UI_KEY_F2 ||
          ui_key == PLAINROOT_UI_KEY_ENTER ||
          ui_key == PLAINROOT_UI_KEY_SPACE) {
        uint8_t ui_handled = 0;
        return send_ui_key(window, ui_key, event.modifiers,
                           PLAINROOT_UI_EVENT_KEY_UP, &ui_handled,
                           error_buffer, error_buffer_size);
      }
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    if (window->popup_parent != nullptr && ui_key == PLAINROOT_UI_KEY_ESCAPE &&
        (window->popup_menu == nullptr || !window->popup_has_layout))
      return dismiss_popup(window);
    const bool newly_held = window->held_key_codes.insert(event.code).second;
    const bool repeated = !newly_held || (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED);
    const auto ui_modifiers = map_ui_modifiers(event.modifiers);
    if (!repeated &&
        ((event.keysym == XKB_KEY_Menu && ui_modifiers == 0) ||
         (event.keysym == XKB_KEY_F10 && ui_modifiers == PLAINROOT_UI_MODIFIER_SHIFT))) {
      if (window->context_menu_callback != nullptr &&
          (window->context_menu_callback(window->context_menu_user_data, window,
                                         1, 0, 0) != 0 || window->closed))
        return PLAINROOT_TOOLKIT_RESULT_OK;
      if (plainroot_ui_context_request_context_menu_v1(window->ui_context, 1, 0, 0))
        return request_window_ui_refresh(window, error_buffer, error_buffer_size);
    }
    if (!repeated && (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE) &&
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
    if (has_shortcut_modifier && window->compose_field) reset_compose(window);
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
      if (window->closed || suppresses_ui_defaults(ui_handled))
        return PLAINROOT_TOOLKIT_RESULT_OK;
      if (ui_handled != 0) {
        if (ui_key == PLAINROOT_UI_KEY_COPY ||
            ui_key == PLAINROOT_UI_KEY_CUT) {
          const char *selected_text = nullptr;
          uint32_t selected_length = 0;
          if (plainroot_ui_context_get_selection_v1(
                  window->ui_context, &selected_text, &selected_length) !=
              PLAINROOT_UI_RESULT_OK) {
            return clipboard_error("Unable to read the focused text selection.");
          }
          if (selected_length != 0) {
            std::array<char, 512> backend_error{};
            if (!plainroot_wayland_display_set_clipboard_text_v1(
                    application->display, selected_text, selected_length,
                    backend_error.data(), backend_error.size())) {
              return clipboard_error(backend_error.data());
            }
            if (ui_key == PLAINROOT_UI_KEY_CUT &&
                plainroot_ui_context_insert_text_v1(window->ui_context, "", 0) !=
                    PLAINROOT_UI_RESULT_OK) {
              return clipboard_error("Unable to remove the focused text selection.");
            }
          }
        } else {
          const char *clipboard_text = nullptr;
          size_t clipboard_length = 0;
          std::array<char, 512> backend_error{};
          if (!plainroot_wayland_display_get_clipboard_text_v1(
                  application->display, 1000, &clipboard_text,
                  &clipboard_length, backend_error.data(),
                  backend_error.size())) {
            return clipboard_error(backend_error.data());
          }
          if (clipboard_length == 0) return PLAINROOT_TOOLKIT_RESULT_OK;
          if (clipboard_length > UINT32_MAX ||
              plainroot_ui_context_insert_text_v1(
                  window->ui_context, clipboard_text,
                  static_cast<uint32_t>(clipboard_length)) !=
                  PLAINROOT_UI_RESULT_OK) {
            return clipboard_error("Unable to insert clipboard text.");
          }
        }
        return request_window_ui_refresh(window, error_buffer, error_buffer_size);
      }
    }

    if (window->ui_context && !has_shortcut_modifier) {
      auto *state = compose_state(window);
      if (state && xkb_compose_state_feed(state, event.keysym) == XKB_COMPOSE_FEED_ACCEPTED) {
        const auto status = xkb_compose_state_get_status(state);
        if (status != XKB_COMPOSE_NOTHING) {
          plainroot_ui_text_input_state_v1 field{};
          field.struct_size = sizeof(field);
          plainroot_ui_context_get_text_input_v1(window->ui_context, &field);
          const bool active = field.field_id &&
              (!window->compose_field || window->compose_field == field.field_id);
          if (active && status == XKB_COMPOSE_COMPOSING) {
            window->compose_field = field.field_id;
            window->key_repeat_active = false;
            return PLAINROOT_TOOLKIT_RESULT_OK;
          }
          if (active && status == XKB_COMPOSE_COMPOSED) {
            const int length = xkb_compose_state_get_utf8(state, nullptr, 0);
            if (length > 0) {
              std::string text(static_cast<size_t>(length) + 1, '\0');
              xkb_compose_state_get_utf8(state, text.data(), text.size());
              reset_compose(window);
              window->key_repeat_active = false;
              if (plainroot_ui_context_insert_text_v1(window->ui_context, text.data(), length) !=
                  PLAINROOT_UI_RESULT_OK) {
                set_error(error_buffer, error_buffer_size, "the focused control rejected composed text");
                return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
              }
              return request_window_ui_refresh(window, error_buffer, error_buffer_size);
            }
          }
          reset_compose(window);
          if (active && status == XKB_COMPOSE_CANCELLED) return PLAINROOT_TOOLKIT_RESULT_OK;
        }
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
    if (!handled && !repeated && !event.modifiers && window->modal_parent_window &&
        ui_key == PLAINROOT_UI_KEY_ESCAPE && !window->closed) {
      request_user_close(window);
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  case PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE:
  case PLAINROOT_WAYLAND_EVENT_POINTER_PINCH:
    dispatch_pointer_gesture(window, event);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  case PLAINROOT_WAYLAND_EVENT_POINTER_ENTER:
    window->pointer_x = event.x;
    window->pointer_y = event.y;
    if (window->pointer_presence_callback != nullptr)
      window->pointer_presence_callback(window->pointer_presence_user_data, window, 1);
    if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
    return send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, 0,
                         event.x, event.y, error_buffer,
                         error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_MOTION: {
    window->pointer_x = event.x;
    window->pointer_y = event.y;
    const auto result = send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_MOVE,
                                      0, 0, event.x, event.y, error_buffer,
                                      error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK || window->closed) return result;
    return send_ui_middle(window, PLAINROOT_UI_MIDDLE_UPDATE, event.x, event.y,
                          error_buffer, error_buffer_size);
  }
  case PLAINROOT_WAYLAND_EVENT_POINTER_AXIS:
    return send_ui_scroll(window, event, error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE:
    window->pointer_button_down = false;
    cancel_middle_interaction(window);
    if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
    if (window->pointer_presence_callback != nullptr)
      window->pointer_presence_callback(window->pointer_presence_user_data, window, 0);
    if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
    return send_ui_event(window, PLAINROOT_UI_EVENT_POINTER_UP, 0, 0, -1.0F,
                         -1.0F, error_buffer, error_buffer_size);
  case PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON:
    if (window->popup_child != nullptr && !window->popup_child->closed &&
        (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) != 0) {
      return dismiss_popup(window->popup_child);
    }
    if (event.code == BTN_RIGHT &&
        (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) != 0) {
      if (window->context_menu_callback != nullptr) {
        window->context_menu_callback(window->context_menu_user_data, window,
                                      0, event.x, event.y);
      } else if (plainroot_ui_context_request_context_menu_v1(window->ui_context, 0,
                                                             event.x, event.y)) {
        return request_window_ui_refresh(window, error_buffer, error_buffer_size);
      }
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    if (event.code == BTN_MIDDLE) {
      const auto phase = (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) != 0
          ? PLAINROOT_UI_MIDDLE_BEGIN : PLAINROOT_UI_MIDDLE_END;
      return send_ui_middle(window, phase, event.x, event.y, error_buffer, error_buffer_size);
    }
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
                           0, map_ui_modifiers(event.modifiers), event.x, event.y,
                           error_buffer, error_buffer_size);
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
  const bool profile_event_loop = profile_enabled();
  const auto dispatch_started = profile_event_loop
                                    ? std::chrono::steady_clock::now()
                                    : std::chrono::steady_clock::time_point{};
  application->dispatching = true;
  struct DispatchGuard {
    plainroot_toolkit_application *application;
    ~DispatchGuard() {
      plainroot::toolkit::finalize_deferred_closes(application);
      application->dispatching = false;
    }
  } guard{application};

  const bool animations_were_active = application->animations_active;
  auto *main_context = reinterpret_cast<GMainContext *>(application->main_context);
  if (main_context == nullptr || timeout_milliseconds < -1) {
    set_error(error_buffer, error_buffer_size,
              "the application event loop is not initialized");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  if (!g_main_context_acquire(main_context)) {
    set_error(error_buffer, error_buffer_size,
              "unable to acquire the application's GLib main context");
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  struct MainContextGuard {
    GMainContext *context;
    bool acquired = true;
    void release() {
      if (!acquired) return;
      g_main_context_release(context);
      acquired = false;
    }
    ~MainContextGuard() { release(); }
  } context_guard{main_context};

  gint glib_priority = G_PRIORITY_DEFAULT;
  const gboolean glib_pending =
      g_main_context_prepare(main_context, &glib_priority);
  gint glib_timeout = -1;
  gint required_poll_fds = g_main_context_query(
      main_context, glib_priority, &glib_timeout, nullptr, 0);
  if (required_poll_fds < 0) {
    set_error(error_buffer, error_buffer_size,
              "unable to query the application's main context");
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }

  std::vector<GPollFD> glib_poll_fds;
  std::vector<plainroot_wayland_poll_fd_v1> additional_fds;
  std::vector<size_t> glib_fd_indices;
  size_t wake_fd_index = std::numeric_limits<size_t>::max();
  try {
    for (;;) {
      glib_poll_fds.resize(static_cast<size_t>(required_poll_fds));
      const gint actual_poll_fds = g_main_context_query(
          main_context, glib_priority, &glib_timeout,
          glib_poll_fds.empty() ? nullptr : glib_poll_fds.data(),
          required_poll_fds);
      if (actual_poll_fds < 0) {
        set_error(error_buffer, error_buffer_size,
                  "unable to query the application's main context");
        return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
      }
      if (actual_poll_fds <= required_poll_fds) {
        glib_poll_fds.resize(static_cast<size_t>(actual_poll_fds));
        required_poll_fds = actual_poll_fds;
        break;
      }
      required_poll_fds = actual_poll_fds;
    }

    additional_fds.reserve(glib_poll_fds.size() +
                           (application->wake_fd >= 0 ? 1U : 0U));
    glib_fd_indices.reserve(glib_poll_fds.size());
    if (application->wake_fd >= 0) {
      plainroot_wayland_poll_fd_v1 descriptor{};
      descriptor.struct_size = sizeof(descriptor);
      descriptor.fd = application->wake_fd;
      descriptor.events = PLAINROOT_WAYLAND_POLL_READABLE;
      wake_fd_index = additional_fds.size();
      additional_fds.push_back(descriptor);
    }
    for (const auto &glib_fd : glib_poll_fds) {
      if (glib_fd.fd < 0) {
        glib_fd_indices.push_back(std::numeric_limits<size_t>::max());
        continue;
      }
      plainroot_wayland_poll_fd_v1 descriptor{};
      descriptor.struct_size = sizeof(descriptor);
      descriptor.fd = glib_fd.fd;
      descriptor.events = wayland_poll_events(glib_fd.events);
      glib_fd_indices.push_back(additional_fds.size());
      additional_fds.push_back(descriptor);
    }
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate event-loop poll descriptors");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }

  auto effective_timeout = timeout_milliseconds;
  auto now = std::chrono::steady_clock::now();
  const auto include_timeout = [&effective_timeout](int candidate) {
    if (effective_timeout < 0 || candidate < effective_timeout)
      effective_timeout = candidate;
  };
  if (glib_pending)
    include_timeout(0);
  if (glib_timeout >= 0)
    include_timeout(glib_timeout);
  if (application->animation_deadline_active)
    include_timeout(milliseconds_until(application->animation_deadline, now));
  for (const auto &window : application->windows) {
    if (window->closed) continue;
    if (window->configured && !window->suspended && window->dirty &&
        window->render_retry_at)
      include_timeout(milliseconds_until(*window->render_retry_at, now));
    if (window->key_repeat_active)
      include_timeout(milliseconds_until(window->key_repeat_deadline, now));
    if (window->snackbar_deadline_active)
      include_timeout(milliseconds_until(window->snackbar_expires_at, now));
  }

  std::array<char, 512> message{};
  const auto poll_started = profile_event_loop
                                ? std::chrono::steady_clock::now()
                                : std::chrono::steady_clock::time_point{};
  if (!plainroot_wayland_display_dispatch_with_fds_v1(
          application->display,
          additional_fds.empty() ? nullptr : additional_fds.data(),
          additional_fds.size(), effective_timeout, message.data(),
          message.size())) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  const auto poll_finished = profile_event_loop
                                 ? std::chrono::steady_clock::now()
                                 : std::chrono::steady_clock::time_point{};
  const bool wake_fd_ready =
      wake_fd_index != std::numeric_limits<size_t>::max() &&
      (additional_fds[wake_fd_index].revents &
       PLAINROOT_WAYLAND_POLL_READABLE) != 0;
  for (size_t index = 0; index < glib_poll_fds.size(); ++index) {
    const auto poll_index = glib_fd_indices[index];
    glib_poll_fds[index].revents =
        poll_index == std::numeric_limits<size_t>::max()
            ? 0
            : glib_poll_revents(additional_fds[poll_index].revents);
  }
  if (g_main_context_check(
          main_context, glib_priority,
          glib_poll_fds.empty() ? nullptr : glib_poll_fds.data(),
          required_poll_fds))
    g_main_context_dispatch(main_context);
  context_guard.release();
  const auto glib_dispatch_finished = profile_event_loop
                                          ? std::chrono::steady_clock::now()
                                          : std::chrono::steady_clock::time_point{};

  if (wake_fd_index != std::numeric_limits<size_t>::max() &&
      (additional_fds[wake_fd_index].revents &
       (PLAINROOT_WAYLAND_POLL_ERROR | PLAINROOT_WAYLAND_POLL_HANGUP |
        PLAINROOT_WAYLAND_POLL_INVALID)) != 0) {
    set_error(error_buffer, error_buffer_size,
              "the toolkit event-loop wake descriptor failed");
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  drain_wakeup_fd(application);
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  while (plainroot_wayland_display_next_event(application->display, &event)) {
    const auto result =
        process_event(application, event, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK)
      return result;
  }
  for (const auto &window : application->windows)
    window->file_chooser_completed_before_wayland_dispatch = false;
  plainroot_wayland_presentation_feedback_v1 presentation{};
  presentation.struct_size = sizeof(presentation);
  while (plainroot_wayland_display_next_presentation_feedback_v1(
      application->display, &presentation)) {
    auto *window = find_window(application, presentation.window_id);
    if (window == nullptr) continue;
    if (profile_enabled()) {
      const auto now = std::chrono::steady_clock::now();
      const auto steady_ns = std::chrono::duration_cast<
          std::chrono::nanoseconds>(now.time_since_epoch()).count();
      std::fprintf(
          stderr,
          "plainroot-toolkit-frame event=presentation-received "
          "steady_ns=%llu target=%llu frame_sequence=%llu outcome=%u "
          "clock_id=%u timestamp=%u:%u.%09u refresh_ns=%u "
          "output_sequence=%u:%u flags=0x%x\n",
          static_cast<unsigned long long>(steady_ns),
          static_cast<unsigned long long>(window->id),
          static_cast<unsigned long long>(presentation.frame_sequence),
          presentation.outcome, presentation.clock_id,
          presentation.seconds_high, presentation.seconds_low,
          presentation.nanoseconds, presentation.refresh_nanoseconds,
          presentation.sequence_high, presentation.sequence_low,
          presentation.flags);
    }
    if (window->closed || window->presentation_callback == nullptr) continue;
    plainroot_toolkit_presentation_feedback_v1 callback_feedback{};
    callback_feedback.struct_size = sizeof(callback_feedback);
    callback_feedback.outcome = presentation.outcome;
    callback_feedback.frame_sequence = presentation.frame_sequence;
    callback_feedback.clock_id = presentation.clock_id;
    callback_feedback.seconds_high = presentation.seconds_high;
    callback_feedback.seconds_low = presentation.seconds_low;
    callback_feedback.nanoseconds = presentation.nanoseconds;
    callback_feedback.refresh_nanoseconds = presentation.refresh_nanoseconds;
    callback_feedback.sequence_high = presentation.sequence_high;
    callback_feedback.sequence_low = presentation.sequence_low;
    callback_feedback.flags = presentation.flags;
    window->presentation_callback(window->presentation_user_data, window,
                                  &callback_feedback);
  }
  const auto wayland_dispatch_finished =
      profile_event_loop ? std::chrono::steady_clock::now()
                         : std::chrono::steady_clock::time_point{};
  now = std::chrono::steady_clock::now();
  const auto repeat_started = profile_event_loop
                                  ? std::chrono::steady_clock::now()
                                  : std::chrono::steady_clock::time_point{};
  const auto repeat_interval = application->key_repeat_rate > 0
      ? std::chrono::milliseconds(std::max(1, 1000 / application->key_repeat_rate))
      : std::chrono::milliseconds(0);
  for (const auto &window : application->windows) {
    if (!window->key_repeat_active || window->closed ||
        now < window->key_repeat_deadline)
      continue;
    auto repeated_event = window->repeating_key;
    if (!plainroot_wayland_window_resolve_key_repeat_v1(window->wayland_window,
            repeated_event.code, &repeated_event.keysym, &repeated_event.modifiers)) {
      window->key_repeat_active = false;
      continue;
    }
    repeated_event.input_serial = 0;
    repeated_event.flags |= PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED;
    window->key_repeat_deadline += repeat_interval;
    const auto repeat_result = process_event(
        application, repeated_event, error_buffer, error_buffer_size);
    if (repeat_result != PLAINROOT_TOOLKIT_RESULT_OK) return repeat_result;
  }
  const auto repeat_finished = profile_event_loop
                                   ? std::chrono::steady_clock::now()
                                   : std::chrono::steady_clock::time_point{};
  const auto posted_tasks_started = profile_event_loop
                                        ? std::chrono::steady_clock::now()
                                        : std::chrono::steady_clock::time_point{};
  const auto task_runner_started = posted_tasks_started;
  const auto tasks_result =
      run_posted_tasks(application, error_buffer, error_buffer_size);
  if (tasks_result != PLAINROOT_TOOLKIT_RESULT_OK) return tasks_result;
  const auto task_runner_finished = profile_event_loop
                                        ? std::chrono::steady_clock::now()
                                        : std::chrono::steady_clock::time_point{};
  const auto settings_dispatch_started = profile_event_loop
                                             ? std::chrono::steady_clock::now()
                                             : std::chrono::steady_clock::time_point{};
  dispatch_settings(application);
  const auto posted_tasks_finished = profile_event_loop
                                         ? std::chrono::steady_clock::now()
                                         : std::chrono::steady_clock::time_point{};
  const auto refresh_started = profile_event_loop
                                   ? std::chrono::steady_clock::now()
                                   : std::chrono::steady_clock::time_point{};
  for (const auto &window : application->windows) {
    if (!window->ui_refresh_pending || window->closed) continue;
    window->ui_refresh_pending = false;
    if (!window->configured || window->ui_context == nullptr) continue;
    const auto refresh_result =
        refresh_window_ui(window.get(), error_buffer, error_buffer_size);
    if (refresh_result != PLAINROOT_TOOLKIT_RESULT_OK) return refresh_result;
  }
  if (!animations_were_active) {
    const auto tick = std::chrono::steady_clock::now();
    for (const auto &window : application->windows) {
      if (window->ui_context == nullptr || window->closed) continue;
      window->last_animation_tick = tick;
      window->animation_tick_initialized = true;
    }
  }
  if (profile_event_loop) {
    const auto dispatch_finished = std::chrono::steady_clock::now();
    const auto milliseconds = [](auto later, auto earlier) {
      return std::chrono::duration<double, std::milli>(later - earlier)
          .count();
    };
    const double total_ms = milliseconds(dispatch_finished, dispatch_started);
    if (total_ms >= 25.0) {
      std::fprintf(stderr,
                   "plainroot-toolkit-event-loop total_ms=%.3f "
                   "pre_poll_ms=%.3f poll_ms=%.3f glib_dispatch_ms=%.3f "
                   "wayland_dispatch_ms=%.3f repeat_ms=%.3f "
                   "posted_tasks_ms=%.3f refresh_ms=%.3f "
                   "task_runner_ms=%.3f settings_dispatch_ms=%.3f "
                   "glib_timeout_ms=%d effective_timeout_ms=%d "
                   "glib_pending=%u wake_fd_ready=%u\n",
                   total_ms, milliseconds(poll_started, dispatch_started),
                   milliseconds(poll_finished, poll_started),
                   milliseconds(glib_dispatch_finished, poll_finished),
                   milliseconds(wayland_dispatch_finished,
                                glib_dispatch_finished),
                   milliseconds(repeat_finished, repeat_started),
                   milliseconds(posted_tasks_finished, posted_tasks_started),
                   milliseconds(dispatch_finished, refresh_started),
                   milliseconds(task_runner_finished, task_runner_started),
                   milliseconds(posted_tasks_finished,
                                settings_dispatch_started),
                   glib_timeout, effective_timeout, glib_pending ? 1U : 0U,
                   wake_fd_ready ? 1U : 0U);
    }
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace plainroot::toolkit

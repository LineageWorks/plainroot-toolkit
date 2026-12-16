#include "internal.hpp"
#include <plainroot/ui/text_input.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "model_collection_internal.hpp"
#include <plainroot/ui/accessibility.h>
#include <fontconfig/fontconfig.h>
#include <fstream>
#include <iterator>
#include <array>
#include <cstdio>
#include <iostream>
#include <linux/input-event-codes.h>
#include <memory>
#include <string>
#include <vector>
#include <glib.h>

namespace {
uint32_t ui_refresh_requests = 0;
}

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace plainroot::toolkit {

bool on_owner_thread(const plainroot_toolkit_application*) { return true; }
bool profile_enabled() { return false; }

void set_error(char* buffer, size_t size, const char* message) {
  if (buffer == nullptr || size == 0) return;
  std::snprintf(buffer, size, "%s", message == nullptr ? "" : message);
}

void dispatch_settings(plainroot_toolkit_application*) {}
void record_profile_render(double) {}
void record_profile_frame_submitted(plainroot_toolkit_window*, uint32_t, uint64_t) {}

plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window*, char*, size_t) {
  ++ui_refresh_requests;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 initialize_window_renderer(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 prepare_window_renderer_surfaces(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 refresh_window_ui(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 draw_window(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

void close_window_backend(plainroot_toolkit_window*) {}
void dismiss_active_dialog(plainroot_toolkit_window*, bool) {}
void dismiss_active_sheet(plainroot_toolkit_window*, bool) {}

plainroot_ui_rect_v1 window_content_bounds(
    const plainroot_toolkit_window*) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  return result;
}

void notify_window_resize(plainroot_toolkit_window*) {}
void navigation_host_on_resize(plainroot_toolkit_navigation_host*, uint32_t) {}
void navigation_host_detach_window(plainroot_toolkit_navigation_host*,
                                   plainroot_toolkit_window*) {}
void close_navigation_drawer(plainroot_toolkit_navigation_host*) {}
void finalize_deferred_closes(plainroot_toolkit_application*) {}

plainroot_toolkit_result_v1 run_posted_tasks(
    plainroot_toolkit_application*, char*, size_t) noexcept {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace plainroot::toolkit

namespace {
int captured_dispatch_timeout = -2;
uint8_t injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
uint32_t ui_event_dispatches = 0;
uint32_t clipboard_selection_reads = 0;
bool clipboard_available = true;
std::string clipboard_contents;
uint32_t clipboard_writes = 0;
uint32_t text_insertions = 0;
std::string inserted_text;
uint64_t focused_field = 1;
std::vector<uint32_t> middle_events;
plainroot_ui_scroll_input_v1 captured_axis{};
bool tracking_middle = false;
bool middle_owned = false;
}  // namespace

extern "C" plainroot_ui_result_v1 plainroot_ui_context_handle_event_v2(
    plainroot_ui_context *, const plainroot_ui_event_v1 *, uint8_t *handled) {
  ++ui_event_dispatches;
  if (handled != nullptr) *handled = injected_ui_handling;
  return PLAINROOT_UI_RESULT_OK;
}

extern "C" plainroot_ui_result_v1 plainroot_ui_context_handle_middle_v1(
    plainroot_ui_context*, uint32_t phase, float, float, uint8_t* delivered) {
  bool dispatched = false;
  if (tracking_middle) {
    if (phase == PLAINROOT_UI_MIDDLE_BEGIN && !middle_owned) {
      middle_owned = dispatched = true;
    } else if (phase != PLAINROOT_UI_MIDDLE_BEGIN && middle_owned) {
      dispatched = true;
      if (phase == PLAINROOT_UI_MIDDLE_END || phase == PLAINROOT_UI_MIDDLE_CANCEL)
        middle_owned = false;
    }
    if (dispatched) middle_events.push_back(phase);
  }
  if (delivered) *delivered = dispatched;
  return PLAINROOT_UI_RESULT_OK;
}

extern "C" plainroot_ui_result_v1 plainroot_ui_context_handle_scroll_v2(
    plainroot_ui_context*, const plainroot_ui_scroll_input_v1* event) {
  captured_axis = *event;
  return PLAINROOT_UI_RESULT_OK;
}

extern "C" plainroot_ui_result_v1 plainroot_ui_context_get_selection_v1(
    plainroot_ui_context *, const char **utf8, uint32_t *utf8_length) {
  ++clipboard_selection_reads;
  if (utf8 != nullptr) *utf8 = "visible slice";
  if (utf8_length != nullptr) *utf8_length = 13;
  return PLAINROOT_UI_RESULT_OK;
}

extern "C" plainroot_ui_result_v1 plainroot_ui_context_get_text_input_v1(
    plainroot_ui_context *, plainroot_ui_text_input_state_v1 *out) {
  out->field_id = focused_field;
  return PLAINROOT_UI_RESULT_OK;
}
extern "C" plainroot_ui_result_v1 plainroot_ui_context_insert_text_v1(
    plainroot_ui_context *, const char *text, uint32_t length) {
  inserted_text.assign(text, length);
  ++text_insertions;
  return PLAINROOT_UI_RESULT_OK;
}

extern "C" int plainroot_wayland_display_set_clipboard_text_v1(
    plainroot_wayland_display *, const char *, size_t, char *, size_t) {
  ++clipboard_writes;
  return clipboard_available;
}

extern "C" int plainroot_wayland_display_get_clipboard_text_v1(
    plainroot_wayland_display *, uint32_t, const char **text, size_t *length,
    char *, size_t) {
  *text = clipboard_contents.c_str();
  *length = clipboard_contents.size();
  return clipboard_available;
}

namespace {
uint32_t repeat_symbol = XKB_KEY_NoSymbol;
uint32_t repeat_modifiers = 0;
}
extern "C" int plainroot_wayland_window_resolve_key_repeat_v1(
    const plainroot_wayland_window *, uint32_t code, uint32_t *symbol, uint32_t *modifiers) {
  if (code != KEY_Q || repeat_symbol == XKB_KEY_NoSymbol) return 0;
  *symbol = repeat_symbol;
  *modifiers = repeat_modifiers;
  return 1;
}

extern "C" int plainroot_wayland_display_dispatch_with_fds_v1(
    plainroot_wayland_display *, plainroot_wayland_poll_fd_v1 *additional_fds,
    size_t additional_fd_count, int timeout_milliseconds, char *message,
    size_t message_size) {
  captured_dispatch_timeout = timeout_milliseconds;
  for (size_t index = 0; index < additional_fd_count; ++index)
    additional_fds[index].revents = 0U;
  if (message != nullptr && message_size > 0U) message[0] = '\0';
  return 1;
}

extern "C" int plainroot_wayland_display_next_event(
    plainroot_wayland_display *, plainroot_wayland_event_v1 *) {
  return 0;
}

namespace {

bool require(bool condition, const char* description) {
  if (condition) return true;
  std::cerr << "FAIL: " << description << '\n';
  return false;
}

struct CloseRequestState {
  bool accept = false;
  bool saw_request_flag = false;
  bool was_closed_during_callback = false;
  uint32_t calls = 0;
};

int close_requested(void* user_data, plainroot_toolkit_window* window) {
  auto& state = *static_cast<CloseRequestState*>(user_data);
  ++state.calls;
  state.saw_request_flag = window->close_request_received;
  state.was_closed_during_callback = window->closed;
  return state.accept ? 1 : 0;
}

plainroot_wayland_event_v1 close_event(uint64_t window_id) {
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED;
  event.window_id = window_id;
  return event;
}

bool test_close_request_veto_and_accept() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->id = 17U;
  window->dirty = true;
  CloseRequestState state{};
  window->close_requested = close_requested;
  window->user_data = &state;
  auto* const live_window = window.get();
  application.windows.push_back(std::move(window));

  std::array<char, 128> error{};
  const auto event = close_event(live_window->id);
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   state.calls == 1U && state.saw_request_flag &&
                   !state.was_closed_during_callback &&
                   !live_window->close_request_received &&
                   !live_window->closed && live_window->dirty &&
                   !live_window->close_deferred,
               "a close callback can veto while observing the pending request"))
    return false;

  state.accept = true;
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   state.calls == 2U && state.saw_request_flag &&
                   !state.was_closed_during_callback &&
                   !live_window->close_request_received &&
                   live_window->closed && !live_window->dirty &&
                   live_window->close_deferred,
               "an accepted close request closes the window after its callback"))
    return false;

  return require(plainroot::toolkit::process_event(
                     &application, event, error.data(), error.size()) ==
                     PLAINROOT_TOOLKIT_RESULT_OK && state.calls == 2U,
                 "subsequent events are ignored after the window closes");
}

struct ShortcutState {
  uint32_t calls = 0U;
  std::string action_id;
};

void shortcut_activated(void *user_data, plainroot_toolkit_application *,
                        plainroot_toolkit_window *, const char *action_id) {
  auto &state = *static_cast<ShortcutState *>(user_data);
  ++state.calls;
  state.action_id = action_id == nullptr ? "" : action_id;
}

bool test_alt_shortcut_wayland_event() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->id = 23U;
  ShortcutState state{};
  plainroot_toolkit_shortcut_v1 shortcut{};
  shortcut.struct_size = sizeof(shortcut);
  shortcut.action_id = "filechooser.accept-mnemonic";
  shortcut.description = "Select";
  shortcut.key = 's';
  shortcut.modifiers = PLAINROOT_TOOLKIT_SHORTCUT_ALT;
  shortcut.callback = shortcut_activated;
  shortcut.user_data = &state;
  if (!require(plainroot_toolkit_window_set_shortcuts_v1(
                   window.get(), &shortcut, 1U) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "registers an Alt+S accept mnemonic"))
    return false;
  auto *const live_window = window.get();
  application.windows.push_back(std::move(window));

  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_WAYLAND_EVENT_KEY;
  event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  event.window_id = live_window->id;
  event.code = KEY_S;
  event.keysym = 's';
  std::array<char, 128> error{};
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   state.calls == 0U,
               "does not activate the mnemonic without Alt"))
    return false;

  event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED;
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "releases the unmodified test key"))
    return false;

  event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  event.modifiers = PLAINROOT_WAYLAND_MODIFIER_ALT;
  return require(plainroot::toolkit::process_event(
                     &application, event, error.data(), error.size()) ==
                     PLAINROOT_TOOLKIT_RESULT_OK &&
                     state.calls == 1U &&
                     state.action_id == "filechooser.accept-mnemonic",
                 "dispatches a Wayland Alt+S event to the registered action");
}

bool test_widget_keys_follow_compositor_keymap() {
  plainroot_wayland_event_v1 event{};
  const auto mapped = [&](uint32_t physical, uint32_t symbol) {
    event.code = physical;
    event.keysym = symbol;
    return plainroot::toolkit::ui_key_from_wayland(event);
  };
  return require(mapped(KEY_ESC, XKB_KEY_Return) == PLAINROOT_UI_KEY_ENTER,
                 "the keymap can assign Enter to another physical key") &&
         require(mapped(KEY_A, XKB_KEY_Down) == PLAINROOT_UI_KEY_DOWN,
                 "a remapped arrow uses a widget key identifier") &&
         require(mapped(KEY_A, XKB_KEY_ISO_Left_Tab) == PLAINROOT_UI_KEY_TAB,
                 "remapped Shift+Tab uses the widget Tab key") &&
         require(mapped(KEY_ENTER, XKB_KEY_space) == PLAINROOT_UI_KEY_SPACE,
                 "mapped Space activates the focused widget") &&
         require(mapped(KEY_TAB, XKB_KEY_x) == PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + 'x',
                 "a keymap may put printable text on a navigation key") &&
         require(mapped(KEY_ESC, XKB_KEY_NoSymbol) == PLAINROOT_UI_KEY_ESCAPE,
                 "special physical keys provide a fallback without a keysym") &&
         require(mapped(KEY_A, XKB_KEY_F1) == PLAINROOT_UI_KEY_F1 &&
                     mapped(KEY_F1, XKB_KEY_F2) == PLAINROOT_UI_KEY_F2 &&
                     mapped(KEY_F12, XKB_KEY_NoSymbol) == PLAINROOT_UI_KEY_F12,
                 "function keys use widget identifiers and respect keymap remapping") &&
         require(mapped(KEY_A, XKB_KEY_Insert) == PLAINROOT_UI_KEY_INSERT &&
                     mapped(KEY_KP0, XKB_KEY_KP_Insert) == PLAINROOT_UI_KEY_INSERT &&
                     mapped(KEY_INSERT, XKB_KEY_NoSymbol) == PLAINROOT_UI_KEY_INSERT,
                 "Insert has a widget identifier for remapped and keypad keys");
}

bool test_live_key_repeat() {
  plainroot_toolkit_application app;
  app.key_repeat_rate = 25;
  std::unique_ptr<GMainContext, decltype(&g_main_context_unref)> context{
      g_main_context_new(), g_main_context_unref};
  app.main_context = context.get();
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &app;
  window->id = 18;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(window.get());
  auto *live = window.get();
  app.windows.push_back(std::move(window));
  auto press = [&](uint32_t code, uint32_t symbol, uint32_t flags) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_WAYLAND_EVENT_KEY;
    event.window_id = live->id;
    event.code = code;
    event.keysym = symbol;
    event.flags = flags;
    return plainroot::toolkit::process_event(&app, event, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK;
  };
  auto tick = [&] {
    live->key_repeat_deadline = std::chrono::steady_clock::now();
    return plainroot::toolkit::dispatch_events(&app, 0, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK;
  };
  const auto down = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  if (!press(KEY_Q, XKB_KEY_q, down | PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE) ||
      !require(live->key_repeat_active && inserted_text == "q", "repeatable press starts repeat") ||
      !press(KEY_LEFTSHIFT, XKB_KEY_Shift_L, down) ||
      !require(live->key_repeat_active && live->repeating_key.code == KEY_Q,
               "a nonrepeatable modifier leaves the held key's repeat active")) return false;
  repeat_symbol = XKB_KEY_Q;
  repeat_modifiers = PLAINROOT_WAYLAND_MODIFIER_SHIFT;
  if (!require(tick() && inserted_text == "Q", "repeats use the shifted symbol")) return false;
  repeat_symbol = XKB_KEY_a;
  repeat_modifiers = PLAINROOT_WAYLAND_MODIFIER_CONTROL;
  inserted_text.clear();
  if (!require(tick() && inserted_text.empty(), "current Control mask suppresses text")) return false;
  repeat_modifiers = 0;
  if (!require(tick() && inserted_text == "a", "repeat follows revised key mapping")) return false;
  repeat_symbol = XKB_KEY_NoSymbol;
  return require(tick() && !live->key_repeat_active, "focus or repeatability loss cancels the timer");
}

bool test_compose() {
  plainroot_toolkit_application app;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &app;
  window->id = 29;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(window.get());
  app.windows.push_back(std::move(window));
  plainroot_wayland_event_v1 key{};
  key.struct_size = sizeof(key);
  key.window_id = 29;
  key.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  key.type = PLAINROOT_WAYLAND_EVENT_KEY;
  auto press = [&](uint32_t code, uint32_t symbol) {
    key.code = code;
    key.keysym = symbol;
    char message[128]{};
    return plainroot::toolkit::process_event(&app, key, message, sizeof(message)) ==
           PLAINROOT_TOOLKIT_RESULT_OK;
  };
  inserted_text.clear();
  if (!require(press(KEY_APOSTROPHE, XKB_KEY_dead_acute) && inserted_text.empty() &&
               press(KEY_E, XKB_KEY_e) && inserted_text == "é",
               "dead acute and e commit one composed character")) return false;
  if (!press(KEY_APOSTROPHE, XKB_KEY_dead_acute)) return false;
  ++focused_field;
  plainroot::toolkit::sync_text_input(app.windows.front().get());
  return require(press(KEY_E, XKB_KEY_e) && inserted_text == "e",
                 "moving focus cancels the pending compose sequence");
}

bool test_virtual_selection_suppresses_partial_clipboard() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->id = 29U;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(
      static_cast<uintptr_t>(1));
  auto *const live_window = window.get();
  application.windows.push_back(std::move(window));

  injected_ui_handling = PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT;
  ui_event_dispatches = 0;
  clipboard_selection_reads = 0;
  clipboard_writes = 0;
  text_insertions = 0;
  std::array<char, 128> error{};
  for (const auto key : {KEY_C, KEY_X}) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_WAYLAND_EVENT_KEY;
    event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
    event.window_id = live_window->id;
    event.code = key;
    event.keysym = key == KEY_C ? 'c' : 'x';
    event.modifiers = PLAINROOT_WAYLAND_MODIFIER_CONTROL;
    if (!require(plainroot::toolkit::process_event(
                     &application, event, error.data(), error.size()) ==
                     PLAINROOT_TOOLKIT_RESULT_OK,
                 key == KEY_C ? "handles virtual-selection Copy"
                              : "handles virtual-selection Cut")) {
      injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
      return false;
    }
  }
  injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
  return require(ui_event_dispatches == 2 && clipboard_selection_reads == 0 &&
                     clipboard_writes == 0 && text_insertions == 0,
                 "does not copy or remove only the visible selection slice");
}

bool test_clipboard_transfer() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->id = 1;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(1);
  application.windows.push_back(std::move(window));

  const auto press = [&](uint32_t code, uint32_t keysym) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_WAYLAND_EVENT_KEY;
    event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
    event.window_id = 1;
    event.code = code;
    event.keysym = keysym;
    event.modifiers = PLAINROOT_WAYLAND_MODIFIER_CONTROL;
    return plainroot::toolkit::process_event(&application, event, nullptr, 0);
  };

  text_insertions = 0;
  injected_ui_handling = PLAINROOT_UI_EVENT_HANDLED;
  clipboard_contents.clear();
  if (!require(press(KEY_V, 'v') == PLAINROOT_TOOLKIT_RESULT_OK && text_insertions == 0,
               "an empty or non-text clipboard preserves the selection")) return false;
  clipboard_available = false;
  if (!require(press(KEY_V, 'v') == PLAINROOT_TOOLKIT_RESULT_OK &&
               press(KEY_X, 'x') == PLAINROOT_TOOLKIT_RESULT_OK && text_insertions == 0,
               "failed transfers leave the document untouched and dispatch running")) return false;
  clipboard_available = true;
  clipboard_contents = "new text";
  if (!require(press(KEY_V, 'v') == PLAINROOT_TOOLKIT_RESULT_OK &&
               text_insertions == 1 && inserted_text == clipboard_contents,
               "paste succeeds on the next transfer")) return false;
  const auto result = press(KEY_X, 'x');
  injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
  return require(result == PLAINROOT_TOOLKIT_RESULT_OK && text_insertions == 2 &&
                 inserted_text.empty(), "successful cut removes the selection");
}

bool test_ready_callback_creates_windows() {
  plainroot_toolkit_application application;
  for (int i = 0; i < 2; ++i) {
    auto window = std::make_unique<plainroot_toolkit_window>();
    window->application = &application;
    window->renderer_completion.emplace().initialization_completed = true;
    application.windows.push_back(std::move(window));
  }
  auto *second = application.windows.back().get();
  application.windows.front()->ready_callback = [](void *, plainroot_toolkit_window *window) {
    window->application->windows.push_back(std::make_unique<plainroot_toolkit_window>());
  };
  return require(plainroot::toolkit::dispatch_renderer_completions(&application, nullptr, 0) ==
                     PLAINROOT_TOOLKIT_RESULT_OK && application.windows.size() == 3 &&
                     second->renderer_ready, "creating a window in a ready callback preserves pending completions");
}

bool test_deferred_ui_handling_skips_stale_refresh() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->id = 30U;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(
      static_cast<uintptr_t>(1));
  auto *const live_window = window.get();
  application.windows.push_back(std::move(window));

  std::array<char, 128> error{};
  ui_event_dispatches = 0;
  ui_refresh_requests = 0;
  injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED_NO_REDRAW;
  plainroot_wayland_event_v1 pointer_event{};
  pointer_event.struct_size = sizeof(pointer_event);
  pointer_event.type = PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON;
  pointer_event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  pointer_event.window_id = live_window->id;
  pointer_event.code = BTN_LEFT;
  pointer_event.x = 12.0F;
  pointer_event.y = 18.0F;
  if (!require(plainroot::toolkit::process_event(
                   &application, pointer_event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   ui_event_dispatches == 1 && ui_refresh_requests == 0,
               "pass-through pointer input can defer its immediate refresh")) {
    injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
    return false;
  }

  injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED_NO_REDRAW;
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_WAYLAND_EVENT_KEY;
  event.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  event.window_id = live_window->id;
  event.code = KEY_RIGHT;
  event.keysym = 0xff53;
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   ui_event_dispatches == 2 && ui_refresh_requests == 0,
               "pass-through key input can defer its immediate refresh")) {
    injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
    return false;
  }

  injected_ui_handling =
      PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW;
  if (!require(plainroot::toolkit::process_event(
                   &application, event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   ui_event_dispatches == 3 && ui_refresh_requests == 0,
               "defers a frame until asynchronous UI state is ready")) {
    injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
    return false;
  }

  injected_ui_handling = PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT;
  event.code = KEY_LEFT;
  event.keysym = 0xff51;
  const bool normal_handled_refreshes =
      plainroot::toolkit::process_event(
          &application, event, error.data(), error.size()) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      ui_event_dispatches == 4 && ui_refresh_requests == 1;
  injected_ui_handling = PLAINROOT_UI_EVENT_UNHANDLED;
  return require(normal_handled_refreshes,
                 "ordinary handled input keeps its immediate refresh");
}

bool test_snackbar_deadline_limits_event_wait() {
  plainroot_toolkit_application application;
  application.owner_thread = std::this_thread::get_id();
  application.main_context = g_main_context_new();
  int display_sentinel = 0;
  application.display = reinterpret_cast<plainroot_wayland_display *>(
      &display_sentinel);
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->application = &application;
  window->snackbar_deadline_active = true;
  window->snackbar_expires_at = std::chrono::steady_clock::now() +
      std::chrono::milliseconds(500);
  application.windows.push_back(std::move(window));

  std::array<char, 128> error{};
  captured_dispatch_timeout = -2;
  const auto result = plainroot::toolkit::dispatch_events(
      &application, -1, error.data(), error.size());
  const bool deadline_limits_wait = result == PLAINROOT_TOOLKIT_RESULT_OK &&
      captured_dispatch_timeout > 0 && captured_dispatch_timeout <= 500;
  g_main_context_unref(application.main_context);
  return require(deadline_limits_wait,
                 "event dispatch sleeps only until the snackbar deadline");
}

bool test_deferred_reconcile_wakes_idle_loop() {
  plainroot_toolkit_application application;
  application.owner_thread = std::this_thread::get_id();
  application.main_context = g_main_context_new();
  int sentinel = 0;
  application.display = reinterpret_cast<plainroot_wayland_display *>(&sentinel);
  auto &window = application.windows.emplace_back(
      std::make_unique<plainroot_toolkit_window>());
  window->application = &application;
  window->configured = true;
  window->dirty = true;
  const auto poll = [&](int timeout) {
    return plainroot::toolkit::dispatch_events(&application, timeout, nullptr, 0) ==
           PLAINROOT_TOOLKIT_RESULT_OK;
  };
  window->render_retry_at = std::chrono::steady_clock::now() +
                            std::chrono::milliseconds(8);
  const bool scheduled = poll(-1) && captured_dispatch_timeout >= 0 &&
                         captured_dispatch_timeout <= 8;
  window->render_retry_at = std::chrono::steady_clock::now();
  const bool due = poll(-1) && captured_dispatch_timeout == 0;
  window->suspended = true;
  const bool suspended = poll(-1) && captured_dispatch_timeout == -1;
  window->suspended = false;
  window->render_retry_at.reset();
  const bool idle = poll(-1) && captured_dispatch_timeout == -1;
  g_main_context_unref(application.main_context);
  return require(scheduled && due && suspended && idle,
                 "deferred GPU reconciliation wakes a drawable window until retried");
}

bool test_unavailable_frame_retry_backs_off_until_compositor_progress() {
  using namespace std::chrono_literals;
  plainroot_toolkit_application application;
  auto &window = application.windows.emplace_back(
      std::make_unique<plainroot_toolkit_window>());
  window->id = 1;
  window->generation = 2;
  const auto complete_unavailable = [&](uint64_t generation, uint64_t ready_sequence) {
    auto &completion = window->renderer_completion.emplace();
    completion.target_generation = generation;
    completion.frame_ready_sequence = ready_sequence;
    completion.command_revision = window->command_revision;
    completion.frame_flags = PLAINROOT_GFX_VULKAN_FRAME_RESULT_RETRY_REQUIRED |
                             PLAINROOT_GFX_VULKAN_FRAME_RESULT_TEMPORARILY_UNAVAILABLE;
    window->dirty = false;
    return plainroot::toolkit::dispatch_renderer_completions(&application, nullptr, 0) ==
           PLAINROOT_TOOLKIT_RESULT_OK;
  };
  for (const auto delay : {2ms, 4ms, 8ms, 16ms, 32ms, 64ms, 128ms, 256ms,
                           512ms, 1000ms, 1000ms}) {
    const auto before = std::chrono::steady_clock::now();
    if (!require(complete_unavailable(2, 0) && window->dirty &&
                     window->unavailable_frame_retry_delay == delay &&
                     window->render_retry_at && *window->render_retry_at >= before + delay,
                 "unavailable frames retain content and use capped backoff"))
      return false;
  }

  plainroot_wayland_event_v1 event{};
  event.type = PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY;
  event.window_id = window->id;
  if (!require(plainroot::toolkit::process_event(&application, event, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_RESULT_OK && window->frame_ready_sequence == 1 &&
                   !window->render_retry_at && window->dirty,
               "a compositor callback makes a pending retry drawable immediately"))
    return false;
  if (!require(complete_unavailable(2, 0) && !window->render_retry_at,
               "a completion queued before compositor progress cannot defer the retry"))
    return false;
  if (!require(complete_unavailable(2, 1) && window->unavailable_frame_retry_delay == 2ms,
               "backoff restarts at its initial delay after compositor progress"))
    return false;
  return require(complete_unavailable(1, 1) && !window->render_retry_at &&
                     window->renderer_reconcile_pending,
                 "an obsolete target's completion cannot defer its replacement");
}

bool test_output_events_invalidate_snapshot() {
  plainroot_toolkit_application application;
  plainroot_wayland_event_v1 event{};
  for (const auto type : {PLAINROOT_WAYLAND_EVENT_OUTPUT_ADDED,
                          PLAINROOT_WAYLAND_EVENT_OUTPUT_CHANGED,
                          PLAINROOT_WAYLAND_EVENT_OUTPUT_REMOVED}) {
    event.type = type;
    application.outputs_changed = false;
    if (!require(
            plainroot::toolkit::process_event(&application, event, nullptr, 0) ==
                    PLAINROOT_TOOLKIT_RESULT_OK &&
                application.outputs_changed,
            "a display event invalidates outputs even with no windows"))
      return false;
  }
  return true;
}

bool test_keyboard_focus_observer() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->id = 1;
  window->application = &application;
  window->ui_context = reinterpret_cast<plainroot_ui_context *>(window.get());
  struct Observed {
    uint32_t notifications = 0;
    uint32_t events_before_loss = 0;
    bool state_matches = true;
  } observed;
  window->keyboard_focus_user_data = &observed;
  window->keyboard_focus_callback = [](void *data, plainroot_toolkit_window *source,
                                       uint32_t focused) {
    auto &observed = *static_cast<Observed *>(data);
    ++observed.notifications;
    observed.state_matches = observed.state_matches && source->keyboard_focused == (focused != 0);
    if (focused == 0) observed.events_before_loss = ui_event_dispatches;
  };
  application.windows.push_back(std::move(window));

  plainroot_wayland_event_v1 event{};
  event.window_id = 1;
  event.type = PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN;
  const auto before = ui_event_dispatches;
  if (plainroot::toolkit::process_event(&application, event, nullptr, 0) !=
      PLAINROOT_TOOLKIT_RESULT_OK) return false;
  event.type = PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT;
  if (plainroot::toolkit::process_event(&application, event, nullptr, 0) !=
      PLAINROOT_TOOLKIT_RESULT_OK) return false;
  return require(observed.notifications == 2 && observed.state_matches &&
                 observed.events_before_loss == before + 1,
                 "focus observer sees updated window state and the UI focus reset");
}

bool test_window_gestures() {
  plainroot_toolkit_application app;
  for (uint64_t id : {1, 2}) {
    auto window = std::make_unique<plainroot_toolkit_window>();
    window->id = id;
    window->application = &app;
    app.windows.push_back(std::move(window));
  }
  struct Observed {
    std::vector<plainroot_toolkit_pointer_gesture_v1> gestures;
    uint64_t window_id = 0;
  } first, replacement, second;
  const auto callback = [](void *data, plainroot_toolkit_window *window,
                           const plainroot_toolkit_pointer_gesture_v1 *gesture) {
    auto &seen = *static_cast<Observed *>(data);
    seen.window_id = window->id;
    seen.gestures.push_back(*gesture);
  };
  auto *one = app.windows.front().get();
  auto *two = app.windows.back().get();
  auto watch = [&](plainroot_toolkit_window *window, Observed &seen) {
    return plainroot_toolkit_window_set_pointer_gesture_callback_v1(window, callback, &seen) ==
        PLAINROOT_TOOLKIT_RESULT_OK;
  };
  if (!watch(one, first) || !watch(two, second)) return false;
  plainroot_wayland_event_v1 event{};
  event.window_id = one->id;
  event.type = PLAINROOT_WAYLAND_EVENT_POINTER_PINCH;
  event.gesture_fingers = 2;
  event.time_milliseconds = 104;
  event.scale = 1;
  const auto dispatch = [&](uint32_t phase) {
    event.gesture_phase = phase;
    return plainroot::toolkit::process_event(&app, event, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK;
  };
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN)) return false;
  event.delta_x = 4.25f;
  event.delta_y = -2;
  event.scale = 1.5f;
  event.gesture_rotation_degrees = -11.5f;
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE) || !dispatch(PLAINROOT_WAYLAND_GESTURE_CANCEL) ||
      !require(first.window_id == one->id && first.gestures.size() == 3 && second.gestures.empty(),
               "pinch remains on its originating window")) return false;
  const auto &update = first.gestures[1];
  if (!require(first.gestures.front().phase == PLAINROOT_TOOLKIT_GESTURE_BEGIN &&
               update.kind == PLAINROOT_TOOLKIT_GESTURE_PINCH && update.phase == PLAINROOT_TOOLKIT_GESTURE_UPDATE &&
               update.fingers == 2 && update.time_milliseconds == 104 && update.delta_x == 4.25f &&
               update.delta_y == -2 && update.scale == 1.5f && update.rotation_degrees == -11.5f &&
               first.gestures.back().phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL,
               "gesture callback exposes pinch motion and cancellation")) return false;

  event.type = PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE;
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN) || !watch(one, replacement) ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE) || !dispatch(PLAINROOT_WAYLAND_GESTURE_END) ||
      !require(replacement.gestures.empty() && first.gestures.size() == 4,
               "replacement observer waits until the next gesture begins")) return false;
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN) || !dispatch(PLAINROOT_WAYLAND_GESTURE_END) ||
      !require(replacement.gestures.size() == 2 && replacement.gestures.back().phase == PLAINROOT_TOOLKIT_GESTURE_END &&
               replacement.gestures.back().kind == PLAINROOT_TOOLKIT_GESTURE_SWIPE, "swipe reaches replacement"))
    return false;
  const auto before = replacement.gestures.size();
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN)) return false;
  plainroot::toolkit::attach_modal_dialog(one, two);
  if (!require(replacement.gestures.size() == before + 2 &&
               replacement.gestures.back().phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL,
               "taking parent input cancels its active pinch immediately") ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE) ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_END) ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN)) return false;
  plainroot::toolkit::detach_modal_dialog(two);
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_END) ||
      !require(replacement.gestures.size() == before + 2,
               "a pinch that began under the dialog stays suppressed") ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN) ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_END) ||
      !require(replacement.gestures.size() == before + 4,
               "the parent receives the next full gesture")) return false;
  event.window_id = two->id;
  if (!dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN) ||
      plainroot_toolkit_window_set_pointer_gesture_callback_v1(two, nullptr, nullptr) != PLAINROOT_TOOLKIT_RESULT_OK ||
      !dispatch(PLAINROOT_WAYLAND_GESTURE_CANCEL)) return false;
  two->closed = true;
  return require(second.window_id == two->id && second.gestures.size() == 1 && !watch(two, second),
                 "cleared observers stay silent and closed windows reject registration");
}

bool test_local_dialog_events() {
  plainroot_toolkit_application app;
  const auto add_window = [&](uint32_t id) {
    auto window = std::make_unique<plainroot_toolkit_window>();
    window->application = &app;
    window->id = id;
    auto *live = window.get();
    app.windows.push_back(std::move(window));
    return live;
  };
  auto *parent = add_window(1), *dialog = add_window(2), *other = add_window(3);
  plainroot::toolkit::attach_modal_dialog(parent, dialog);
  plainroot_wayland_event_v1 pointer{};
  pointer.type = PLAINROOT_WAYLAND_EVENT_POINTER_ENTER;
  pointer.x = 12;
  for (auto *window : {parent, dialog, other}) {
    pointer.window_id = window->id;
    if (plainroot::toolkit::process_event(&app, pointer, nullptr, 0) != PLAINROOT_TOOLKIT_RESULT_OK)
      return false;
  }
  if (!require(parent->pointer_x == 0 && dialog->pointer_x == 12 && other->pointer_x == 12,
               "only the parent is blocked while the dialog is open")) return false;

  auto *nested = add_window(4);
  plainroot::toolkit::attach_modal_dialog(dialog, nested);
  CloseRequestState state;
  nested->user_data = &state;
  nested->close_requested = close_requested;
  plainroot_wayland_event_v1 key{};
  key.type = PLAINROOT_WAYLAND_EVENT_KEY;
  key.code = KEY_ESC;
  key.keysym = XKB_KEY_Escape;
  key.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  key.window_id = dialog->id;
  plainroot::toolkit::process_event(&app, key, nullptr, 0);
  if (!require(!dialog->closed, "nested dialog blocks its parent's Escape")) return false;
  key.window_id = nested->id;
  plainroot::toolkit::process_event(&app, key, nullptr, 0);
  if (!require(state.calls == 1 && state.saw_request_flag && !nested->closed,
               "unhandled Escape offers the deepest dialog a close veto")) return false;
  key.flags = PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED;
  plainroot::toolkit::process_event(&app, key, nullptr, 0);
  state.accept = true;
  key.flags = PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED;
  plainroot::toolkit::process_event(&app, key, nullptr, 0);
  return require(state.calls == 2 && nested->closed && nested->close_deferred &&
                 !dialog->closed && !parent->closed, "accepting Escape closes only the deepest dialog");
}

bool test_local_dialog_focus() {
  FcPattern *query = FcNameParse(reinterpret_cast<const FcChar8 *>("sans-serif"));
  FcConfigSubstitute(nullptr, query, FcMatchPattern);
  FcDefaultSubstitute(query);
  FcResult match_result;
  FcPattern *match = FcFontMatch(nullptr, query, &match_result);
  FcPatternDestroy(query);
  FcChar8 *filename = nullptr;
  if (!match || FcPatternGetString(match, FC_FILE, 0, &filename) != FcResultMatch) return false;
  std::ifstream input(reinterpret_cast<const char *>(filename), std::ios::binary);
  FcPatternDestroy(match);
  std::vector<char> font{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  using Context = std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>;
  Context first(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  Context second(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  if (!first || !second) return false;
  auto *opener = plainroot_ui_button_create_v1(first.get(), "Open", 4, 0, nullptr, nullptr);
  auto *accept = plainroot_ui_button_create_v1(second.get(), "OK", 2, 0, nullptr, nullptr);
  auto *parent_root = plainroot_ui_box_create_v1(first.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto *dialog_root = plainroot_ui_box_create_v1(second.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!opener || !accept || !parent_root || !dialog_root ||
      plainroot_ui_widget_add_child_v1(parent_root, opener) ||
      plainroot_ui_widget_add_child_v1(dialog_root, accept) ||
      plainroot_ui_context_set_root_v1(first.get(), parent_root) ||
      plainroot_ui_context_set_root_v1(second.get(), dialog_root)) return false;
  using namespace plainroot::toolkit;
  plainroot_toolkit_application app;
  plainroot_toolkit_window parent, dialog;
  parent.application = dialog.application = &app;
  parent.ui_context = first.get();
  dialog.ui_context = second.get();
  if (!model::try_focus_subtree(opener, false)) return false;
  attach_modal_dialog(&parent, &dialog);
  initialize_dialog_focus(&dialog);
  if (!require(!model::focused_widget_in_subtree(opener) && model::focused_widget_in_subtree(accept) == accept,
               "modal focus moves from the invoker to a dialog control")) return false;
  detach_modal_dialog(&dialog);
  if (!require(model::focused_widget_in_subtree(opener) == opener,
               "closing a modal restores the invoker")) return false;
  attach_modal_dialog(&parent, &dialog);
  auto *replacement = plainroot_ui_button_create_v1(first.get(), "New", 3, 0, nullptr, nullptr);
  if (!replacement || plainroot_ui_widget_add_child_v1(parent_root, replacement) ||
      plainroot_ui_widget_destroy_subtree_v1(opener)) return false;
  detach_modal_dialog(&dialog);
  return require(!model::focused_widget_in_subtree(replacement),
                 "removing the invoker while the dialog is open leaves its replacement unfocused");
}

bool test_axis_context_and_middle_dispatch() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  auto *live = window.get();
  live->application = &application;
  live->id = 31;
  live->ui_context = reinterpret_cast<plainroot_ui_context *>(live);
  application.windows.push_back(std::move(window));
  tracking_middle = true;
  middle_owned = false;
  middle_events.clear();
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.window_id = live->id;
  event.x = 12;
  event.y = 18;
  const auto send = [&](uint32_t type, uint32_t code = 0, uint32_t flags = 0) {
    event.type = type;
    event.code = code;
    event.flags = flags;
    return plainroot::toolkit::process_event(&application, event, nullptr, 0) ==
        PLAINROOT_TOOLKIT_RESULT_OK;
  };
  event.modifiers = PLAINROOT_WAYLAND_MODIFIER_CONTROL;
  event.delta_y = -4.5F;
  const bool sent = send(PLAINROOT_WAYLAND_EVENT_POINTER_ENTER) &&
      send(PLAINROOT_WAYLAND_EVENT_POINTER_AXIS) &&
      send(PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON, BTN_MIDDLE, PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) &&
      send(PLAINROOT_WAYLAND_EVENT_POINTER_MOTION) &&
      send(PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE) &&
      send(PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON, BTN_MIDDLE, PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED);
  tracking_middle = false;
  return require(sent && captured_axis.modifiers == PLAINROOT_UI_MODIFIER_CONTROL &&
                 captured_axis.x == 12 && captured_axis.y == 18 && captured_axis.delta_y == -4.5F,
                 "Toolkit forwards the effective modifier and surface position") &&
         require(middle_events == std::vector<uint32_t>{PLAINROOT_UI_MIDDLE_BEGIN,
             PLAINROOT_UI_MIDDLE_UPDATE, PLAINROOT_UI_MIDDLE_CANCEL},
             "Toolkit sends middle phases and cancels on pointer loss");
}

bool test_first_frame_observer() {
  plainroot_toolkit_application application;
  auto window = std::make_unique<plainroot_toolkit_window>();
  window->id = 1;
  window->application = &application;
  auto* live = window.get();
  unsigned calls = 0;
  const auto observe = [&] {
    live->first_frame_user_data = &calls;
    live->first_frame_callback = [](void* data, plainroot_toolkit_window*) {
      ++*static_cast<unsigned*>(data);
    };
  };
  unsigned frames = 0;
  live->frame_ready_user_data = &frames;
  live->frame_ready_callback = [](void* data, plainroot_toolkit_window*) {
    ++*static_cast<unsigned*>(data);
  };
  observe();
  application.windows.push_back(std::move(window));

  plainroot_wayland_event_v1 event{};
  event.window_id = live->id;
  event.type = PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY;
  const auto compositor_frame = [&] {
    return plainroot::toolkit::process_event(&application, event, nullptr, 0) ==
           PLAINROOT_TOOLKIT_RESULT_OK;
  };
  if (!compositor_frame() || !require(calls == 0, "an early frame callback waits for a present"))
    return false;
  live->has_presented_frame = true;
  plainroot::toolkit::notify_first_frame(live);
  if (!compositor_frame() || !require(calls == 1, "the observer runs once after both events"))
    return false;

  observe();
  live->frame_pending = true;
  plainroot::toolkit::notify_first_frame(live);
  if (!require(calls == 1, "a completed present waits for the compositor"))
    return false;
  return compositor_frame() && require(calls == 2, "the compositor releases the pending observer") &&
         require(frames == 3, "animation observers receive each compositor frame opportunity");
}

}  // namespace

int main() {
  if (!test_local_dialog_events() || !test_local_dialog_focus() || !test_live_key_repeat() || !test_compose() || !test_close_request_veto_and_accept() ||
      !test_widget_keys_follow_compositor_keymap() ||
      !test_alt_shortcut_wayland_event() ||
      !test_virtual_selection_suppresses_partial_clipboard() ||
      !test_clipboard_transfer() ||
      !test_ready_callback_creates_windows() ||
      !test_deferred_ui_handling_skips_stale_refresh() ||
      !test_output_events_invalidate_snapshot() ||
      !test_keyboard_focus_observer() || !test_axis_context_and_middle_dispatch() ||
      !test_first_frame_observer() || !test_window_gestures() ||
      !test_deferred_reconcile_wakes_idle_loop() ||
      !test_unavailable_frame_retry_backs_off_until_compositor_progress() ||
      !test_snackbar_deadline_limits_event_wait())
    return 1;
  std::cout << "Toolkit window event and shortcut tests passed\n";
  return 0;
}

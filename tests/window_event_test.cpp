#include "internal.hpp"

#include <array>
#include <cstdio>
#include <iostream>
#include <memory>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace plainroot::toolkit {

bool on_owner_thread(const plainroot_toolkit_application*) { return true; }

void set_error(char* buffer, size_t size, const char* message) {
  if (buffer == nullptr || size == 0) return;
  std::snprintf(buffer, size, "%s", message == nullptr ? "" : message);
}

void dispatch_settings(plainroot_toolkit_application*) {}

plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 initialize_window_renderer(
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

bool invoke_shortcut(plainroot_toolkit_application*, plainroot_toolkit_window*,
                     uint32_t, uint32_t, bool, uint32_t) {
  return false;
}

}  // namespace plainroot::toolkit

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

}  // namespace

int main() {
  if (!test_close_request_veto_and_accept()) return 1;
  std::cout << "Toolkit window event tests passed\n";
  return 0;
}

#include "internal.hpp"

#include <chrono>
#include <cstdio>
#include <thread>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {
uint32_t refresh_calls = 0;
} // namespace

namespace plainroot::toolkit {

bool on_owner_thread(const plainroot_toolkit_application *application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}

plainroot_toolkit_result_v1
request_window_ui_refresh(plainroot_toolkit_window *, char *, size_t) {
  ++refresh_calls;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace plainroot::toolkit

namespace {

bool check(bool condition, const char *message) {
  if (condition)
    return true;
  std::fprintf(stderr, "FAIL: %s\n", message);
  return false;
}

} // namespace

int main() {
  bool passed = true;
  plainroot_toolkit_application application;
  application.owner_thread = std::this_thread::get_id();
  plainroot_toolkit_window window;
  window.application = &application;
  window.configured = true;
  window.dirty = false;

  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      nullptr, 1U) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
                  "rejects a null window");
  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      &window, 2U) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
                  "rejects non-boolean activity values");
  passed &= check(!window.external_animation_active,
                  "invalid activity leaves the state unchanged");

  const auto before = std::chrono::steady_clock::now();
  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      &window, 1U) == PLAINROOT_TOOLKIT_RESULT_OK,
                  "enables an application animation");
  const auto after = std::chrono::steady_clock::now();
  passed &= check(window.external_animation_active,
                  "records active animation state on the window");
  passed &=
      check(window.dirty, "requests an initial frame after enabling animation");
  passed &= check(window.external_animation_deadline >= before &&
                      window.external_animation_deadline <=
                          after + std::chrono::milliseconds(16),
                  "schedules a bounded frame deadline");
  passed &= check(refresh_calls == 1,
                  "refreshes the UI immediately when animation starts");
  const auto initial_deadline = window.external_animation_deadline;

  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      &window, 1U) == PLAINROOT_TOOLKIT_RESULT_OK,
                  "repeated enable is idempotent");
  passed &= check(refresh_calls == 1 &&
                      window.external_animation_deadline == initial_deadline,
                  "repeated enable does not restart the animation deadline");

  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      &window, 0U) == PLAINROOT_TOOLKIT_RESULT_OK,
                  "disables an application animation");
  passed &=
      check(!window.external_animation_active, "clears active animation state");
  passed &= check(refresh_calls == 1,
                  "disabling animation does not schedule another frame");

  window.closed = true;
  passed &= check(plainroot_toolkit_window_set_animation_active_v1(
                      &window, 1U) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
                  "rejects a closed window");

  if (!passed)
    return 1;
  std::puts("Toolkit external animation scheduling tests passed");
  return 0;
}

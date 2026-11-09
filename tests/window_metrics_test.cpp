#include "internal.hpp"

#include <cmath>
#include <cstdio>
#include <thread>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {

bool require(bool condition, const char* message) {
  if (condition) return true;
  std::fprintf(stderr, "FAIL: %s\n", message);
  return false;
}

bool check_bounds(plainroot_toolkit_window* window, uint32_t width,
                  uint32_t height, float expected_x, float expected_width,
                  const char* message) {
  window->width = width;
  window->height = height;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  if (plainroot_toolkit_window_get_content_bounds_v1(window, &bounds) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    return require(false, message);
  return require(std::abs(bounds.x - expected_x) < 0.01F &&
                     std::abs(bounds.y) < 0.01F &&
                     std::abs(bounds.width - expected_width) < 0.01F &&
                     std::abs(bounds.height - static_cast<float>(height)) <
                         0.01F,
                 message);
}

}  // namespace

int main() {
  plainroot_toolkit_application application;
  application.owner_thread = std::this_thread::get_id();
  plainroot_toolkit_window window;
  window.application = &application;
  window.content_max_width = 1200.0F;

  plainroot_ui_rect_v1 invalid_bounds{};
  invalid_bounds.struct_size = sizeof(invalid_bounds);
  if (!require(plainroot_toolkit_window_get_content_bounds_v1(
                   nullptr, &invalid_bounds) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_window_get_content_bounds_v1(
                       &window, nullptr) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects a missing window or bounds output"))
    return 1;

  if (!check_bounds(&window, 320U, 568U, 0.0F, 320.0F,
                    "narrow phone content fills its available width") ||
      !check_bounds(&window, 390U, 844U, 0.0F, 390.0F,
                    "phone content fills its available width") ||
      !check_bounds(&window, 390U, 390U, 0.0F, 390.0F,
                    "short phone content fills its available width") ||
      !check_bounds(&window, 768U, 1024U, 0.0F, 768.0F,
                    "tablet content fills its available width") ||
      !check_bounds(&window, 844U, 390U, 0.0F, 844.0F,
                    "phone landscape content fills its available width") ||
      !check_bounds(&window, 1024U, 768U, 0.0F, 1024.0F,
                    "tablet landscape content fills its available width") ||
      !check_bounds(&window, 1366U, 768U, 83.0F, 1200.0F,
                    "laptop content is centered within the readable-width cap") ||
      !check_bounds(&window, 1600U, 900U, 200.0F, 1200.0F,
                    "larger windows retain the same readable content width"))
    return 1;

  window.content_max_width = 0.0F;
  if (!check_bounds(&window, 1366U, 768U, 0.0F, 1366.0F,
                    "zero maximum width preserves full-window content"))
    return 1;

  std::puts("Toolkit content bounds tests passed");
  return 0;
}

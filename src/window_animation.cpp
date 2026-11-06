#include "internal.hpp"

#include <array>
#include <chrono>

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_animation_active_v1(
    plainroot_toolkit_window *window, uint32_t active) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      active > 1U || !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const bool enabled = active != 0U;
  if (window->external_animation_active == enabled)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  window->external_animation_active = enabled;
  if (!enabled)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  window->external_animation_deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(16);
  if (!window->configured)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  window->dirty = true;
  std::array<char, 512> error{};
  return plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                                       error.size());
}

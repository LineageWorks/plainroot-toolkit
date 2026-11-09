#include "internal.hpp"

#include <array>

namespace plainroot::toolkit {

plainroot_toolkit_result_v1 expire_window_snackbar_if_due(
    plainroot_toolkit_window *window,
    std::chrono::steady_clock::time_point now, bool *expired,
    char *error_buffer, size_t error_buffer_size) {
  if (window == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (expired != nullptr) *expired = false;
  if (!window->snackbar_deadline_active || now < window->snackbar_expires_at)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  window->snackbar_deadline_active = false;
  if (plainroot_ui_context_dismiss_current_snackbar_v1(window->ui_context) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error_buffer, error_buffer_size,
              "unable to expire the window snackbar");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (expired != nullptr) *expired = true;
  if (!window->configured) return PLAINROOT_TOOLKIT_RESULT_OK;
  return refresh_window_ui(window, error_buffer, error_buffer_size);
}

}  // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_snackbar_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *snackbar,
    uint32_t duration_ms) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      (duration_ms != 0U && (duration_ms < 1000U || duration_ms > 60000U)))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  if (plainroot_ui_context_show_snackbar_v1(window->ui_context, snackbar) !=
      PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  window->snackbar_deadline_active = duration_ms != 0U;
  if (window->snackbar_deadline_active)
    window->snackbar_expires_at =
        std::chrono::steady_clock::now() +
        std::chrono::milliseconds(duration_ms);
  if (!window->configured)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  std::array<char, 256> error{};
  return plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                               error.size());
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_snackbar_v1(
    plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  window->snackbar_deadline_active = false;
  if (plainroot_ui_context_dismiss_current_snackbar_v1(window->ui_context) !=
      PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (!window->configured)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  std::array<char, 256> error{};
  return plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                               error.size());
}

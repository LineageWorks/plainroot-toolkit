#include "internal.hpp"

#include <array>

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

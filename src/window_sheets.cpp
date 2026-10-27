#include "internal.hpp"

#include <array>
#include <cmath>
#include <new>

namespace {

void sheet_dismissed(void *user_data, uint32_t reason) {
  auto *sheet = static_cast<plainroot_toolkit_sheet_state *>(user_data);
  if (sheet == nullptr || sheet->window == nullptr) return;
  auto *window = sheet->window;
  auto callback = sheet->dismissed;
  void *const callback_data = sheet->user_data;
  const bool notify = sheet->notify_dismissed;
  if (window->active_sheet.get() == sheet) window->active_sheet.reset();
  if (notify && callback != nullptr)
    callback(callback_data, window,
             static_cast<plainroot_toolkit_sheet_dismiss_reason_v1>(reason));
}

plainroot_toolkit_result_v1 show_sheet(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options, uint32_t edge,
    uint32_t dismiss_on_drag) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr || content == nullptr || options == nullptr ||
      options->struct_size < sizeof(*options) ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      (options->dismiss_on_escape != 0U && options->dismiss_on_escape != 1U) ||
      (options->dismiss_on_backdrop != 0U &&
       options->dismiss_on_backdrop != 1U) ||
      !std::isfinite(options->width) || !std::isfinite(options->height) ||
      options->width < 0.0F || options->height < 0.0F ||
      options->width > 1.0e7F || options->height > 1.0e7F)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto sheet = std::make_unique<plainroot_toolkit_sheet_state>();
    sheet->window = window;
    sheet->dismissed = options->dismissed;
    sheet->user_data = options->user_data;
    auto *const sheet_state = sheet.get();

    plainroot_ui_modal_options_v1 modal{};
    modal.struct_size = sizeof(modal);
    modal.dismiss_on_escape = options->dismiss_on_escape;
    modal.dismiss_on_backdrop = options->dismiss_on_backdrop;
    modal.width = options->width;
    modal.height = options->height;
    const auto ui_result = dismiss_on_drag != 0U
        ? plainroot_ui_context_show_sheet_v2(
              window->ui_context, content, edge, &modal, dismiss_on_drag,
              sheet_dismissed, sheet_state)
        : plainroot_ui_context_show_sheet_v1(
              window->ui_context, content, edge, &modal, sheet_dismissed,
              sheet_state);
    if (ui_result != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    window->active_sheet = std::move(sheet);
    if (!window->configured) return PLAINROOT_TOOLKIT_RESULT_OK;
    std::array<char, 256> error{};
    const auto result = plainroot::toolkit::request_window_ui_refresh(
        window, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      plainroot::toolkit::dismiss_active_sheet(window, false);
      (void)plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                                  error.size());
    }
    return result;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

}  // namespace

namespace plainroot::toolkit {

void dismiss_active_sheet(plainroot_toolkit_window *window, bool notify) {
  if (window == nullptr || window->active_sheet == nullptr) return;
  auto *const sheet = window->active_sheet.get();
  sheet->notify_dismissed = notify;
  if (window->ui_context != nullptr)
    (void)plainroot_ui_context_dismiss_modal_immediately_v1(
        window->ui_context);
  if (window->active_sheet.get() == sheet) window->active_sheet.reset();
}

}  // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_bottom_sheet_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options) {
  return show_sheet(window, content, options, PLAINROOT_UI_SHEET_BOTTOM, 0U);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_side_sheet_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options) {
  return show_sheet(window, content, options, PLAINROOT_UI_SHEET_END, 0U);
}

namespace {
plainroot_toolkit_result_v1 show_sheet_v2(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v2 *options, uint32_t edge) {
  if (options == nullptr || options->struct_size < sizeof(*options) ||
      options->base.struct_size < sizeof(options->base) ||
      options->dismiss_on_drag > 1U)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return show_sheet(window, content, &options->base, edge,
                    options->dismiss_on_drag);
}
}  // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_bottom_sheet_v2(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v2 *options) {
  return show_sheet_v2(window, content, options, PLAINROOT_UI_SHEET_BOTTOM);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_side_sheet_v2(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v2 *options) {
  return show_sheet_v2(window, content, options, PLAINROOT_UI_SHEET_END);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_sheet_v1(
    plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr || window->active_sheet == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (plainroot_ui_context_dismiss_modal_v1(window->ui_context) !=
      PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (!window->configured) return PLAINROOT_TOOLKIT_RESULT_OK;
  std::array<char, 256> error{};
  return plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                               error.size());
}

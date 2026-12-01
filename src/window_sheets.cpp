#include "internal.hpp"

#include <plainroot/ui/content.h>

#include <array>
#include <cmath>
#include <new>

namespace {

struct widget_deleter {
  void operator()(plainroot_ui_widget *widget) const noexcept {
    (void)plainroot_ui_widget_destroy_subtree_v1(widget);
  }
};
using owned_widget =
    std::unique_ptr<plainroot_ui_widget, widget_deleter>;


void sheet_dismissed(void *user_data, uint32_t reason) {
  auto *sheet = static_cast<plainroot_toolkit_sheet_state *>(user_data);
  if (sheet == nullptr || sheet->window == nullptr) return;
  auto *window = sheet->window;
  auto callback = sheet->dismissed;
  void *const callback_data = sheet->user_data;
  const bool notify = sheet->notify_dismissed;
  if (sheet->owned_content != nullptr)
    (void)plainroot_ui_widget_destroy_subtree_v1(sheet->owned_content);
  if (window->active_sheet.get() == sheet) window->active_sheet.reset();
  if (notify && callback != nullptr)
    callback(callback_data, window,
             static_cast<plainroot_toolkit_sheet_dismiss_reason_v1>(reason));
}

plainroot_toolkit_result_v1 show_sheet(
    plainroot_toolkit_window *window, plainroot_ui_widget *content,
    const plainroot_toolkit_sheet_options_v1 *options, uint32_t edge,
    uint32_t dismiss_on_drag, owned_widget owned_content = {}) {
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

    sheet->owned_content = owned_content.release();
    window->active_sheet = std::move(sheet);
    std::array<char, 256> error{};
    auto result = PLAINROOT_TOOLKIT_RESULT_OK;
    if (window->configured)
      result = plainroot::toolkit::request_window_ui_refresh(
          window, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      plainroot::toolkit::dismiss_active_sheet(window, false);
      (void)plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                                  error.size());
    } else {
      plainroot::toolkit::cancel_pointer_gesture(window);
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

namespace {

// A failed attachment leaves ownership with the caller of add_child_v1.
bool attach(plainroot_ui_widget *parent, owned_widget child) {
  if (!child || plainroot_ui_widget_add_child_v1(parent, child.get()) !=
                    PLAINROOT_UI_RESULT_OK)
    return false;
  child.release();
  return true;
}

void close_information_panel(void *data, plainroot_ui_widget *) {
  (void)plainroot_toolkit_window_dismiss_sheet_v1(
      static_cast<plainroot_toolkit_window *>(data));
}

}  // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_information_panel_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_information_panel_options_v1 *options) {
  if (window == nullptr || window->closed || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->ui_context == nullptr || options == nullptr ||
      options->struct_size < sizeof(*options) || !options->title_utf8 ||
      !options->title_length || !options->description_utf8 ||
      !options->description_length || !options->close_action_utf8 ||
      !options->close_action_length)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  auto *ui = window->ui_context;
  owned_widget root(plainroot_ui_box_create_v1(
      ui, PLAINROOT_UI_AXIS_VERTICAL, 16, 0));
  owned_widget title(plainroot_ui_label_create_v1(
      ui, options->title_utf8, options->title_length,
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0));
  owned_widget scroll(
      plainroot_ui_vertical_scroll_area_create_v1(ui, 0, 144, 1));
  owned_widget body(plainroot_ui_rich_text_create_v1(ui, 0, 0));
  owned_widget actions(plainroot_ui_alignment_create_v1(
      ui, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_CENTER, 0));
  owned_widget close(plainroot_ui_button_create_v1(
      ui, options->close_action_utf8, options->close_action_length, 0,
      close_information_panel, window));
  if (!root || !title || !scroll || !body || !actions || !close ||
      plainroot_ui_widget_set_accessible_name_v1(root.get(), options->title_utf8,
          options->title_length) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(title.get(), PLAINROOT_UI_LABEL_HEADLINE_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_rich_text_append_v1(body.get(), options->description_utf8,
          options->description_length, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3,
          0, nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK ||
      !attach(root.get(), std::move(title)) || !attach(scroll.get(), std::move(body)) ||
      !attach(root.get(), std::move(scroll)) || !attach(actions.get(), std::move(close)) ||
      !attach(root.get(), std::move(actions)))
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

  const plainroot_toolkit_sheet_options_v1 sheet{
      sizeof(sheet), 1, 1, 0, 0, options->dismissed, options->user_data};
  auto *content = root.get();
  return show_sheet(window, content, &sheet, PLAINROOT_UI_SHEET_ADAPTIVE, 0,
                    std::move(root));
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

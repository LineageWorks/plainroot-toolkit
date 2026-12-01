#include "internal.hpp"

#include <plainroot/ui/content.h>

#include <array>
#include <cmath>
#include <new>
#include <string_view>

namespace {

class dialog_widget_transaction {
 public:
  dialog_widget_transaction() = default;

  ~dialog_widget_transaction() {
    if (committed_) return;
    while (count_ != 0) {
      auto *widget = widgets_[--count_];
      if (widget != nullptr)
        (void)plainroot_ui_widget_destroy_subtree_v1(widget);
    }
  }

  void track(plainroot_ui_widget *widget) noexcept {
    if (widget != nullptr && count_ < widgets_.size())
      widgets_[count_++] = widget;
  }

  void commit() noexcept { committed_ = true; }

 private:
  std::array<plainroot_ui_widget *, 10> widgets_{};
  size_t count_ = 0;
  bool committed_ = false;
};

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

void dialog_action_activated(void *user_data, plainroot_ui_widget *button) {
  auto *dialog = static_cast<plainroot_toolkit_dialog_state *>(user_data);
  if (dialog == nullptr || dialog->window == nullptr) return;
  auto *window = dialog->window;
  const bool primary = button == dialog->primary_button;
  auto callback = primary ? dialog->primary_action : dialog->secondary_action;
  void *const callback_data = dialog->user_data;
  if (callback != nullptr) callback(callback_data, window);
  if (window->active_dialog.get() == dialog && window->ui_context != nullptr)
    (void)plainroot_ui_context_dismiss_modal_v1(window->ui_context);
}

void dialog_dismissed(void *user_data, uint32_t reason) {
  auto *dialog = static_cast<plainroot_toolkit_dialog_state *>(user_data);
  if (dialog == nullptr || dialog->window == nullptr) return;
  auto *window = dialog->window;
  auto *root = dialog->root;
  auto callback = dialog->dismissed;
  void *const callback_data = dialog->user_data;
  const bool notify = dialog->notify_dismissed;
  if (root != nullptr && window->ui_context != nullptr)
    (void)plainroot_ui_widget_destroy_subtree_v1(root);
  if (window->active_dialog.get() == dialog) window->active_dialog.reset();
  if (notify && callback != nullptr)
    callback(callback_data, window,
             static_cast<plainroot_toolkit_dialog_dismiss_reason_v1>(reason));
}

bool valid_string(const char *value, uint32_t length, bool required) {
  return (length == 0U ? !required : value != nullptr) && length <= 65535U;
}

plainroot_toolkit_result_v1 show_dialog(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_dialog_options_v1 *options, bool confirmation) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr || options == nullptr ||
      options->struct_size < sizeof(*options) ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_string(options->title_utf8, options->title_length, true) ||
      !valid_string(options->message_utf8, options->message_length, false) ||
      !valid_string(options->primary_action_utf8,
                    options->primary_action_length, true) ||
      options->text_direction < PLAINROOT_UI_TEXT_LTR ||
      options->text_direction > PLAINROOT_UI_TEXT_RTL ||
      (options->dismiss_on_escape != 0U && options->dismiss_on_escape != 1U) ||
      (options->dismiss_on_backdrop != 0U &&
       options->dismiss_on_backdrop != 1U) ||
      !std::isfinite(options->width) || options->width < 0.0F ||
      options->width > 1.0e7F)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const bool has_secondary = options->secondary_action_utf8 != nullptr ||
      options->secondary_action_length != 0U ||
      options->secondary_action != nullptr;
  if ((confirmation &&
       (!has_secondary ||
        !valid_string(options->secondary_action_utf8,
                      options->secondary_action_length, true))) ||
      (!confirmation && has_secondary))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto dialog = std::make_unique<plainroot_toolkit_dialog_state>();
    dialog_widget_transaction widget_transaction;
    dialog->window = window;
    dialog->primary_action = options->primary_action;
    dialog->secondary_action = options->secondary_action;
    dialog->dismissed = options->dismissed;
    dialog->user_data = options->user_data;
    auto *const dialog_state = dialog.get();

    // The UI modal layout applies the shared surface inset. Keep the toolkit
    // dialog content flush with that inset rather than adding a second 24 px
    // layer, which leaves too little message width on compact windows.
    auto *root = plainroot_ui_box_create_v1(
        window->ui_context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
    widget_transaction.track(root);
    dialog->root = root;
    auto *content = plainroot_ui_box_create_v1(
        window->ui_context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
    widget_transaction.track(content);
    auto *title = plainroot_ui_label_create_v1(
        window->ui_context, options->title_utf8, options->title_length,
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    widget_transaction.track(title);
    auto *actions = plainroot_ui_wrap_create_v1(
        window->ui_context, 8.0F, 0.0F, 0.0F);
    widget_transaction.track(actions);
    auto *action_alignment = plainroot_ui_alignment_create_v1(
        window->ui_context, PLAINROOT_UI_ALIGN_END,
        PLAINROOT_UI_ALIGN_CENTER, 0.0F);
    widget_transaction.track(action_alignment);
    auto *primary = plainroot_ui_button_create_v1(
        window->ui_context, options->primary_action_utf8,
        options->primary_action_length, 0.0F, dialog_action_activated,
        dialog_state);
    widget_transaction.track(primary);
    if (root == nullptr || content == nullptr || title == nullptr ||
        actions == nullptr || action_alignment == nullptr || primary == nullptr)
      return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;

    if (plainroot_ui_widget_set_text_direction_v1(
            root, options->text_direction) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_name_v1(
            root, options->title_utf8, options->title_length) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_button_set_style_v1(
            primary, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
            PLAINROOT_UI_RESULT_OK ||
        !add_child(root, content) || !add_child(content, title))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    if (options->message_length > 0U) {
      constexpr float kMessageViewportHeight = 120.0F;
      auto *message_viewport = plainroot_ui_scroll_area_create_v1(
          window->ui_context, 0.0F, kMessageViewportHeight, 1.0F);
      widget_transaction.track(message_viewport);
      auto *message = plainroot_ui_rich_text_create_v1(
          window->ui_context, 0.0F, 0.0F);
      widget_transaction.track(message);
      if (message_viewport == nullptr || message == nullptr ||
          plainroot_ui_rich_text_append_v1(
              message, options->message_utf8, options->message_length,
              PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0U, nullptr, 0U,
              nullptr, nullptr) != PLAINROOT_UI_RESULT_OK ||
          !add_child(message_viewport, message) ||
          !add_child(content, message_viewport))
        return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }

    if (confirmation) {
      auto *secondary = plainroot_ui_button_create_v1(
          window->ui_context, options->secondary_action_utf8,
          options->secondary_action_length, 0.0F, dialog_action_activated,
          dialog_state);
      widget_transaction.track(secondary);
      if (secondary == nullptr ||
          plainroot_ui_button_set_style_v1(
              secondary, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
              PLAINROOT_UI_RESULT_OK ||
          !add_child(actions, secondary))
        return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
      dialog->secondary_button = secondary;
    }
    if (!add_child(actions, primary) ||
        !add_child(action_alignment, actions) ||
        !add_child(content, action_alignment))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    dialog->primary_button = primary;

    plainroot_ui_modal_options_v1 modal{};
    modal.struct_size = sizeof(modal);
    modal.dismiss_on_escape = options->dismiss_on_escape;
    modal.dismiss_on_backdrop = options->dismiss_on_backdrop;
    modal.width = options->width == 0.0F ? 560.0F : options->width;
    if (plainroot_ui_context_show_modal_v1(
            window->ui_context, root, &modal, dialog_dismissed,
            dialog_state) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    window->active_dialog = std::move(dialog);
    widget_transaction.commit();
    std::array<char, 256> error{};
    auto result = PLAINROOT_TOOLKIT_RESULT_OK;
    if (window->configured)
      result = plainroot::toolkit::request_window_ui_refresh(
          window, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      plainroot::toolkit::dismiss_active_dialog(window, false);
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

} // namespace

namespace plainroot::toolkit {

void dismiss_active_dialog(plainroot_toolkit_window *window, bool notify) {
  if (window == nullptr || window->active_dialog == nullptr) return;
  auto *const dialog = window->active_dialog.get();
  dialog->notify_dismissed = notify;
  if (window->ui_context != nullptr)
    (void)plainroot_ui_context_dismiss_modal_v1(window->ui_context);
  if (window->active_dialog.get() == dialog) {
    if (dialog->root != nullptr && window->ui_context != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(dialog->root);
    window->active_dialog.reset();
  }
}

} // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_alert_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_dialog_options_v1 *options) {
  return show_dialog(window, options, false);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_confirmation_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_dialog_options_v1 *options) {
  return show_dialog(window, options, true);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_dismiss_dialog_v1(
    plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr || window->active_dialog == nullptr ||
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

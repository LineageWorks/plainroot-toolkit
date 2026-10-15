#include "demo_dialogs.hpp"
#include "i18n.hpp"

#include <plainroot/ui/content.h>

#include <string_view>

namespace showcase {
namespace {

void set_error(std::string *error) {
  if (error != nullptr) *error = _("unable to build the dialogs showcase");
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error);
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget *paragraph(plainroot_ui_context *context,
                               const char *text) {
  auto *widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr ||
      plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr,
          nullptr) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget *button(plainroot_ui_context *context, const char *text,
                            uint32_t style,
                            plainroot_ui_button_activated_fn activated,
                            void *user_data) {
  auto *widget = plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
  if (widget == nullptr ||
      plainroot_ui_button_set_style_v1(widget, style) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget *make_alert_dialog(
    plainroot_ui_context *context, bool rtl,
    plainroot_ui_button_activated_fn acknowledge_alert, void *user_data) {
  auto *dialog = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *title = label(context, _("Connection restored"),
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *body = paragraph(
      context, _("You're back online. Your changes are syncing."));
  auto *actions = plainroot_ui_alignment_create_v1(
      context, rtl ? PLAINROOT_UI_ALIGN_START : PLAINROOT_UI_ALIGN_END,
      PLAINROOT_UI_ALIGN_CENTER, 0.0F);
  auto *acknowledge = button(context, _("Got it"),
                             PLAINROOT_UI_BUTTON_STYLE_TEXT,
                             acknowledge_alert, user_data);
  if (dialog == nullptr || title == nullptr || body == nullptr ||
      actions == nullptr || acknowledge == nullptr ||
      plainroot_ui_widget_add_child_v1(actions, acknowledge) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, title) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, body) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, actions) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return dialog;
}

plainroot_ui_widget *make_confirmation_dialog(
    plainroot_ui_context *context, bool rtl,
    plainroot_ui_button_activated_fn cancel_confirmation,
    plainroot_ui_button_activated_fn confirm_confirmation, void *user_data) {
  auto *dialog = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *title = label(context, _("Discard this draft?"),
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *body = paragraph(
      context, _("Your unsaved changes will be permanently discarded."));
  auto *actions = plainroot_ui_alignment_create_v1(
      context, rtl ? PLAINROOT_UI_ALIGN_START : PLAINROOT_UI_ALIGN_END,
      PLAINROOT_UI_ALIGN_CENTER, 0.0F);
  auto *action_buttons = plainroot_ui_grid_create_v1(context, 2, 8.0F, 0.0F,
                                                     0.0F);
  auto *cancel = button(context, _("Keep editing"),
                        PLAINROOT_UI_BUTTON_STYLE_TEXT,
                        cancel_confirmation, user_data);
  auto *confirm = button(context, _("Discard"),
                         PLAINROOT_UI_BUTTON_STYLE_TEXT,
                         confirm_confirmation, user_data);
  if (dialog == nullptr || title == nullptr || body == nullptr ||
      actions == nullptr || action_buttons == nullptr || cancel == nullptr ||
      confirm == nullptr ||
      plainroot_ui_widget_add_child_v1(action_buttons, cancel) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(action_buttons, confirm) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(actions, action_buttons) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, title) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, body) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(dialog, actions) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return dialog;
}

bool append_dialog_card(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *title_text, const char *detail_text, const char *button_text,
    plainroot_ui_button_activated_fn activated, void *user_data,
    std::string *error) {
  auto *card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = paragraph(context, detail_text);
  auto *launch = button(context, button_text,
                        PLAINROOT_UI_BUTTON_STYLE_OUTLINED, activated,
                        user_data);
  return card != nullptr && title != nullptr && detail != nullptr &&
         launch != nullptr && add_child(parent, card, error) &&
         add_child(card, title, error) && add_child(card, detail, error) &&
         add_child(card, launch, error);
}

} // namespace

bool append_dialogs_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent, bool rtl,
    plainroot_ui_button_activated_fn show_alert,
    plainroot_ui_button_activated_fn show_confirmation,
    plainroot_ui_button_activated_fn acknowledge_alert,
    plainroot_ui_button_activated_fn cancel_confirmation,
    plainroot_ui_button_activated_fn confirm_confirmation, void *user_data,
    plainroot_ui_widget **alert_dialog,
    plainroot_ui_widget **confirmation_dialog,
    plainroot_ui_widget **status_label, std::string *error) {
  if (context == nullptr || parent == nullptr || show_alert == nullptr ||
      show_confirmation == nullptr || acknowledge_alert == nullptr ||
      cancel_confirmation == nullptr || confirm_confirmation == nullptr ||
      alert_dialog == nullptr || confirmation_dialog == nullptr ||
      status_label == nullptr) {
    set_error(error);
    return false;
  }

  auto *content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *heading = label(context, _("Dialogs"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *introduction = paragraph(
      context,
      _("Use an alert to share important information. Use a confirmation when "
        "an action needs a clear choice."));
  auto *status = label(context, _("Choose a dialog example."),
                       PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *alert = make_alert_dialog(context, rtl, acknowledge_alert, user_data);
  auto *confirmation = make_confirmation_dialog(
      context, rtl, cancel_confirmation, confirm_confirmation, user_data);

  if (content == nullptr || heading == nullptr || introduction == nullptr ||
      status == nullptr || alert == nullptr || confirmation == nullptr ||
      !add_child(parent, content, error) || !add_child(content, heading, error) ||
      !add_child(content, introduction, error) ||
      !add_child(content, status, error) ||
      !append_dialog_card(context, content, _("Alert dialog"),
                          _("An alert explains important information and gives "
                            "the user one clear way to acknowledge it."),
                          _("Show alert"), show_alert, user_data, error) ||
      !append_dialog_card(context, content, _("Confirmation dialog"),
                          _("A confirmation describes the outcome and lets the "
                            "user continue or cancel."),
                          _("Discard draft"), show_confirmation, user_data,
                          error))
    return false;

  *alert_dialog = alert;
  *confirmation_dialog = confirmation;
  *status_label = status;
  return true;
}

} // namespace showcase

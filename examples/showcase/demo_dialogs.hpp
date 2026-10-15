#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_dialogs_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent, bool rtl,
    plainroot_ui_button_activated_fn show_alert,
    plainroot_ui_button_activated_fn show_confirmation,
    plainroot_ui_button_activated_fn acknowledge_alert,
    plainroot_ui_button_activated_fn cancel_confirmation,
    plainroot_ui_button_activated_fn confirm_confirmation, void *user_data,
    plainroot_ui_widget **alert_dialog,
    plainroot_ui_widget **confirmation_dialog,
    plainroot_ui_widget **status_label, std::string *error);

} // namespace showcase

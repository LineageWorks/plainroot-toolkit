#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_dialogs_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    plainroot_ui_button_activated_fn show_alert,
    plainroot_ui_button_activated_fn show_confirmation,
    void *user_data, plainroot_ui_widget **status_label, std::string *error);

} // namespace showcase

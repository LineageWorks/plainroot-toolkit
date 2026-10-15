#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_sheets_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent, bool rtl,
    plainroot_ui_button_activated_fn show_bottom_sheet,
    plainroot_ui_button_activated_fn show_end_sheet,
    plainroot_ui_button_activated_fn bottom_action,
    plainroot_ui_button_activated_fn end_action, void *user_data,
    plainroot_ui_widget **bottom_sheet, plainroot_ui_widget **end_sheet,
    plainroot_ui_widget **status_label, std::string *error);

} // namespace showcase

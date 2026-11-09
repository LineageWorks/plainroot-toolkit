#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

/* Updates the visible feedback status and optionally announces the message to
 * assistive technology. */
plainroot_ui_result_v1 set_feedback_status_message(
    plainroot_ui_context *context, plainroot_ui_widget *status_label,
    const char *message, bool announce);

bool append_status_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    plainroot_ui_button_activated_fn show_action,
    plainroot_ui_button_activated_fn show_persistent,
    plainroot_ui_button_activated_fn dismiss,
    plainroot_ui_button_activated_fn snackbar_action,
    plainroot_ui_button_activated_fn toggle_indeterminate_progress,
    plainroot_ui_button_activated_fn stop_indeterminate_progress,
    plainroot_ui_button_activated_fn toggle_progress,
    plainroot_ui_button_activated_fn restart_progress, void *user_data,
    plainroot_ui_widget **action_snackbar,
    plainroot_ui_widget **persistent_snackbar,
    plainroot_ui_widget **status_label,
    plainroot_ui_widget **indeterminate_toggle_button,
    plainroot_ui_widget **indeterminate_linear_indicator,
    plainroot_ui_widget **indeterminate_circular_indicator,
    plainroot_ui_widget **indeterminate_wavy_linear_indicator,
    plainroot_ui_widget **indeterminate_wavy_circular_indicator,
    plainroot_ui_widget **progress_indicator,
    plainroot_ui_widget **determinate_circular_indicator,
    plainroot_ui_widget **determinate_wavy_linear_indicator,
    plainroot_ui_widget **determinate_wavy_circular_indicator,
    plainroot_ui_widget **progress_label,
    plainroot_ui_widget **wavy_progress_label,
    plainroot_ui_widget **progress_toggle_button, std::string *error);

} // namespace showcase

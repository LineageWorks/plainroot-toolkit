#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_motion_view(
    plainroot_ui_context* context, plainroot_ui_widget* parent,
    plainroot_ui_button_activated_fn fade_in,
    plainroot_ui_button_activated_fn fade_out,
    plainroot_ui_button_activated_fn crossfade,
    plainroot_ui_button_activated_fn navigate_forward,
    plainroot_ui_button_activated_fn navigate_backward,
    plainroot_ui_value_changed_fn reduced_motion_changed,
    plainroot_ui_value_changed_fn duration_scale_changed, void* user_data,
    plainroot_ui_widget** presence_sample,
    plainroot_ui_widget** crossfade_switcher_out, std::string* error);

}  // namespace showcase

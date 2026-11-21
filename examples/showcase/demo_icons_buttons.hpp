#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_icons_buttons_view(plainroot_ui_context* context,
                               plainroot_ui_widget* parent,
                               plainroot_ui_widget** image_button,
                               std::string* error);

}  // namespace showcase

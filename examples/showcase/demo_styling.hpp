#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool configure_styling(plainroot_ui_context* context, std::string* error);
bool append_styling_view(plainroot_ui_context* context,
                         plainroot_ui_widget* parent, std::string* error);

}  // namespace showcase

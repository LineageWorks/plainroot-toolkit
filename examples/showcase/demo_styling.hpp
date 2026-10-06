#pragma once

#include <lattice/ui/widgets.h>

#include <string>

namespace showcase {

bool configure_styling(lattice_ui_context* context, std::string* error);
bool append_styling_view(lattice_ui_context* context,
                         lattice_ui_widget* parent, std::string* error);

}  // namespace showcase

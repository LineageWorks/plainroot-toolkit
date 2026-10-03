#pragma once

#include <lattice/ui/widgets.h>

#include <string>

namespace showcase {

bool append_side_panel_view(lattice_ui_context* context,
                            lattice_ui_widget* parent, std::string* error);

}  // namespace showcase

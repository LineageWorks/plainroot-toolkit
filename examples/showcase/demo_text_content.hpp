#pragma once

#include <lattice/ui/content.h>

#include <string>

namespace showcase {

bool append_text_content_view(lattice_ui_context* context,
                              lattice_ui_widget* parent,
                              std::string* error);

}  // namespace showcase

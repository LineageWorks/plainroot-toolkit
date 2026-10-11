#pragma once

#include <plainroot/ui/widgets.h>

#include <string>

namespace showcase {

bool append_markdown_view(plainroot_ui_context* context,
                          plainroot_ui_widget* parent, std::string* error);

} // namespace showcase

#pragma once

#include <plainroot/ui/content.h>

#include <string>

namespace showcase {

bool append_text_content_view(plainroot_ui_context* context,
                              plainroot_ui_widget* parent,
                              std::string* error);

}  // namespace showcase

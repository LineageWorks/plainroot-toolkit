#pragma once

#include <plainroot/ui/widgets.h>
#include <plainroot/system_info/system_info.h>

#include <string>

namespace showcase {

bool append_system_info_view(plainroot_ui_context* context,
                             plainroot_ui_widget* parent,
                             plainroot_ui_widget** cpu_label,
                             plainroot_ui_widget** memory_label,
                             std::string* error);
void update_system_info_labels(plainroot_ui_widget* cpu_label,
                               plainroot_ui_widget* memory_label,
                               uint32_t valid_fields, double cpu_percent,
                               uint64_t memory_used_bytes,
                               uint64_t memory_total_bytes);

} // namespace showcase

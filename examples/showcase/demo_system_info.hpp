#pragma once

#include <lattice/ui/widgets.h>
#include <lattice/system_info/system_info.h>

#include <string>

namespace showcase {

bool append_system_info_view(lattice_ui_context* context,
                             lattice_ui_widget* parent,
                             lattice_ui_widget** cpu_label,
                             lattice_ui_widget** memory_label,
                             std::string* error);
void update_system_info_labels(lattice_ui_widget* cpu_label,
                               lattice_ui_widget* memory_label,
                               uint32_t valid_fields, double cpu_percent,
                               uint64_t memory_used_bytes,
                               uint64_t memory_total_bytes);

} // namespace showcase

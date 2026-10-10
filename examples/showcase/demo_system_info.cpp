#include "demo_system_info.hpp"

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to add system information widget";
  return false;
}

void set_text(lattice_ui_widget* widget, const char* text) {
  if (widget == nullptr) return;
  (void)lattice_ui_widget_set_text_v1(
      widget, text, static_cast<uint32_t>(std::string_view(text).size()));
}

} // namespace

bool append_system_info_view(lattice_ui_context* context,
                             lattice_ui_widget* parent,
                             lattice_ui_widget** cpu_label,
                             lattice_ui_widget** memory_label,
                             std::string* error) {
  const char* cpu_text = "CPU usage: collecting first sample…";
  const char* memory_text = "Memory: reading system information…";
  *cpu_label = lattice_ui_label_create_v1(
      context, cpu_text, static_cast<uint32_t>(std::string_view(cpu_text).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  *memory_label = lattice_ui_label_create_v1(
      context, memory_text,
      static_cast<uint32_t>(std::string_view(memory_text).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char* explanation =
      "Live, read-only host metrics sampled from Linux procfs.";
  auto* note = lattice_ui_label_create_v1(
      context, explanation,
      static_cast<uint32_t>(std::string_view(explanation).size()),
      LATTICE_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  return add_child(parent, *cpu_label, error) &&
         add_child(parent, *memory_label, error) &&
         add_child(parent, note, error);
}

void update_system_info_labels(lattice_ui_widget* cpu_label,
                               lattice_ui_widget* memory_label,
                               uint32_t valid_fields, double cpu_percent,
                               uint64_t memory_used_bytes,
                               uint64_t memory_total_bytes) {
  char text[128]{};
  if ((valid_fields & LATTICE_SYSTEM_INFO_CPU_VALID) != 0) {
    std::snprintf(text, sizeof(text), "CPU usage: %.1f%%", cpu_percent);
  } else {
    std::snprintf(text, sizeof(text), "CPU usage: collecting sample…");
  }
  set_text(cpu_label, text);

  if ((valid_fields & LATTICE_SYSTEM_INFO_MEMORY_VALID) != 0) {
    const auto used_mib = memory_used_bytes / (1024 * 1024);
    const auto total_mib = memory_total_bytes / (1024 * 1024);
    std::snprintf(text, sizeof(text), "Memory: %llu / %llu MiB used",
                  static_cast<unsigned long long>(used_mib),
                  static_cast<unsigned long long>(total_mib));
  } else {
    std::snprintf(text, sizeof(text), "Memory: unavailable");
  }
  set_text(memory_label, text);
}

} // namespace showcase

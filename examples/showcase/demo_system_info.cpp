#include "demo_system_info.hpp"
#include "i18n.hpp"

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to add system information widget");
  return false;
}

void set_text(plainroot_ui_widget *widget, const char *text) {
  if (widget == nullptr)
    return;
  (void)plainroot_ui_widget_set_text_v1(
      widget, text, static_cast<uint32_t>(std::string_view(text).size()));
}

} // namespace

bool append_system_info_view(plainroot_ui_context *context,
                             plainroot_ui_widget *parent,
                             plainroot_ui_widget **cpu_label,
                             plainroot_ui_widget **memory_label,
                             std::string *error) {
  const char *cpu_text = _("CPU usage: collecting first sample…");
  const char *memory_text = _("Memory: reading system information…");
  *cpu_label = plainroot_ui_label_create_v1(
      context, cpu_text,
      static_cast<uint32_t>(std::string_view(cpu_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  *memory_label = plainroot_ui_label_create_v1(
      context, memory_text,
      static_cast<uint32_t>(std::string_view(memory_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char *explanation =
      _("Live, read-only host metrics sampled from Linux procfs.");
  auto *note = plainroot_ui_label_create_v1(
      context, explanation,
      static_cast<uint32_t>(std::string_view(explanation).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  return add_child(parent, *cpu_label, error) &&
         add_child(parent, *memory_label, error) &&
         add_child(parent, note, error);
}

void update_system_info_labels(plainroot_ui_widget *cpu_label,
                               plainroot_ui_widget *memory_label,
                               uint32_t valid_fields, double cpu_percent,
                               uint64_t memory_used_bytes,
                               uint64_t memory_total_bytes) {
  char text[128]{};
  if ((valid_fields & PLAINROOT_SYSTEM_INFO_CPU_VALID) != 0) {
    const std::string formatted_percent =
        i18n::format_number(cpu_percent, 1, 1, 1);
    std::snprintf(text, sizeof(text), _("CPU usage: %s%%"),
                  formatted_percent.c_str());
  } else {
    std::snprintf(text, sizeof(text), "%s", _("CPU usage: collecting sample…"));
  }
  set_text(cpu_label, text);

  if ((valid_fields & PLAINROOT_SYSTEM_INFO_MEMORY_VALID) != 0) {
    const auto used_mib = memory_used_bytes / (1024 * 1024);
    const auto total_mib = memory_total_bytes / (1024 * 1024);
    const std::string formatted_used =
        i18n::format_number(static_cast<double>(used_mib), 1, 0, 0, true);
    const std::string formatted_total =
        i18n::format_number(static_cast<double>(total_mib), 1, 0, 0, true);
    std::snprintf(text, sizeof(text), _("Memory: %s / %s MiB used"),
                  formatted_used.c_str(), formatted_total.c_str());
  } else {
    std::snprintf(text, sizeof(text), "%s", _("Memory: unavailable"));
  }
  set_text(memory_label, text);
}

} // namespace showcase

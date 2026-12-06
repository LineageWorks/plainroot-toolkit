#pragma once

#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/style.h>
#include <plainroot/ui/widgets.h>
#include <string_view>

namespace plainroot::toolkit::tasks {

inline bool apply_styles(plainroot_ui_context* context) {
  constexpr std::string_view css = R"css(
.tasks-page {
  background-color: var(--plainroot-color-surface);
}
label.task-heading {
  font-role: var(--plainroot-type-headline-small);
}
label.task-title {
  font-role: var(--plainroot-type-title-medium);
}
label.task-metadata {
  color: var(--plainroot-color-on-surface-variant);
  font-role: var(--plainroot-type-body-small);
}
.task-row {
  background-color: var(--plainroot-color-surface-container);
}
padding.task-priority {
  padding: 4px 10px;
  border-radius: 12px;
  background-color: var(--plainroot-color-secondary-container);
}
padding.task-priority-high {
  background-color: var(--plainroot-color-tertiary-container);
}
label.task-priority {
  font-role: var(--plainroot-type-label-medium);
  color: var(--plainroot-color-on-secondary-container);
}
label.task-priority-high {
  color: var(--plainroot-color-on-tertiary-container);
}
)css";
  return plainroot_ui_context_set_stylesheet_v1(context, css.data(), css.size()) ==
         PLAINROOT_UI_RESULT_OK;
}

inline bool focus_editor_title(plainroot_ui_context* context, const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK)
    return false;
  if (info.role == PLAINROOT_UI_WIDGET_TEXT_FIELD) {
    uint64_t id = 0;
    return plainroot_ui_widget_get_accessibility_id_v1(widget, &id) == PLAINROOT_UI_RESULT_OK &&
           plainroot_ui_widget_accessibility_perform_action_v1(
               plainroot_ui_context_accessible_widget_v1(context, id),
               PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
  }

  size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) ==
            PLAINROOT_UI_RESULT_OK && focus_editor_title(context, child))
      return true;
  }
  return false;
}

}  // namespace plainroot::toolkit::tasks

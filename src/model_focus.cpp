#include "model_collection_internal.hpp"

namespace plainroot::toolkit::model {

bool widget_in_subtree(const plainroot_ui_widget *root,
                       const plainroot_ui_widget *target) {
  if (root == nullptr || target == nullptr) return false;
  if (root == target) return true;
  size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &child_count) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  for (size_t index = 0; index < child_count; ++index) {
    const plainroot_ui_widget *child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) ==
            PLAINROOT_UI_RESULT_OK &&
        widget_in_subtree(child, target))
      return true;
  }
  return false;
}

plainroot_ui_widget *focused_widget_in_subtree(plainroot_ui_widget *root) {
  if (root == nullptr) return nullptr;
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  if (plainroot_ui_widget_accessibility_v1(root, &information) ==
          PLAINROOT_UI_RESULT_OK &&
      (information.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0)
    return root;
  size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &child_count) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  for (size_t index = 0; index < child_count; ++index) {
    const plainroot_ui_widget *child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) !=
        PLAINROOT_UI_RESULT_OK)
      continue;
    if (auto *focused = focused_widget_in_subtree(
            const_cast<plainroot_ui_widget *>(child));
        focused != nullptr)
      return focused;
  }
  return nullptr;
}

bool try_focus_subtree(plainroot_ui_widget *root, bool reverse) {
  if (root == nullptr) return false;
  if (!reverse &&
      plainroot_ui_widget_accessibility_perform_action_v1(
          root, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
          PLAINROOT_UI_RESULT_OK)
    return true;
  size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &child_count) ==
      PLAINROOT_UI_RESULT_OK) {
    for (size_t step = 0; step < child_count; ++step) {
      const size_t index = reverse ? child_count - step - 1 : step;
      const plainroot_ui_widget *child = nullptr;
      if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) ==
          PLAINROOT_UI_RESULT_OK &&
          try_focus_subtree(const_cast<plainroot_ui_widget *>(child), reverse))
        return true;
    }
  }
  return reverse &&
      plainroot_ui_widget_accessibility_perform_action_v1(
          root, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
          PLAINROOT_UI_RESULT_OK;
}

void focus_adjacent_widget(plainroot_ui_widget *parent, plainroot_ui_widget *anchor) {
  size_t sibling_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(parent,
                                                       &sibling_count) !=
      PLAINROOT_UI_RESULT_OK)
    return;
  size_t anchor_index = sibling_count;
  for (size_t index = 0; index < sibling_count; ++index) {
    const plainroot_ui_widget *sibling = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(parent, index,
                                                      &sibling) ==
            PLAINROOT_UI_RESULT_OK &&
        sibling == anchor) {
      anchor_index = index;
      break;
    }
  }
  if (anchor_index == sibling_count) return;
  for (size_t index = anchor_index + 1; index < sibling_count; ++index) {
    const plainroot_ui_widget *sibling = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(parent, index,
                                                      &sibling) ==
            PLAINROOT_UI_RESULT_OK &&
        try_focus_subtree(const_cast<plainroot_ui_widget *>(sibling), false))
      return;
  }
  for (size_t index = anchor_index; index > 0; --index) {
    const plainroot_ui_widget *sibling = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(parent,
                                                      index - 1, &sibling) ==
            PLAINROOT_UI_RESULT_OK &&
        try_focus_subtree(const_cast<plainroot_ui_widget *>(sibling), true))
      return;
  }
}

}  // namespace plainroot::toolkit::model

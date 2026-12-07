#include "internal.hpp"
#include "model_collection_internal.hpp"
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/text_input.h>
#include <xkbcommon/xkbcommon-compose.h>

namespace plainroot::toolkit {

bool transient_blocks_input(const plainroot_toolkit_window *window) {
  if (window->modal_child_window != nullptr) return true;
  for (auto *parent = window->modal_parent_window; parent; parent = parent->modal_parent_window)
    if (parent->closed) return true;
  return false;
}

static plainroot_ui_widget *active_surface(plainroot_ui_context *context, size_t index) {
  const plainroot_ui_widget *root = nullptr;
  if (context) plainroot_ui_context_accessible_surface_v1(context, index, &root);
  return const_cast<plainroot_ui_widget *>(root);
}

static plainroot_ui_widget *focused_control(plainroot_ui_context *context) {
  for (size_t index = 0; auto *surface = active_surface(context, index); ++index)
    if (auto *widget = model::focused_widget_in_subtree(surface)) return widget;
  return nullptr;
}

uint64_t focused_control_id(plainroot_ui_context *context) {
  uint64_t id = 0;
  if (auto *focused = focused_control(context))
    plainroot_ui_widget_get_accessibility_id_v1(focused, &id);
  return id;
}

void focus_control(plainroot_ui_context *context, uint64_t id) {
  if (!context || !id) return;
  if (auto *widget = plainroot_ui_context_accessible_widget_v1(context, id))
    plainroot_ui_widget_accessibility_perform_action_v1(widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void initialize_dialog_focus(plainroot_toolkit_window *dialog) {
  if (!focused_control(dialog->ui_context))
    model::try_focus_subtree(active_surface(dialog->ui_context, 0), false);
}

void attach_modal_dialog(plainroot_toolkit_window *parent, plainroot_toolkit_window *dialog) {
  parent->modal_child_window = dialog;
  dialog->modal_parent_window = parent;
  parent->held_key_codes.clear();
  parent->key_repeat_active = false;
  parent->pointer_button_down = false;
  parent->compose_field = 0;
  if (parent->compose) xkb_compose_state_reset(parent->compose.get());
  dialog->restore_focus_id = focused_control_id(parent->ui_context);
  // Focus and gesture callbacks may close either window during attachment.
  const bool dispatching = parent->application->dispatching;
  parent->application->dispatching = true;
  if (parent->ui_context) {
    plainroot_ui_context_clear_preedit_v1(parent->ui_context);
    plainroot_ui_event_v1 lost{};
    lost.struct_size = sizeof(lost);
    lost.type = PLAINROOT_UI_EVENT_FOCUS_LOST;
    plainroot_ui_context_handle_event_v1(parent->ui_context, &lost);
  }
  if (parent->ime_entered && parent->wayland_window)
    plainroot_wayland_window_set_text_input_v1(parent->wayland_window, nullptr);
  parent->ui_refresh_pending = true;
  cancel_pointer_gesture(parent);
  parent->application->dispatching = dispatching;
}

void detach_modal_dialog(plainroot_toolkit_window *dialog) {
  auto *parent = dialog->modal_parent_window;
  if (!parent) return;
  dialog->modal_parent_window = nullptr;
  parent->modal_child_window = nullptr;
  if (parent->closed || parent->application->shutting_down) return;
  focus_control(parent->ui_context, dialog->restore_focus_id);
  parent->ui_refresh_pending = true;
}

} // namespace plainroot::toolkit

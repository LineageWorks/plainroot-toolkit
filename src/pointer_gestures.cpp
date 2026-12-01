#include "internal.hpp"

namespace plainroot::toolkit {

void cancel_pointer_gesture(plainroot_toolkit_window *window) {
  auto cancelled = window->active_pointer_gesture;
  if (!cancelled.kind) return;
  window->active_pointer_gesture = {};
  cancelled.phase = PLAINROOT_TOOLKIT_GESTURE_CANCEL;
  cancelled.delta_x = cancelled.delta_y = cancelled.rotation_degrees = 0;
  window->gesture_callback(window->gesture_user_data, window, &cancelled);
}

void dispatch_pointer_gesture(plainroot_toolkit_window *window, const plainroot_wayland_event_v1 &event) {
  if (!window->gesture_callback) return;
  uint8_t modal = 0;
  if (window->active_file_chooser ||
      (window->ui_context &&
       plainroot_ui_context_has_modal_v1(window->ui_context, &modal) == PLAINROOT_UI_RESULT_OK && modal)) {
    cancel_pointer_gesture(window);
    return;
  }
  if (!window->active_pointer_gesture.kind && event.gesture_phase != PLAINROOT_WAYLAND_GESTURE_BEGIN)
    return;
  plainroot_toolkit_pointer_gesture_v1 gesture{};
  gesture.struct_size = sizeof(gesture);
  gesture.kind = event.type == PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE ?
      PLAINROOT_TOOLKIT_GESTURE_SWIPE : PLAINROOT_TOOLKIT_GESTURE_PINCH;
  switch (event.gesture_phase) {
  case PLAINROOT_WAYLAND_GESTURE_BEGIN: gesture.phase = PLAINROOT_TOOLKIT_GESTURE_BEGIN; break;
  case PLAINROOT_WAYLAND_GESTURE_UPDATE: gesture.phase = PLAINROOT_TOOLKIT_GESTURE_UPDATE; break;
  case PLAINROOT_WAYLAND_GESTURE_END: gesture.phase = PLAINROOT_TOOLKIT_GESTURE_END; break;
  case PLAINROOT_WAYLAND_GESTURE_CANCEL: gesture.phase = PLAINROOT_TOOLKIT_GESTURE_CANCEL; break;
  default: return;
  }
  gesture.fingers = event.gesture_fingers;
  gesture.time_milliseconds = event.time_milliseconds;
  gesture.delta_x = event.delta_x;
  gesture.delta_y = event.delta_y;
  gesture.scale = event.scale;
  gesture.rotation_degrees = event.gesture_rotation_degrees;
  if (gesture.phase == PLAINROOT_TOOLKIT_GESTURE_END || gesture.phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL)
    window->active_pointer_gesture = {};
  else
    window->active_pointer_gesture = gesture;
  window->gesture_callback(window->gesture_user_data, window, &gesture);
}
}  // namespace plainroot::toolkit

extern "C" int plainroot_toolkit_application_has_pointer_gestures_v1(
    const plainroot_toolkit_application *application) {
  return plainroot::toolkit::on_owner_thread(application) &&
         plainroot_wayland_display_has_pointer_gestures_v1(application->display);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_pointer_gesture_callback_v1(
    plainroot_toolkit_window *window,
    plainroot_toolkit_window_pointer_gesture_fn callback, void *user_data) {
  if (!window || window->closed || !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->gesture_callback != callback || window->gesture_user_data != user_data)
    window->active_pointer_gesture = {};
  window->gesture_callback = callback;
  window->gesture_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

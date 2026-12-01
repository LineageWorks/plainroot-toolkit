#include "internal.hpp"

namespace plainroot::toolkit {
void dispatch_pointer_gesture(plainroot_toolkit_window *window, const plainroot_wayland_event_v1 &event) {
  if (event.gesture_phase == PLAINROOT_WAYLAND_GESTURE_BEGIN)
    window->delivering_gesture = window->gesture_callback != nullptr;
  if (!window->delivering_gesture) return;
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
  if (gesture.phase == PLAINROOT_TOOLKIT_GESTURE_END || gesture.phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL)
    window->delivering_gesture = false;
  gesture.fingers = event.gesture_fingers;
  gesture.time_milliseconds = event.time_milliseconds;
  gesture.delta_x = event.delta_x;
  gesture.delta_y = event.delta_y;
  gesture.scale = event.scale;
  gesture.rotation_degrees = event.gesture_rotation_degrees;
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
    window->delivering_gesture = false;
  window->gesture_callback = callback;
  window->gesture_user_data = user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

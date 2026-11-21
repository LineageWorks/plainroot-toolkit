#include "internal.hpp"

#include <cstdio>

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_outputs_changed_callback_v1(
    plainroot_toolkit_application *application,
    plainroot_toolkit_outputs_changed_fn callback, void *user_data) {
  if (!plainroot::toolkit::on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  application->outputs_changed_callback = callback;
  application->outputs_changed_user_data =
      callback == nullptr ? nullptr : user_data;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" size_t plainroot_toolkit_application_output_count_v1(
    const plainroot_toolkit_application *application) {
  if (!plainroot::toolkit::on_owner_thread(application) ||
      application->display == nullptr)
    return 0;
  return plainroot_wayland_display_output_count(application->display);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_get_output_v1(
    const plainroot_toolkit_application *application, size_t index,
    plainroot_toolkit_output_v1 *output) {
  if (!plainroot::toolkit::on_owner_thread(application) ||
      application->display == nullptr || output == nullptr ||
      output->struct_size < sizeof(*output))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  plainroot_wayland_output_v1 source{};
  source.struct_size = sizeof(source);
  if (!plainroot_wayland_display_get_output(application->display, index,
                                          &source))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const uint32_t caller_size = output->struct_size;
  *output = {};
  output->struct_size = caller_size;
  output->output_id = source.output_id;
  output->x = source.x;
  output->y = source.y;
  output->width_logical = source.width_logical;
  output->height_logical = source.height_logical;
  output->scale = source.scale;
  std::snprintf(output->name, sizeof(output->name), "%s", source.name);
  std::snprintf(output->description, sizeof(output->description), "%s",
                source.description);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

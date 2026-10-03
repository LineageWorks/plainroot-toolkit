#include "internal.hpp"

#include <cstdio>

extern "C" size_t lattice_toolkit_application_output_count_v1(
    const lattice_toolkit_application *application) {
  if (!lattice::toolkit::on_owner_thread(application) ||
      application->display == nullptr)
    return 0;
  return lattice_wayland_display_output_count(application->display);
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_application_get_output_v1(
    const lattice_toolkit_application *application, size_t index,
    lattice_toolkit_output_v1 *output) {
  if (!lattice::toolkit::on_owner_thread(application) ||
      application->display == nullptr || output == nullptr ||
      output->struct_size < sizeof(*output))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;

  lattice_wayland_output_v1 source{};
  source.struct_size = sizeof(source);
  if (!lattice_wayland_display_get_output(application->display, index,
                                          &source))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;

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
  return LATTICE_TOOLKIT_RESULT_OK;
}

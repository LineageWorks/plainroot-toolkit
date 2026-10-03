#include "internal.hpp"

#include <array>

namespace {

bool copy_image_data(const lattice_toolkit_image_data_v1* image,
                     lattice_gfx_vulkan_image_data_v1* output) {
  if (image == nullptr || output == nullptr ||
      image->struct_size < sizeof(*image))
    return false;
  output->struct_size = sizeof(*output);
  output->width = image->width;
  output->height = image->height;
  output->row_stride = image->row_stride;
  output->rgba = image->rgba;
  output->byte_count = image->byte_count;
  return true;
}

bool window_renderer_ready(const lattice_toolkit_window* window) {
  return window != nullptr && window->application != nullptr &&
         lattice::toolkit::on_owner_thread(window->application) &&
         window->renderer != nullptr;
}

}  // namespace

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_create_image_v1(
    lattice_toolkit_window* window, const lattice_toolkit_image_data_v1* image,
    lattice_render_image_id* image_id, char* error_buffer,
    size_t error_buffer_size) {
  lattice_gfx_vulkan_image_data_v1 source{};
  if (!window_renderer_ready(window) || !copy_image_data(image, &source) ||
      image_id == nullptr) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "image creation requires a ready window renderer");
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  if (!lattice_gfx_vulkan_renderer_create_image(
          window->renderer, &source, image_id, message.data(), message.size())) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return LATTICE_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  window->dirty = true;
  return LATTICE_TOOLKIT_RESULT_OK;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_update_image_v1(
    lattice_toolkit_window* window, lattice_render_image_id image_id,
    const lattice_toolkit_image_data_v1* image, char* error_buffer,
    size_t error_buffer_size) {
  lattice_gfx_vulkan_image_data_v1 source{};
  if (!window_renderer_ready(window) || image_id == 0 ||
      !copy_image_data(image, &source)) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "image update requires a ready window renderer and image");
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  if (!lattice_gfx_vulkan_renderer_update_image(
          window->renderer, image_id, &source, message.data(), message.size())) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return LATTICE_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  window->dirty = true;
  return LATTICE_TOOLKIT_RESULT_OK;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_window_destroy_image_v1(
    lattice_toolkit_window* window, lattice_render_image_id image_id,
    char* error_buffer, size_t error_buffer_size) {
  if (!window_renderer_ready(window) || image_id == 0) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "image destruction requires a ready window renderer and image");
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  if (!lattice_gfx_vulkan_renderer_destroy_image(
          window->renderer, image_id, message.data(), message.size())) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return LATTICE_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  return LATTICE_TOOLKIT_RESULT_OK;
}

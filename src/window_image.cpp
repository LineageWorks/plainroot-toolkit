#include "internal.hpp"

#include <array>

namespace {

bool copy_image_data(const plainroot_toolkit_image_data_v1* image,
                     plainroot_gfx_vulkan_image_data_v1* output) {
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

bool window_renderer_ready(const plainroot_toolkit_window* window) {
  return window != nullptr && window->application != nullptr &&
         plainroot::toolkit::on_owner_thread(window->application) &&
         window->renderer != nullptr && window->renderer_ready;
}

}  // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_create_image_v1(
    plainroot_toolkit_window* window, const plainroot_toolkit_image_data_v1* image,
    plainroot_render_image_id* image_id, char* error_buffer,
    size_t error_buffer_size) {
  plainroot_gfx_vulkan_image_data_v1 source{};
  if (!window_renderer_ready(window) || !copy_image_data(image, &source) ||
      image_id == nullptr) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "image creation requires a ready window renderer");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  std::lock_guard api_lock(window->renderer_api_mutex);
  if (!plainroot_gfx_vulkan_renderer_create_image(
          window->renderer, &source, image_id, message.data(), message.size())) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return plainroot::toolkit::renderer_failure_result(window);
  }
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_update_image_v1(
    plainroot_toolkit_window* window, plainroot_render_image_id image_id,
    const plainroot_toolkit_image_data_v1* image, char* error_buffer,
    size_t error_buffer_size) {
  plainroot_gfx_vulkan_image_data_v1 source{};
  if (!window_renderer_ready(window) || image_id == 0 ||
      !copy_image_data(image, &source)) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "image update requires a ready window renderer and image");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  std::lock_guard api_lock(window->renderer_api_mutex);
  if (!plainroot_gfx_vulkan_renderer_update_image(
          window->renderer, image_id, &source, message.data(), message.size())) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return plainroot::toolkit::renderer_failure_result(window);
  }
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_destroy_image_v1(
    plainroot_toolkit_window* window, plainroot_render_image_id image_id,
    char* error_buffer, size_t error_buffer_size) {
  if (!window_renderer_ready(window) || image_id == 0) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "image destruction requires a ready window renderer and image");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  std::array<char, 512> message{};
  std::lock_guard api_lock(window->renderer_api_mutex);
  if (!plainroot_gfx_vulkan_renderer_destroy_image(
          window->renderer, image_id, message.data(), message.size())) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                message.data());
    return plainroot::toolkit::renderer_failure_result(window);
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

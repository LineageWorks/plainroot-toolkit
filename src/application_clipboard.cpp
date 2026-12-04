#include "internal.hpp"

#include <array>

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_clipboard_file_v1(
    plainroot_toolkit_application *application, int input_fd,
    uint64_t byte_length, char *error_buffer, size_t error_buffer_size) {
  if (application == nullptr || input_fd < 0) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  "invalid clipboard file arguments");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  if (!plainroot::toolkit::on_owner_thread(application)) {
    plainroot::toolkit::set_error(
        error_buffer, error_buffer_size,
        "clipboard ownership must be set on the application thread");
    return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;
  }
  if (application->display == nullptr) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  "application has no Wayland display");
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }

  std::array<char, 512> backend_error{};
  if (!plainroot_wayland_display_set_clipboard_file_v1(
          application->display, input_fd, byte_length, backend_error.data(),
          backend_error.size())) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  backend_error.data());
    return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_get_clipboard_uri_list_v1(
    plainroot_toolkit_application *application, uint32_t timeout_ms,
    const char **uris, size_t *length, char *error_buffer, size_t error_buffer_size) {
  if (!application) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!plainroot::toolkit::on_owner_thread(application)) return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;
  return plainroot_wayland_display_get_clipboard_uri_list_v1(
      application->display, timeout_ms, uris, length, error_buffer, error_buffer_size)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_clipboard_uri_list_v1(
    plainroot_toolkit_application *application, const char *uris, size_t length,
    char *error_buffer, size_t error_buffer_size) {
  if (!application) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!plainroot::toolkit::on_owner_thread(application)) return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;
  return plainroot_wayland_display_set_clipboard_uri_list_v1(
      application->display, uris, length, error_buffer, error_buffer_size)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
}

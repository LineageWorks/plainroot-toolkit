#pragma once

#include <lattice/gfx/vulkan.h>
#include <lattice/toolkit/toolkit.h>
#include <lattice/wayland/wayland.h>

#include <memory>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct lattice_toolkit_window {
  lattice_toolkit_application *application = nullptr;
  lattice_wayland_window *wayland_window = nullptr;
  lattice_gfx_vulkan_renderer *renderer = nullptr;
  lattice_render_command_list_v2 *commands = nullptr;
  lattice_ui_context *ui_context = nullptr;
  lattice_toolkit_window_close_fn close_requested = nullptr;
  lattice_toolkit_window_ready_fn ready_callback = nullptr;
  void *user_data = nullptr;
  void *ready_user_data = nullptr;
  std::string title;
  std::string app_id;
  uint64_t id = 0;
  uint64_t generation = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t minimum_width = 0;
  uint32_t minimum_height = 0;
  float scale = 1.0F;
  float clear_color[4]{};
  float pointer_x = 0.0F;
  float pointer_y = 0.0F;
  bool pointer_button_down = false;
  bool configured = false;
  bool ready_callback_called = false;
  bool keyboard_focused = false;
  bool close_request_received = false;
  bool close_deferred = false;
  bool closed = false;
  bool frame_pending = false;
  bool dirty = true;

  ~lattice_toolkit_window();
};

struct lattice_toolkit_posted_task {
  lattice_toolkit_application_task_fn callback = nullptr;
  lattice_toolkit_application_task_destroy_fn destroy = nullptr;
  void *user_data = nullptr;
};

struct lattice_toolkit_application {
  lattice_wayland_display *display = nullptr;
  std::vector<std::unique_ptr<lattice_toolkit_window>> windows;
  bool running = false;
  bool dispatching = false;
  bool quit_requested = false;
  std::thread::id owner_thread;
  std::mutex posted_tasks_mutex;
  std::deque<lattice_toolkit_posted_task> posted_tasks;

  ~lattice_toolkit_application();
};

namespace lattice::toolkit {

void set_error(char *buffer, size_t size, const char *message);
bool on_owner_thread(const lattice_toolkit_application *application);
lattice_toolkit_result_v1
dispatch_events(lattice_toolkit_application *application,
                int timeout_milliseconds, char *error_buffer,
                size_t error_buffer_size);
lattice_toolkit_result_v1
process_event(lattice_toolkit_application *application,
              const lattice_wayland_event_v1 &event, char *error_buffer,
              size_t error_buffer_size);
lattice_toolkit_result_v1
initialize_window_renderer(lattice_toolkit_window *window, char *error_buffer,
                           size_t error_buffer_size);
lattice_toolkit_result_v1 refresh_window_ui(lattice_toolkit_window *window,
                                            char *error_buffer,
                                            size_t error_buffer_size);
lattice_toolkit_result_v1 draw_window(lattice_toolkit_window *window,
                                      char *error_buffer,
                                      size_t error_buffer_size);
void close_window_backend(lattice_toolkit_window *window);
void finalize_deferred_closes(lattice_toolkit_application *application);
void run_posted_tasks(lattice_toolkit_application *application) noexcept;

} // namespace lattice::toolkit

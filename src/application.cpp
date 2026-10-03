#include "internal.hpp"

#include <array>
#include <cstdio>
#include <new>
#include <utility>

namespace lattice::toolkit {

void set_error(char *buffer, size_t size, const char *message) {
  if (buffer == nullptr || size == 0)
    return;
  std::snprintf(buffer, size, "%s",
                message == nullptr ? "unknown error" : message);
}

bool on_owner_thread(const lattice_toolkit_application *application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}

} // namespace lattice::toolkit

lattice_toolkit_window::~lattice_toolkit_window() {
  lattice::toolkit::close_window_backend(this);
}

lattice_toolkit_application::~lattice_toolkit_application() {
  std::deque<lattice_toolkit_posted_task> pending;
  {
    std::lock_guard lock(posted_tasks_mutex);
    pending.swap(posted_tasks);
  }
  for (const auto &task : pending) {
    if (task.destroy == nullptr) continue;
    try {
      task.destroy(task.user_data);
    } catch (...) {
    }
  }
  windows.clear();
  if (display != nullptr) {
    lattice_wayland_display_destroy(display);
    display = nullptr;
  }
}

extern "C" uint32_t lattice_toolkit_abi_version(void) {
  return LATTICE_TOOLKIT_ABI_VERSION;
}

extern "C" lattice_toolkit_application *lattice_toolkit_application_create_v1(
    const lattice_toolkit_application_options_v1 *options, char *error_buffer,
    size_t error_buffer_size) {
  if (options == nullptr || options->struct_size < sizeof(*options)) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "invalid application options");
    return nullptr;
  }
  try {
    auto application = std::make_unique<lattice_toolkit_application>();
    application->owner_thread = std::this_thread::get_id();
    lattice_wayland_display_options_v1 display_options{};
    display_options.struct_size = sizeof(display_options);
    display_options.display_name = options->display_name;
    std::array<char, 512> message{};
    if (!lattice_wayland_display_create(&display_options, &application->display,
                                        message.data(), message.size())) {
      lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
      return nullptr;
    }
    return application.release();
  } catch (const std::bad_alloc &) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "out of memory creating the application");
    return nullptr;
  } catch (...) {
    lattice::toolkit::set_error(error_buffer, error_buffer_size,
                                "unexpected error creating the application");
    return nullptr;
  }
}

extern "C" void
lattice_toolkit_application_destroy(lattice_toolkit_application *application) {
  if (application == nullptr || application->running ||
      application->dispatching ||
      !lattice::toolkit::on_owner_thread(application))
    return;
  delete application;
}

extern "C" lattice_toolkit_result_v1
lattice_toolkit_application_run_v1(lattice_toolkit_application *application,
                                   char *error_buffer,
                                   size_t error_buffer_size) {
  if (!lattice::toolkit::on_owner_thread(application) || application->running)
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  application->running = true;
  struct RunningGuard {
    lattice_toolkit_application *application;
    ~RunningGuard() { application->running = false; }
  } guard{application};

  while (!application->quit_requested) {
    bool any_open = false;
    for (const auto &window : application->windows) {
      if (window->closed)
        continue;
      any_open = true;
      if (window->dirty && !window->frame_pending && window->configured) {
        const auto result = lattice::toolkit::draw_window(
            window.get(), error_buffer, error_buffer_size);
        if (result != LATTICE_TOOLKIT_RESULT_OK)
          return result;
      }
    }
    if (!any_open)
      break;
    const auto result = lattice::toolkit::dispatch_events(
        application, 16, error_buffer, error_buffer_size);
    if (result != LATTICE_TOOLKIT_RESULT_OK)
      return result;
  }
  return LATTICE_TOOLKIT_RESULT_OK;
}

extern "C" void
lattice_toolkit_application_quit(lattice_toolkit_application *application) {
  if (lattice::toolkit::on_owner_thread(application))
    application->quit_requested = true;
}

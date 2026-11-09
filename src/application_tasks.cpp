#include "internal.hpp"

#include <cerrno>
#include <new>
#include <unistd.h>
#include <utility>

namespace plainroot::toolkit {

plainroot_toolkit_result_v1 run_posted_tasks(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) noexcept {
  const auto renderer_result = dispatch_renderer_completions(
      application, error_buffer, error_buffer_size);
  if (renderer_result != PLAINROOT_TOOLKIT_RESULT_OK)
    return renderer_result;
  std::deque<plainroot_toolkit_posted_task> tasks;
  {
    std::lock_guard lock(application->posted_tasks_mutex);
    tasks.swap(application->posted_tasks);
  }

  if (tasks.empty()) return PLAINROOT_TOOLKIT_RESULT_OK;

  for (const auto &task : tasks) {
    try {
      task.callback(task.user_data);
    } catch (...) {
      // Keep exceptions from crossing the C callback boundary or stopping the
      // rest of the queued completions.
    }
    if (task.destroy != nullptr) {
      try {
        task.destroy(task.user_data);
      } catch (...) {
      }
    }
  }

  for (const auto &window : application->windows) {
    if (window->closed || !window->configured || window->ui_context == nullptr)
      continue;
    window->ui_refresh_pending = true;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_application_post_v1(
    plainroot_toolkit_application *application,
    plainroot_toolkit_application_task_fn callback, void *user_data,
    plainroot_toolkit_application_task_destroy_fn destroy) {
  if (application == nullptr || callback == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::lock_guard lock(application->posted_tasks_mutex);
    application->posted_tasks.push_back({callback, destroy, user_data});
    if (application->wake_fd >= 0) {
      const uint64_t wake_count = 1;
      ssize_t written;
      do {
        written = write(application->wake_fd, &wake_count, sizeof(wake_count));
      } while (written < 0 && errno == EINTR);
      if (written != static_cast<ssize_t>(sizeof(wake_count)) &&
          !(written < 0 && errno == EAGAIN)) {
        application->posted_tasks.pop_back();
        return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
      }
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

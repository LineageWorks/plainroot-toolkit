#include "internal.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <unistd.h>
#include <utility>

namespace plainroot::toolkit {
namespace {

bool task_dispatch_profile_enabled() {
  const char *value = std::getenv("PLAINROOT_PROFILE_RENDER");
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

}  // namespace

plainroot_toolkit_result_v1 run_posted_tasks(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) noexcept {
  using Clock = std::chrono::steady_clock;
  const bool profile = task_dispatch_profile_enabled();
  const auto renderer_started = profile ? Clock::now() : Clock::time_point{};
  const auto renderer_result = dispatch_renderer_completions(
      application, error_buffer, error_buffer_size);
  const auto renderer_finished = profile ? Clock::now() : Clock::time_point{};
  if (renderer_result != PLAINROOT_TOOLKIT_RESULT_OK)
    return renderer_result;
  std::deque<plainroot_toolkit_posted_task> tasks;
  const auto queue_started = profile ? Clock::now() : Clock::time_point{};
  {
    std::lock_guard lock(application->posted_tasks_mutex);
    tasks.swap(application->posted_tasks);
  }
  const auto queue_finished = profile ? Clock::now() : Clock::time_point{};

  if (tasks.empty()) {
    const double renderer_ms = profile
        ? std::chrono::duration<double, std::milli>(
              renderer_finished - renderer_started).count()
        : 0.0;
    if (profile && renderer_ms >= 2.0) {
      std::fprintf(stderr,
                   "plainroot-toolkit-task-dispatch total_ms=%.3f "
                   "renderer_completions_ms=%.3f queue_swap_ms=%.3f "
                   "callbacks_ms=0.000 window_flags_ms=0.000 "
                   "task_count=0 max_callback_ms=0.000\n",
                   renderer_ms, renderer_ms,
                   std::chrono::duration<double, std::milli>(
                       queue_finished - queue_started).count());
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }

  const auto callbacks_started = profile ? Clock::now() : Clock::time_point{};
  double max_callback_ms = 0.0;
  std::size_t max_callback_index = 0;
  std::size_t callback_index = 0;
  for (const auto &task : tasks) {
    const auto callback_started = profile ? Clock::now() : Clock::time_point{};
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
    if (profile) {
      const double callback_ms = std::chrono::duration<double, std::milli>(
          Clock::now() - callback_started).count();
      if (callback_ms > max_callback_ms) {
        max_callback_ms = callback_ms;
        max_callback_index = callback_index;
      }
    }
    ++callback_index;
  }
  const auto callbacks_finished = profile ? Clock::now() : Clock::time_point{};

  const auto flags_started = profile ? Clock::now() : Clock::time_point{};
  for (const auto &window : application->windows) {
    if (window->closed || !window->configured || window->ui_context == nullptr)
      continue;
    window->ui_refresh_pending = true;
  }
  const auto flags_finished = profile ? Clock::now() : Clock::time_point{};

  if (profile) {
    const double renderer_ms = std::chrono::duration<double, std::milli>(
        renderer_finished - renderer_started).count();
    const double queue_ms = std::chrono::duration<double, std::milli>(
        queue_finished - queue_started).count();
    const double callbacks_ms = std::chrono::duration<double, std::milli>(
        callbacks_finished - callbacks_started).count();
    const double flags_ms = std::chrono::duration<double, std::milli>(
        flags_finished - flags_started).count();
    const double total_ms = renderer_ms + queue_ms + callbacks_ms + flags_ms;
    if (total_ms >= 2.0) {
      std::fprintf(stderr,
                   "plainroot-toolkit-task-dispatch total_ms=%.3f "
                   "renderer_completions_ms=%.3f queue_swap_ms=%.3f "
                   "callbacks_ms=%.3f window_flags_ms=%.3f "
                   "task_count=%zu max_callback_ms=%.3f "
                   "max_callback_index=%zu\n",
                   total_ms, renderer_ms, queue_ms, callbacks_ms, flags_ms,
                   tasks.size(), max_callback_ms, max_callback_index);
    }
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

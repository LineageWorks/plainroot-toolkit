#include "internal.hpp"

#include <new>
#include <utility>

namespace lattice::toolkit {

void run_posted_tasks(lattice_toolkit_application *application) noexcept {
  std::deque<lattice_toolkit_posted_task> tasks;
  {
    std::lock_guard lock(application->posted_tasks_mutex);
    tasks.swap(application->posted_tasks);
  }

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
}

}  // namespace lattice::toolkit

extern "C" lattice_toolkit_result_v1 lattice_toolkit_application_post_v1(
    lattice_toolkit_application *application,
    lattice_toolkit_application_task_fn callback, void *user_data,
    lattice_toolkit_application_task_destroy_fn destroy) {
  if (application == nullptr || callback == nullptr)
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::lock_guard lock(application->posted_tasks_mutex);
    application->posted_tasks.push_back({callback, destroy, user_data});
    return LATTICE_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return LATTICE_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return LATTICE_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

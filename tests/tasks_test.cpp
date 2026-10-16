#include "internal.hpp"

#include <array>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {

struct TaskData {
  plainroot_toolkit_application* application = nullptr;
  std::vector<int>* events = nullptr;
  int value = 0;
  bool post_nested = false;
  bool throw_from_callback = false;
};

bool require(bool condition, const char* description) {
  if (condition) return true;
  std::cerr << "FAIL: " << description << '\n';
  return false;
}

void run_task(void* data) {
  auto& task = *static_cast<TaskData*>(data);
  task.events->push_back(task.value);
  if (task.post_nested) {
    static TaskData nested;
    nested = {task.application, task.events, 30, false, false};
    if (plainroot_toolkit_application_post_v1(task.application, run_task,
                                               &nested, nullptr) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      throw std::runtime_error("unable to post nested test task");
  }
  if (task.throw_from_callback)
    throw std::runtime_error("test callback exception");
}

void destroy_task(void* data) {
  auto& task = *static_cast<TaskData*>(data);
  task.events->push_back(-task.value);
}

}  // namespace

int main() {
  plainroot_toolkit_application application;
  if (!require(plainroot_toolkit_application_post_v1(
                   nullptr, run_task, nullptr, nullptr) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_application_post_v1(
                       &application, nullptr, nullptr, nullptr) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects missing application and callback"))
    return 1;

  std::vector<int> events;
  std::array<TaskData, 3> tasks{{
      {&application, &events, 10, false, false},
      {&application, &events, 20, true, false},
      {&application, &events, 40, false, true},
  }};
  std::thread producer([&] {
    for (auto& task : tasks)
      if (plainroot_toolkit_application_post_v1(
              &application, run_task, &task, destroy_task) !=
          PLAINROOT_TOOLKIT_RESULT_OK)
        events.push_back(-1000);
  });
  producer.join();

  if (!require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   events == std::vector<int>{10, -10, 20, -20, 40, -40},
               "drains cross-thread tasks in queue order and destroys each payload") ||
      !require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   events == std::vector<int>{10, -10, 20, -20, 40, -40, 30},
               "defers tasks posted by a callback until the next drain"))
    return 1;

  if (!require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   events.size() == 7,
               "empty queue drains without repeating callbacks"))
    return 1;
  std::cout << "Toolkit posted task tests passed\n";
  return 0;
}

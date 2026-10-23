#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace plainroot::toolkit_lua_todos {

inline constexpr int64_t kSortByPriority = 0;
inline constexpr int64_t kSortByCreationTime = 1;
inline constexpr int64_t kSortAscending = 0;
inline constexpr int64_t kSortDescending = 1;

template <typename Task>
bool task_sort_less(const Task &left, const Task &right, int64_t sort_by) {
  if (sort_by == kSortByCreationTime) {
    if (left.created_at_unix_seconds != right.created_at_unix_seconds)
      return left.created_at_unix_seconds < right.created_at_unix_seconds;
    if (left.created_at_nanoseconds != right.created_at_nanoseconds)
      return left.created_at_nanoseconds < right.created_at_nanoseconds;
    if (left.priority != right.priority)
      return left.priority < right.priority;
  } else {
    if (left.priority != right.priority)
      return left.priority < right.priority;
    if (left.created_at_unix_seconds != right.created_at_unix_seconds)
      return left.created_at_unix_seconds < right.created_at_unix_seconds;
    if (left.created_at_nanoseconds != right.created_at_nanoseconds)
      return left.created_at_nanoseconds < right.created_at_nanoseconds;
  }
  return left.id < right.id;
}

template <typename Task>
void sort_tasks(std::vector<Task> &tasks, int64_t sort_by,
                int64_t sort_order) {
  const auto ascending = [sort_by](const Task &left, const Task &right) {
    return task_sort_less(left, right, sort_by);
  };
  if (sort_order == kSortDescending) {
    std::stable_sort(tasks.begin(), tasks.end(),
                     [&ascending](const Task &left, const Task &right) {
                       return ascending(right, left);
                     });
  } else {
    std::stable_sort(tasks.begin(), tasks.end(), ascending);
  }
}

} // namespace plainroot::toolkit_lua_todos

#include "task_search.hpp"
#include "task_sort.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

bool check(bool condition, const char *message) {
  if (condition)
    return true;
  std::fprintf(stderr, "task search test failed: %s\n", message);
  return false;
}

} // namespace

int main() {
  using plainroot::toolkit_lua_todos::matches_task_search;
  bool ok = check(matches_task_search("Buy Milk", "", "milk"),
                  "matches title without ASCII case sensitivity") &&
            check(matches_task_search("Plan", "Write a report", "REPORT"),
                  "matches description without ASCII case sensitivity") &&
            check(!matches_task_search("Buy Milk", "Call Sam", "taxi"),
                  "rejects a query absent from both fields") &&
            check(matches_task_search("Buy Milk", "", ""),
                  "an empty query retains every task");

  struct Task {
    uint64_t id;
    int64_t priority;
    int64_t created_at_unix_seconds;
    uint32_t created_at_nanoseconds;
  };
  const std::vector<Task> unsorted{{1, 2, 100, 0}, {2, 0, 300, 0},
                                   {3, 1, 200, 0}, {4, 1, 100, 0}};
  auto priority_ascending = unsorted;
  plainroot::toolkit_lua_todos::sort_tasks(
      priority_ascending,
      plainroot::toolkit_lua_todos::kSortByPriority,
      plainroot::toolkit_lua_todos::kSortAscending);
  ok = check(priority_ascending[0].id == 2 &&
                 priority_ascending[1].id == 4 &&
                 priority_ascending[2].id == 3 &&
                 priority_ascending[3].id == 1,
             "sorts by priority then creation time ascending") && ok;

  auto creation_descending = unsorted;
  plainroot::toolkit_lua_todos::sort_tasks(
      creation_descending,
      plainroot::toolkit_lua_todos::kSortByCreationTime,
      plainroot::toolkit_lua_todos::kSortDescending);
  ok = check(creation_descending[0].id == 2 &&
                 creation_descending[1].id == 3 &&
                 creation_descending[2].id == 1 &&
                 creation_descending[3].id == 4,
             "sorts by creation time descending with deterministic ties") &&
       ok;

  auto creation_ascending = unsorted;
  plainroot::toolkit_lua_todos::sort_tasks(
      creation_ascending,
      plainroot::toolkit_lua_todos::kSortByCreationTime,
      plainroot::toolkit_lua_todos::kSortAscending);
  ok = check(creation_ascending[0].id == 4 &&
                 creation_ascending[1].id == 1 &&
                 creation_ascending[2].id == 3 &&
                 creation_ascending[3].id == 2,
             "sorts by creation time ascending") && ok;

  auto priority_descending = unsorted;
  plainroot::toolkit_lua_todos::sort_tasks(
      priority_descending,
      plainroot::toolkit_lua_todos::kSortByPriority,
      plainroot::toolkit_lua_todos::kSortDescending);
  ok = check(priority_descending[0].id == 1 &&
                 priority_descending[1].id == 3 &&
                 priority_descending[2].id == 4 &&
                 priority_descending[3].id == 2,
             "sorts by priority descending") && ok;
  return ok ? 0 : 1;
}

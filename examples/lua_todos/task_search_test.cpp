#include "task_search.hpp"

#include <cstdio>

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
  return check(matches_task_search("Buy Milk", "", "milk"),
               "matches title without ASCII case sensitivity") &&
                 check(matches_task_search("Plan", "Write a report", "REPORT"),
                       "matches description without ASCII case sensitivity") &&
                 check(!matches_task_search("Buy Milk", "Call Sam", "taxi"),
                       "rejects a query absent from both fields") &&
                 check(matches_task_search("Buy Milk", "", ""),
                       "an empty query retains every task")
             ? 0
             : 1;
}

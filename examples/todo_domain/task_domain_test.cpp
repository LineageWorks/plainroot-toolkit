#include "task_domain.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {

using namespace plainroot::todo;

void require(bool condition, const char* description) {
  if (condition) return;
  std::fprintf(stderr, "Todo rules failed: %s\n", description);
  std::exit(EXIT_FAILURE);
}

std::vector<std::uint64_t> ids(const std::vector<const Task*>& tasks) {
  std::vector<std::uint64_t> result;
  for (const auto* task : tasks) result.push_back(task->id);
  return result;
}

void verify_order_and_filter() {
  const std::vector<Task> tasks{
      {1, false, "Buy Milk", "", 2, 100, 0},
      {2, false, "Plan", "Write a report", 0, 300, 0},
      {3, false, "Call Sam", "MILK delivery", 1, 200, 0},
      {4, false, "משימה عربية", "", 1, 100, 0},
      {5, false, "Recheck", "", 1, 100, 1},
      {6, false, "Review", "", 1, 100, 1},
  };
  require(ids(list_tasks(tasks, "", kSortByPriority, kSortAscending)) ==
              std::vector<std::uint64_t>{2, 4, 5, 6, 3, 1},
          "priority order uses creation time and ID for ties");
  require(ids(list_tasks(tasks, "", kSortByPriority, kSortDescending)) ==
              std::vector<std::uint64_t>{1, 3, 6, 5, 4, 2},
          "descending priority reverses the ordering");
  require(ids(list_tasks(tasks, "", kSortByCreationTime, kSortAscending)) ==
              std::vector<std::uint64_t>{4, 1, 5, 6, 3, 2},
          "creation order includes timestamp precision and deterministic ties");
  require(ids(list_tasks(tasks, "", kSortByCreationTime, kSortDescending)) ==
              std::vector<std::uint64_t>{2, 3, 6, 5, 1, 4},
          "descending creation time reverses the ordering");
  require(ids(list_tasks(tasks, "Milk", kSortByPriority, kSortAscending)) ==
              std::vector<std::uint64_t>{3, 1},
          "search matches title or description with ASCII case folding");
  require(ids(list_tasks(tasks, "عربية", kSortByPriority, kSortAscending)) ==
              std::vector<std::uint64_t>{4},
          "search keeps exact UTF-8 matching for non-ASCII text");
  require(list_tasks(tasks, "taxi", kSortByPriority, kSortAscending).empty(),
          "no matching task is listed");
}

void verify_mutations() {
  constexpr CreationTime created{123, 456};
  const Draft draft{"משימה عربية", "Keep the description", 2};
  std::vector<Task> tasks;
  std::uint64_t next_id = 1;
  const Task original{1, false, "משימה عربية", "Keep the description", 2, 123, 456};
  require(save_task(tasks, next_id, 0, draft, created) == Result::ok &&
              tasks.size() == 1 && tasks.front() == original && next_id == 2,
          "create keeps every field and returns a stable ID");
  require(set_done(tasks, 1, true) == Result::ok, "complete a task");
  const Task updated{1, true, "Updated title", "", 0, 123, 456};
  require(save_task(tasks, next_id, 1, {"Updated title", "", 0}, std::nullopt) == Result::ok &&
              tasks.size() == 1 && tasks.front() == updated && next_id == 2,
          "edit preserves ID, completion and creation time");

  const auto checkpoint = tasks;
  require(save_task(tasks, next_id, 1, {"  ", "", 1}, std::nullopt) == Result::invalid_title,
          "invalid edit returns a field-specific result");
  require(save_task(tasks, next_id, 0, {"Good title", std::string(2049, 'x'), 1}, created) ==
              Result::invalid_description, "description byte limit");
  require(save_task(tasks, next_id, 0, {"Good title", "", 3}, created) == Result::invalid_priority,
          "priority range");
  require(save_task(tasks, next_id, 0, draft, std::nullopt) == Result::creation_time_unavailable,
          "create needs a timestamp supplied by the host");
  require(save_task(tasks, next_id, 9, draft, created) == Result::task_not_found &&
              set_done(tasks, 9, false) == Result::task_not_found &&
              remove_task(tasks, 9) == Result::task_not_found,
          "unknown IDs leave records alone");
  require(tasks == checkpoint && next_id == 2, "rejected operations leave the snapshot intact");

  auto proposed = tasks;
  auto proposed_id = next_id;
  require(save_task(proposed, proposed_id, 0, draft, created) == Result::ok,
          "prepare a candidate snapshot for a host transaction");
  require(tasks == checkpoint && next_id == 2, "discarding an uncommitted candidate leaves state intact");
  auto reloaded = checkpoint;
  auto reloaded_id = next_id;
  require(save_task(reloaded, reloaded_id, 0, draft, created) == Result::ok &&
              reloaded == proposed && reloaded_id == proposed_id,
          "a reconstructed snapshot resumes with the same record and allocator");
  auto exhausted = std::numeric_limits<std::uint64_t>::max();
  require(save_task(tasks, exhausted, 0, draft, created) == Result::id_exhausted,
          "ID allocation never wraps");
  std::uint64_t collision = 1;
  require(save_task(tasks, collision, 0, draft, created) == Result::id_exhausted && collision == 1,
          "a stale allocator cannot duplicate an existing ID");

  while (tasks.size() < kMaximumTasks)
    require(save_task(tasks, next_id, 0, draft, created) == Result::ok, "fill a slot");
  require(save_task(tasks, next_id, 0, draft, created) == Result::limit_reached && next_id == 51,
          "a full list refuses the next create without taking its ID");
  require(save_task(tasks, next_id, 1, draft, std::nullopt) == Result::ok &&
              remove_task(tasks, 2) == Result::ok &&
              save_task(tasks, next_id, 0, draft, created) == Result::ok && tasks.back().id == 51,
          "a full list permits edits and a removed ID is never reused");
}

}  // namespace

int main() {
  require(!validate_title("ab").valid() && validate_title("abc").valid(), "minimum title length");
  require(validate_title(std::string(80, 'a')).valid() &&
              !validate_title(std::string(81, 'a')).valid(), "maximum title length");
  std::string multibyte;
  for (int i = 0; i < 64; ++i) multibyte += "😀";
  require(validate_title(multibyte).valid() && !validate_title(multibyte + "😀").valid(),
          "title byte limit is independent of the code point limit");
  require(validate_description(std::string(2048, 'x')).valid(), "description accepts its exact limit");
  verify_order_and_filter();
  verify_mutations();
  std::puts("Todo validation, ordering and snapshot mutations: ok");
}

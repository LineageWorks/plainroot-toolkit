#include "task_domain.hpp"

#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

namespace plainroot::todo {
namespace {

std::string ascii_lowercase(std::string_view value) {
  std::string result(value);
  for (char& character : result) {
    if (character >= 'A' && character <= 'Z')
      character = static_cast<char>(character - 'A' + 'a');
  }
  return result;
}

bool matches_folded_query(std::string_view title, std::string_view description,
                          const std::string& folded) {
  return folded.empty() || ascii_lowercase(title).find(folded) != std::string::npos ||
         ascii_lowercase(description).find(folded) != std::string::npos;
}

}  // namespace

validation::ValidationResult validate_title(std::string_view title) {
  return validation::Validators::Text::with(title)
      .isNotBlank()
      .hasLength(3, kMaximumTitleCharacters)
      .hasMaximumBytes(kMaximumTitleBytes)
      .validate("title");
}

validation::ValidationResult validate_description(std::string_view description) {
  return validation::Validators::Text::with(description)
      .hasMaximumBytes(kMaximumDescriptionBytes)
      .validate("description");
}

bool valid_priority(std::int64_t priority) {
  return priority >= 0 && priority <= 2;
}

Result save_task(std::vector<Task>& tasks, std::uint64_t& next_id,
                 std::uint64_t editing_id, const Draft& draft,
                 std::optional<CreationTime> created_at) {
  if (!validate_title(draft.title).valid()) return Result::invalid_title;
  if (!validate_description(draft.description).valid()) return Result::invalid_description;
  if (!valid_priority(draft.priority)) return Result::invalid_priority;

  if (editing_id != 0) {
    auto task = std::ranges::find(tasks, editing_id, &Task::id);
    if (task == tasks.end()) return Result::task_not_found;
    std::string title(draft.title);
    std::string description(draft.description);
    task->title = std::move(title);
    task->description = std::move(description);
    task->priority = draft.priority;
    return Result::ok;
  }

  if (tasks.size() >= kMaximumTasks) return Result::limit_reached;
  if (next_id == 0 || next_id == std::numeric_limits<std::uint64_t>::max() ||
      std::ranges::find(tasks, next_id, &Task::id) != tasks.end())
    return Result::id_exhausted;
  if (!created_at) return Result::creation_time_unavailable;
  tasks.push_back({next_id, false, std::string(draft.title),
                   std::string(draft.description), draft.priority,
                   created_at->unix_seconds, created_at->nanoseconds});
  ++next_id;
  return Result::ok;
}

Result set_done(std::vector<Task>& tasks, std::uint64_t id, bool done) {
  auto task = std::ranges::find(tasks, id, &Task::id);
  if (task == tasks.end()) return Result::task_not_found;
  task->done = done;
  return Result::ok;
}

Result remove_task(std::vector<Task>& tasks, std::uint64_t id) {
  auto task = std::ranges::find(tasks, id, &Task::id);
  if (task == tasks.end()) return Result::task_not_found;
  tasks.erase(task);
  return Result::ok;
}

bool matches_task_search(std::string_view title, std::string_view description,
                         std::string_view query) {
  return matches_folded_query(title, description, ascii_lowercase(query));
}

std::vector<const Task*> list_tasks(const std::vector<Task>& tasks,
                                   std::string_view query, std::int64_t sort_by,
                                   std::int64_t sort_order) {
  const auto folded = ascii_lowercase(query);
  std::vector<const Task*> visible;
  visible.reserve(tasks.size());
  for (const auto& task : tasks)
    if (matches_folded_query(task.title, task.description, folded)) visible.push_back(&task);

  auto key = [sort_by](const Task& t) {
    if (sort_by == kSortByCreationTime)
      return std::tuple(t.created_at_unix_seconds,
                        static_cast<std::int64_t>(t.created_at_nanoseconds), t.priority, t.id);
    return std::tuple(t.priority, t.created_at_unix_seconds,
                      static_cast<std::int64_t>(t.created_at_nanoseconds), t.id);
  };
  std::ranges::stable_sort(visible, [sort_order, &key](const Task* left, const Task* right) {
    return sort_order == kSortDescending ? key(*right) < key(*left) : key(*left) < key(*right);
  });
  return visible;
}

}  // namespace plainroot::todo

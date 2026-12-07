#pragma once

#include <plainroot/validation/validation.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::todo {

inline constexpr std::size_t kMaximumTasks = 50;
inline constexpr std::uint32_t kMaximumTitleBytes = 256;
inline constexpr std::uint32_t kMaximumTitleCharacters = 80;
inline constexpr std::uint32_t kMaximumDescriptionBytes = 2048;
inline constexpr std::int64_t kSortByPriority = 0;
inline constexpr std::int64_t kSortByCreationTime = 1;
inline constexpr std::int64_t kSortAscending = 0;
inline constexpr std::int64_t kSortDescending = 1;

struct Task {
  std::uint64_t id = 0;
  bool done = false;
  std::string title;
  std::string description;
  std::int64_t priority = 1;
  std::int64_t created_at_unix_seconds = 0;
  std::uint32_t created_at_nanoseconds = 0;

  bool operator==(const Task&) const = default;
};

struct Draft {
  std::string_view title;
  std::string_view description;
  std::int64_t priority = 1;
};

struct CreationTime {
  std::int64_t unix_seconds;
  std::uint32_t nanoseconds;
};

enum class Result {
  ok,
  invalid_title,
  invalid_description,
  invalid_priority,
  task_not_found,
  limit_reached,
  id_exhausted,
  creation_time_unavailable,
};

validation::ValidationResult validate_title(std::string_view title);
validation::ValidationResult validate_description(std::string_view description);
bool valid_priority(std::int64_t priority);

// Callers can apply changes to a copy before publishing or persisting it.
// Saving an edit leaves its ID, completion, and creation time intact.
Result save_task(std::vector<Task>& tasks, std::uint64_t& next_id,
                 std::uint64_t editing_id, const Draft& draft,
                 std::optional<CreationTime> created_at);
Result set_done(std::vector<Task>& tasks, std::uint64_t id, bool done);
Result remove_task(std::vector<Task>& tasks, std::uint64_t id);

bool matches_task_search(std::string_view title, std::string_view description,
                         std::string_view query);
// The pointers belong to the caller's snapshot and remain valid until it changes.
std::vector<const Task*> list_tasks(const std::vector<Task>& tasks,
                                   std::string_view query, std::int64_t sort_by,
                                   std::int64_t sort_order);

}  // namespace plainroot::todo

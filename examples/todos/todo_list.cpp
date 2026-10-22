#include "todo_list.hpp"
#include "i18n.hpp"

#include <plainroot/core/datetime.hpp>
#include <plainroot/ui/content.h>
#include <plainroot/validation/validation.hpp>

#include <algorithm>
#include <charconv>
#include <limits>
#include <optional>
#include <string_view>

namespace todos {
namespace {

constexpr uint64_t kMaximumTodos = 50;
constexpr uint32_t kMaximumTitleBytes = 256;
constexpr uint32_t kMaximumDescriptionBytes = 2048;
constexpr uint32_t kMaximumTitleCharacters = 80;
constexpr int64_t kSortByPriority = 0;
constexpr int64_t kSortByCreationTime = 1;
constexpr int64_t kSortAscending = 0;
constexpr int64_t kSortDescending = 1;

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = _("Unable to build the todo list example.");
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget* make_paragraph(plainroot_ui_context* context,
                                    const char* text, uint32_t color_role) {
  if (context == nullptr || text == nullptr) return nullptr;
  auto* widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr) return nullptr;
  if (plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          color_role, 0, nullptr, 0, nullptr, nullptr) !=
      PLAINROOT_UI_RESULT_OK) {
    (void)plainroot_ui_widget_destroy_subtree_v1(widget);
    return nullptr;
  }
  return widget;
}

plainroot_ui_widget* paragraph(plainroot_ui_context* context,
                               const char* text) {
  return make_paragraph(
      context, text, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
}

plainroot_ui_widget* button(plainroot_ui_context* context, const char* text,
                            uint32_t style,
                            plainroot_ui_button_activated_fn activated,
                            void* user_data) {
  auto* result = plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
  if (result == nullptr ||
      plainroot_ui_button_set_style_v1(result, style) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return result;
}

std::string ascii_lowercase(std::string_view value) {
  std::string result(value);
  for (char& character : result) {
    if (character >= 'A' && character <= 'Z')
      character = static_cast<char>(character - 'A' + 'a');
  }
  return result;
}

void replace_placeholder(std::string& text, std::string_view placeholder,
                         std::string_view value) {
  size_t position = 0;
  while ((position = text.find(placeholder, position)) != std::string::npos) {
    text.replace(position, placeholder.size(), value);
    position += value.size();
  }
}

std::string created_at_text(uint64_t unix_seconds) {
  using namespace plainroot::core::datetime;
  if (unix_seconds > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
    return _("Creation time unavailable.");
  TimeZone time_zone;
  ZonedDateTime local;
  const Instant instant{static_cast<int64_t>(unix_seconds), 0};
  if (TimeZone::local(time_zone) != PLAINROOT_CORE_DATETIME_OK ||
      time_zone.to_local(instant, local) != PLAINROOT_CORE_DATETIME_OK)
    return _("Creation time unavailable.");

  const auto& date = local.local.date;
  const auto& time = local.local.time;
  return todos::i18n::format_number(date.year, 4) + "-" +
         todos::i18n::format_number(date.month, 2) + "-" +
         todos::i18n::format_number(date.day, 2) + " " +
         todos::i18n::format_number(time.hour, 2) + ":" +
         todos::i18n::format_number(time.minute, 2) + ":" +
         todos::i18n::format_number(time.second, 2);
}

void append_number(std::string& output, uint64_t number) {
  char buffer[32]{};
  const auto result = std::to_chars(buffer, buffer + sizeof(buffer), number);
  if (result.ec == std::errc{})
    output.append(buffer, static_cast<size_t>(result.ptr - buffer));
}

bool parse_number(std::string_view input, size_t& offset, char delimiter,
                  uint64_t& value) {
  const size_t end = input.find(delimiter, offset);
  if (end == std::string_view::npos || end == offset) return false;
  const auto result = std::from_chars(input.data() + offset,
                                      input.data() + end, value);
  if (result.ec != std::errc{} || result.ptr != input.data() + end)
    return false;
  offset = end + 1;
  return true;
}

bool parse_line_number(std::string_view input, size_t& offset,
                       uint64_t& value) {
  return parse_number(input, offset, '\n', value);
}

std::string encode_todos(const std::vector<TodoListView::Todo>& todos) {
  // The state library stores typed scalar values. This versioned, byte-counted
  // text value gives this example a compact dynamic collection without making
  // the shared state schema depend on todo-specific data structures.
  std::string output("PRTODO2\n");
  append_number(output, todos.size());
  output.push_back('\n');
  for (const auto& todo : todos) {
    append_number(output, todo.id);
    output.push_back(' ');
    append_number(output, static_cast<uint64_t>(todo.priority));
    output.push_back(' ');
    append_number(output, todo.done ? 1 : 0);
    output.push_back(' ');
    append_number(output, todo.created_at_unix_seconds);
    output.push_back(' ');
    append_number(output, todo.title.size());
    output.push_back(' ');
    append_number(output, todo.description.size());
    output.push_back('\n');
    output.append(todo.title);
    output.append(todo.description);
    output.push_back('\n');
  }
  return output;
}

bool decode_todos(std::string_view input,
                  std::vector<TodoListView::Todo>& todos) {
  constexpr std::string_view version = "PRTODO2\n";
  if (!input.starts_with(version)) return false;
  size_t offset = version.size();
  uint64_t count = 0;
  if (!parse_line_number(input, offset, count) || count > kMaximumTodos)
    return false;

  std::vector<TodoListView::Todo> decoded;
  decoded.reserve(static_cast<size_t>(count));
  for (uint64_t index = 0; index < count; ++index) {
    const size_t header_end = input.find('\n', offset);
    if (header_end == std::string_view::npos) return false;
    const auto header = input.substr(offset, header_end - offset);
    size_t header_offset = 0;
    uint64_t id = 0;
    uint64_t priority = 0;
    uint64_t done = 0;
    uint64_t created_at_unix_seconds = 0;
    uint64_t title_size = 0;
    uint64_t description_size = 0;
    if (!parse_number(header, header_offset, ' ', id) ||
        !parse_number(header, header_offset, ' ', priority) ||
        !parse_number(header, header_offset, ' ', done) ||
        !parse_number(header, header_offset, ' ', created_at_unix_seconds) ||
        !parse_number(header, header_offset, ' ', title_size) ||
        header_offset >= header.size())
      return false;
    const auto size_result = std::from_chars(
        header.data() + header_offset, header.data() + header.size(),
        description_size);
    if (size_result.ec != std::errc{} ||
        size_result.ptr != header.data() + header.size() || id == 0 ||
        priority > 2 || done > 1 || title_size > kMaximumTitleBytes ||
        description_size > kMaximumDescriptionBytes)
      return false;
    offset = header_end + 1;
    const uint64_t body_size = title_size + description_size;
    if (body_size > input.size() - offset) return false;
    TodoListView::Todo todo;
    todo.id = id;
    todo.created_at_unix_seconds = created_at_unix_seconds;
    todo.priority = static_cast<int64_t>(priority);
    todo.done = done != 0;
    todo.title.assign(input.data() + offset,
                      static_cast<size_t>(title_size));
    offset += static_cast<size_t>(title_size);
    todo.description.assign(input.data() + offset,
                            static_cast<size_t>(description_size));
    offset += static_cast<size_t>(description_size);
    if (offset >= input.size() || input[offset] != '\n') return false;
    ++offset;
    decoded.push_back(std::move(todo));
  }
  if (offset != input.size()) return false;
  todos = std::move(decoded);
  return true;
}

std::string validation_message(
    const plainroot::validation::ValidationResult& result,
    bool title_field) {
  using plainroot::validation::Issue;
  if (result.status() != PLAINROOT_VALIDATION_OK)
    return title_field ? _("Enter a valid title.")
                       : _("Enter a valid description.");
  size_t count = 0;
  if (result.issue_count(count) != PLAINROOT_VALIDATION_OK || count == 0)
    return title_field ? _("Check the title and try again.")
                       : _("Check the description and try again.");
  Issue issue;
  if (result.issue(0, issue) != PLAINROOT_VALIDATION_OK)
    return title_field ? _("Check the title and try again.")
                       : _("Check the description and try again.");
  if (issue.code == PLAINROOT_VALIDATION_ISSUE_REQUIRED ||
      issue.code == PLAINROOT_VALIDATION_ISSUE_BLANK)
    return _("Enter a title.");
  if (title_field)
    return _("Title must be 3–80 characters and at most 256 bytes.");
  return _("Description must be at most 2048 bytes.");
}

bool get_text(const plainroot::state::Snapshot& snapshot,
              const plainroot::state::Key<std::string>& key,
              std::string& output) {
  std::optional<std::string> value;
  const auto result = snapshot.get(key, value);
  if (result == PLAINROOT_STATE_NOT_SET) {
    output.clear();
    return true;
  }
  if (result != PLAINROOT_STATE_OK || !value) return false;
  output = std::move(*value);
  return true;
}

bool get_unsigned(const plainroot::state::Snapshot& snapshot,
                  const plainroot::state::Key<uint64_t>& key,
                  uint64_t& output) {
  std::optional<uint64_t> value;
  const auto result = snapshot.get(key, value);
  if (result == PLAINROOT_STATE_NOT_SET) {
    output = 0;
    return true;
  }
  if (result != PLAINROOT_STATE_OK || !value) return false;
  output = *value;
  return true;
}

bool get_signed(const plainroot::state::Snapshot& snapshot,
                const plainroot::state::Key<int64_t>& key,
                int64_t& output) {
  std::optional<int64_t> value;
  const auto result = snapshot.get(key, value);
  if (result == PLAINROOT_STATE_NOT_SET) {
    output = 1;
    return true;
  }
  if (result != PLAINROOT_STATE_OK || !value) return false;
  output = *value;
  return true;
}

}  // namespace

void TodoListView::reset_view() noexcept {
  context_ = nullptr;
  dialog_content_ = nullptr;
  form_heading_ = nullptr;
  form_title_field_ = nullptr;
  form_description_field_ = nullptr;
  form_priority_field_ = nullptr;
  form_priority_dropdown_ = nullptr;
  form_title_control_ = nullptr;
  form_description_control_ = nullptr;
  search_field_ = nullptr;
  sort_by_dropdown_ = nullptr;
  sort_order_dropdown_ = nullptr;
  save_button_ = nullptr;
  cancel_button_ = nullptr;
  add_task_button_ = nullptr;
  status_label_ = nullptr;
  form_status_label_ = nullptr;
  empty_label_ = nullptr;
  no_results_label_ = nullptr;
  todo_count_label_ = nullptr;
  todos_container_ = nullptr;
  initializing_list_controls_ = false;
  dialog_open_ = false;
  dialog_save_completed_ = false;
  todo_rows_.clear();
  todo_ids_by_widget_.clear();
}

void TodoListView::set_error(std::string* error,
                                 std::string_view message) const {
  if (error != nullptr) *error = message;
}

bool TodoListView::initialize_state(std::string* error) {
  if (state_.valid()) {
    if (!todos_key_.valid() || !next_id_key_.valid() ||
        !search_query_key_.valid() || !sort_by_key_.valid() ||
        !sort_order_key_.valid()) {
      set_error(error, _("Unable to create todo application state."));
      return false;
    }
    if (form_state_.valid()) return true;
    FormState form;
    form.priority = 1;
    if (write_form(form)) return true;
    set_error(error, _("Unable to initialize todo application state."));
    return false;
  }
  using namespace plainroot::state;
  StoreOptions options{};
  options.maximum_keys = 5;
  options.maximum_text_bytes = 256U * 1024U;
  options.maximum_snapshot_bytes = 512U * 1024U;
  if (Store::create(
          {{"todo.items", PLAINROOT_STATE_VALUE_TEXT},
           {"todo.next_id", PLAINROOT_STATE_VALUE_U64},
           {"list.search_query", PLAINROOT_STATE_VALUE_TEXT},
           {"list.sort_by", PLAINROOT_STATE_VALUE_I64},
           {"list.sort_order", PLAINROOT_STATE_VALUE_I64}},
          state_, options) != PLAINROOT_STATE_OK ||
      state_.key("todo.items", todos_key_) != PLAINROOT_STATE_OK ||
      state_.key("todo.next_id", next_id_key_) != PLAINROOT_STATE_OK ||
      state_.key("list.search_query", search_query_key_) != PLAINROOT_STATE_OK ||
      state_.key("list.sort_by", sort_by_key_) != PLAINROOT_STATE_OK ||
      state_.key("list.sort_order", sort_order_key_) != PLAINROOT_STATE_OK) {
    set_error(error, _("Unable to create todo application state."));
    return false;
  }

  UpdateCallbacks initial{};
  initial.transform = [this](const Snapshot&, Transaction& transaction) {
    const auto empty_todos = encode_todos({});
    Result result = transaction.set_text(todos_key_, empty_todos);
    if (result == PLAINROOT_STATE_OK)
      result = transaction.set(next_id_key_, uint64_t{1});
    if (result == PLAINROOT_STATE_OK)
      result = transaction.set_text(search_query_key_, {});
    if (result == PLAINROOT_STATE_OK)
      result = transaction.set(sort_by_key_, kSortByPriority);
    if (result == PLAINROOT_STATE_OK)
      result = transaction.set(sort_order_key_, kSortAscending);
    return result;
  };
  uint64_t revision = 0;
  if (state_.update(initial, revision) != PLAINROOT_STATE_OK) {
    set_error(error, _("Unable to initialize todo application state."));
    return false;
  }
  FormState form;
  form.priority = 1;
  if (!write_form(form)) {
    set_error(error, _("Unable to initialize todo application state."));
    return false;
  }
  return true;
}

bool TodoListView::append(plainroot_ui_context* context,
                              plainroot_ui_widget* parent,
                              std::string* error) {
  if (context == nullptr || parent == nullptr || !initialize_state(error))
    return false;
  reset_view();
  context_ = context;

  plainroot::state::Snapshot list_settings;
  std::string search_query;
  int64_t sort_by = kSortByPriority;
  int64_t sort_order = kSortAscending;
  if (state_.snapshot(list_settings) != PLAINROOT_STATE_OK ||
      !get_text(list_settings, search_query_key_, search_query) ||
      !get_signed(list_settings, sort_by_key_, sort_by) ||
      !get_signed(list_settings, sort_order_key_, sort_order)) {
    set_error(error, _("Unable to read task list settings."));
    return false;
  }
  sort_by = sort_by == kSortByCreationTime ? kSortByCreationTime
                                           : kSortByPriority;
  sort_order = sort_order == kSortDescending ? kSortDescending
                                              : kSortAscending;

  const char* title = _("Tasks");
  const char* introduction_text =
      _("Create and manage tasks with a title, an optional description, and a priority.");
  auto* heading = label(context_, title, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* introduction = paragraph(context_, introduction_text);
  auto* task_section = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto* task_header = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  form_heading_ = label(context_, _("New task"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* tasks_heading = label(context_, _("Task list"),
                              PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* add_button_alignment = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_CENTER, 1.0F);
  add_task_button_ = button(context_, _("Add task"),
                            PLAINROOT_UI_BUTTON_STYLE_FILLED,
                            add_activated, this);
  dialog_content_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  todo_count_label_ = label(context_, "",
                            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const char* search_label = _("Search tasks");
  const char* search_description =
      _("Search task titles and descriptions.");
  auto* search_form_field = plainroot_ui_form_field_create_v1(
      context_, search_label,
      static_cast<uint32_t>(std::string_view(search_label).size()),
      search_description,
      static_cast<uint32_t>(std::string_view(search_description).size()),
      6.0F, 0.0F);
  const char* search_placeholder = _("Search title or description");
  search_field_ = plainroot_ui_search_field_create_v1(
      context_, search_query.data(), static_cast<uint32_t>(search_query.size()),
      search_placeholder,
      static_cast<uint32_t>(std::string_view(search_placeholder).size()),
      256, 1.0F, search_changed, this);
  auto* sort_controls = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      600.0F, 12.0F, 0.0F);
  const char* sort_by_label = _("Sort by");
  const char* sort_by_description = _("Choose priority or creation time.");
  auto* sort_by_field = plainroot_ui_form_field_create_v1(
      context_, sort_by_label,
      static_cast<uint32_t>(std::string_view(sort_by_label).size()),
      sort_by_description,
      static_cast<uint32_t>(std::string_view(sort_by_description).size()),
      6.0F, 1.0F);
  sort_by_dropdown_ = plainroot_ui_dropdown_create_v1(
      context_, _("Priority"),
      static_cast<uint32_t>(std::string_view(_("Priority")).size()), 1.0F,
      sort_by_changed, this);
  const char* sort_order_label = _("Order");
  const char* sort_order_description = _("Choose ascending or descending order.");
  auto* sort_order_field = plainroot_ui_form_field_create_v1(
      context_, sort_order_label,
      static_cast<uint32_t>(std::string_view(sort_order_label).size()),
      sort_order_description,
      static_cast<uint32_t>(std::string_view(sort_order_description).size()),
      6.0F, 1.0F);
  sort_order_dropdown_ = plainroot_ui_dropdown_create_v1(
      context_, _("Ascending"),
      static_cast<uint32_t>(std::string_view(_("Ascending")).size()), 1.0F,
      sort_order_changed, this);
  empty_label_ = paragraph(context_, _("No tasks yet. Add one above."));
  no_results_label_ = paragraph(context_, _("No tasks match your search."));
  todos_container_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  status_label_ = label(context_, "",
                        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  form_status_label_ = label(context_, "",
                             PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (heading == nullptr || introduction == nullptr || task_section == nullptr ||
      task_header == nullptr || tasks_heading == nullptr ||
      add_button_alignment == nullptr || add_task_button_ == nullptr ||
      dialog_content_ == nullptr || form_heading_ == nullptr ||
      todo_count_label_ == nullptr ||
      search_form_field == nullptr || search_field_ == nullptr ||
      sort_controls == nullptr || sort_by_field == nullptr ||
      sort_by_dropdown_ == nullptr || sort_order_field == nullptr ||
      sort_order_dropdown_ == nullptr || empty_label_ == nullptr ||
      no_results_label_ == nullptr || todos_container_ == nullptr ||
      status_label_ == nullptr || form_status_label_ == nullptr ||
      !add_child(parent, heading, error) ||
      !add_child(parent, introduction, error) ||
      !add_child(parent, task_section, error) ||
      !add_child(task_section, task_header, error) ||
      !add_child(task_header, tasks_heading, error) ||
      !add_child(task_header, add_button_alignment, error) ||
      !add_child(add_button_alignment, add_task_button_, error) ||
      !add_child(task_section, todo_count_label_, error) ||
      !add_child(task_section, search_form_field, error) ||
      !add_child(search_form_field, search_field_, error) ||
      !add_child(task_section, sort_controls, error) ||
      !add_child(sort_controls, sort_by_field, error) ||
      !add_child(sort_by_field, sort_by_dropdown_, error) ||
      !add_child(sort_controls, sort_order_field, error) ||
      !add_child(sort_order_field, sort_order_dropdown_, error) ||
      !add_child(task_section, empty_label_, error) ||
      !add_child(task_section, no_results_label_, error) ||
      !add_child(task_section, status_label_, error) ||
      !add_child(task_section, todos_container_, error) ||
      !add_child(dialog_content_, form_heading_, error) ||
      !add_child(dialog_content_, form_status_label_, error) ||
      !build_form(error))
    return false;

  const char* sort_names[] = {_("Priority"), _("Creation time")};
  for (int32_t index = 0; index < 2; ++index) {
    const char* name = sort_names[index];
    auto* option = plainroot_ui_list_box_option_create_v1(
        context_, name, static_cast<uint32_t>(std::string_view(name).size()),
        index, 0.0F);
    if (!add_child(sort_by_dropdown_, option, error)) return false;
  }
  const char* order_names[] = {_("Ascending"), _("Descending")};
  for (int32_t index = 0; index < 2; ++index) {
    const char* name = order_names[index];
    auto* option = plainroot_ui_list_box_option_create_v1(
        context_, name, static_cast<uint32_t>(std::string_view(name).size()),
        index, 0.0F);
    if (!add_child(sort_order_dropdown_, option, error)) return false;
  }
  initializing_list_controls_ = true;
  const auto sort_by_result = plainroot_ui_dropdown_set_value_v1(
      sort_by_dropdown_, static_cast<int32_t>(sort_by));
  const auto sort_order_result = plainroot_ui_dropdown_set_value_v1(
      sort_order_dropdown_, static_cast<int32_t>(sort_order));
  initializing_list_controls_ = false;
  if (sort_by_result != PLAINROOT_UI_RESULT_OK ||
      sort_order_result != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to initialize task sorting."));
    return false;
  }
  if (!render_todos(error)) return false;
  set_status({});
  return true;
}

bool TodoListView::update_state(
    const std::function<plainroot::state::Result(
        const plainroot::state::Snapshot&,
        plainroot::state::Transaction&)>& transform) {
  plainroot::state::UpdateCallbacks callbacks{};
  callbacks.transform = transform;
  uint64_t revision = 0;
  const auto result = state_.update(callbacks, revision);
  if (result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED)
    return true;
  set_status(_("Unable to update task state."));
  return false;
}

bool TodoListView::read_form(FormState& form) const {
  using namespace plainroot::state;
  FormSnapshot snapshot;
  if (!form_state_.valid() ||
      form_state_.snapshot(snapshot) != PLAINROOT_STATE_OK)
    return false;
  form.priority_error.clear();
  size_t count = 0;
  if (snapshot.field_count(count) != PLAINROOT_STATE_OK) return false;
  bool has_title = false;
  bool has_description = false;
  bool has_priority = false;
  for (size_t index = 0; index < count; ++index) {
    FormFieldSnapshot field;
    if (snapshot.field(index, field) != PLAINROOT_STATE_OK) return false;
    std::string* value = nullptr;
    std::string* error = nullptr;
    if (field.name == "title") {
      value = &form.title;
      error = &form.title_error;
      has_title = true;
    } else if (field.name == "description") {
      value = &form.description;
      error = &form.description_error;
      has_description = true;
    } else if (field.name == "priority") {
      has_priority = true;
      const auto parsed = std::from_chars(
          field.draft.data(), field.draft.data() + field.draft.size(),
          form.priority);
      if (parsed.ec != std::errc{} ||
          parsed.ptr != field.draft.data() + field.draft.size())
        return false;
      if (field.validation_state == PLAINROOT_STATE_FORM_INVALID &&
          !field.diagnostics.empty())
        form.priority_error = field.diagnostics.front().message;
      continue;
    } else {
      continue;
    }
    *value = std::move(field.draft);
    if (field.validation_state == PLAINROOT_STATE_FORM_INVALID &&
        !field.diagnostics.empty())
      *error = field.diagnostics.front().message;
    else
      error->clear();
  }
  form.editing_id = editing_id_;
  return has_title && has_description && has_priority;
}

bool TodoListView::read_todos(std::vector<Todo>& todos) const {
  plainroot::state::Snapshot snapshot;
  if (state_.snapshot(snapshot) != PLAINROOT_STATE_OK) return false;
  std::string document;
  return get_text(snapshot, todos_key_, document) &&
         decode_todos(document, todos);
}

bool TodoListView::write_form(const FormState& form) {
  using namespace plainroot::state;
  const std::string priority = std::to_string(form.priority);
  FormOptions options{};
  options.maximum_fields = 3;
  options.maximum_text_bytes = kMaximumDescriptionBytes;
  options.maximum_total_bytes = 4096;
  options.maximum_diagnostics_per_field = 1;
  const Result result = FormController::create(
      {FormFieldDefinition{"title", form.title,
                           FormValue{std::string(form.title)}},
       FormFieldDefinition{"description", form.description,
                           FormValue{std::string(form.description)}},
       FormFieldDefinition{"priority", priority,
                           FormValue{form.priority}}},
      form_state_, options);
  if (result != PLAINROOT_STATE_OK) return false;
  editing_id_ = form.editing_id;
  return true;
}

bool TodoListView::build_form(std::string* error) {
  FormState form;
  if (!read_form(form)) {
    set_error(error, _("Unable to read the todo form state."));
    return false;
  }

  const char* title_label = _("Title");
  const char* description_label = _("Description");
  const char* priority_label = _("Priority");
  const char* priority_description = _("Choose how urgent this task is.");
  const char* choose_priority = _("Choose a priority");
  auto* title_field = plainroot_ui_form_field_create_v1(
      context_, title_label,
      static_cast<uint32_t>(std::string_view(title_label).size()), nullptr, 0,
      6.0F, 0.0F);
  auto* title_input = plainroot_ui_text_field_create_v1(
      context_, form.title.data(), static_cast<uint32_t>(form.title.size()),
      _("What needs to be done?"),
      static_cast<uint32_t>(std::string_view(_("What needs to be done?"))
                                .size()),
      kMaximumTitleBytes, 0.0F, title_changed, this);
  auto* description_field = plainroot_ui_form_field_create_v1(
      context_, description_label,
      static_cast<uint32_t>(std::string_view(description_label).size()),
      nullptr, 0, 6.0F, 0.0F);
  auto* description_input = plainroot_ui_text_area_create_v1(
      context_, form.description.data(),
      static_cast<uint32_t>(form.description.size()),
      _("Add a few details"),
      static_cast<uint32_t>(std::string_view(_("Add a few details")).size()),
      kMaximumDescriptionBytes, 3, 0.0F, description_changed, this);
  auto* priority_field = plainroot_ui_form_field_create_v1(
      context_, priority_label,
      static_cast<uint32_t>(std::string_view(priority_label).size()),
      priority_description,
      static_cast<uint32_t>(std::string_view(priority_description).size()),
      6.0F, 0.0F);
  auto* dropdown = plainroot_ui_dropdown_create_v1(
      context_, choose_priority,
      static_cast<uint32_t>(std::string_view(choose_priority).size()), 0.0F,
      priority_changed, this);
  auto* actions = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_CENTER, 0.0F);
  auto* action_row = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  save_button_ = button(context_, form.editing_id == 0 ? _("Add") : _("Save"),
                        PLAINROOT_UI_BUTTON_STYLE_FILLED, save_activated, this);
  cancel_button_ = button(context_, _("Cancel"), PLAINROOT_UI_BUTTON_STYLE_TEXT,
                          cancel_activated, this);
  if (title_field == nullptr || title_input == nullptr ||
      description_field == nullptr || description_input == nullptr ||
      priority_field == nullptr || dropdown == nullptr || actions == nullptr ||
      action_row == nullptr || save_button_ == nullptr || cancel_button_ == nullptr ||
      plainroot_ui_form_field_set_error_v1(
          title_field, form.title_error.data(),
          static_cast<uint32_t>(form.title_error.size())) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_form_field_set_error_v1(
          description_field, form.description_error.data(),
          static_cast<uint32_t>(form.description_error.size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_form_field_set_error_v1(
          priority_field, form.priority_error.data(),
          static_cast<uint32_t>(form.priority_error.size())) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(form_title_field_ = title_field, title_input, error) ||
      !add_child(form_description_field_ = description_field,
                 description_input, error) ||
      !add_child(priority_field, dropdown, error)) {
    if (error != nullptr && error->empty())
      *error = _("Unable to build the todo task form.");
    return false;
  }
  form_priority_dropdown_ = dropdown;
  form_priority_field_ = priority_field;
  form_title_control_ = title_input;
  form_description_control_ = description_input;
  const char* priority_names[] = {_("Low"), _("Medium"), _("High")};
  for (int32_t index = 0; index < 3; ++index) {
    const char* name = priority_names[index];
    auto* option = plainroot_ui_list_box_option_create_v1(
        context_, name, static_cast<uint32_t>(std::string_view(name).size()),
        index, 0.0F);
    if (!add_child(dropdown, option, error)) return false;
  }
  if (plainroot_ui_dropdown_set_value_v1(
          dropdown, static_cast<int32_t>(std::clamp<int64_t>(form.priority, 0, 2))) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(action_row, save_button_, error) ||
      !add_child(action_row, cancel_button_, error) ||
      !add_child(actions, action_row, error)) {
    set_error(error, _("Unable to build the todo task form."));
    return false;
  }
  if (!add_child(dialog_content_, title_field, error) ||
      !add_child(dialog_content_, description_field, error) ||
      !add_child(dialog_content_, priority_field, error) ||
      !add_child(dialog_content_, actions, error))
    return false;
  (void)plainroot_ui_widget_set_visible_v1(cancel_button_, 1);
  (void)plainroot_ui_widget_set_text_v1(
      form_heading_, form.editing_id == 0 ? _("New task") : _("Edit task"),
      static_cast<uint32_t>(std::string_view(
          form.editing_id == 0 ? _("New task") : _("Edit task")).size()));
  return true;
}

bool TodoListView::render_todos(std::string* error) {
  if (todos_container_ == nullptr) return false;
  for (auto* row : todo_rows_) {
    if (row == nullptr) continue;
    (void)plainroot_ui_widget_remove_child_v1(todos_container_, row);
    (void)plainroot_ui_widget_destroy_subtree_v1(row);
  }
  todo_rows_.clear();
  todo_ids_by_widget_.clear();

  std::vector<Todo> todos;
  if (!read_todos(todos)) {
    set_error(error, _("Unable to read the todo list state."));
    return false;
  }
  const size_t total_count = todos.size();
  plainroot::state::Snapshot list_settings;
  std::string search_query;
  int64_t sort_by = kSortByPriority;
  int64_t sort_order = kSortAscending;
  if (state_.snapshot(list_settings) != PLAINROOT_STATE_OK ||
      !get_text(list_settings, search_query_key_, search_query) ||
      !get_signed(list_settings, sort_by_key_, sort_by) ||
      !get_signed(list_settings, sort_order_key_, sort_order)) {
    set_error(error, _("Unable to read task list settings."));
    return false;
  }
  const std::string folded_query = ascii_lowercase(search_query);
  if (!folded_query.empty()) {
    std::erase_if(todos, [&folded_query](const Todo& todo) {
      return ascii_lowercase(todo.title).find(folded_query) ==
                 std::string::npos &&
             ascii_lowercase(todo.description).find(folded_query) ==
                 std::string::npos;
    });
  }
  const auto sort_less = [sort_by](const Todo& left, const Todo& right) {
    if (sort_by == kSortByCreationTime) {
      if (left.created_at_unix_seconds != right.created_at_unix_seconds)
        return left.created_at_unix_seconds < right.created_at_unix_seconds;
      if (left.priority != right.priority) return left.priority < right.priority;
    } else {
      if (left.priority != right.priority) return left.priority < right.priority;
      if (left.created_at_unix_seconds != right.created_at_unix_seconds)
        return left.created_at_unix_seconds < right.created_at_unix_seconds;
    }
    return left.id < right.id;
  };
  if (sort_order == kSortDescending) {
    std::stable_sort(todos.begin(), todos.end(),
                     [&sort_less](const Todo& left, const Todo& right) {
                       return sort_less(right, left);
                     });
  } else {
    std::stable_sort(todos.begin(), todos.end(), sort_less);
  }

  const bool has_todos = total_count != 0;
  const bool has_results = !todos.empty();
  if (plainroot_ui_widget_set_visible_v1(empty_label_, !has_todos) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(no_results_label_,
                                          has_todos && !has_results) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(todos_container_, has_results) !=
          PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to update the todo list view."));
    return false;
  }
  std::string count_text = _("Showing %1 of %2 tasks");
  replace_placeholder(count_text, "%1", todos::i18n::format_number(
      static_cast<double>(todos.size())));
  replace_placeholder(count_text, "%2", todos::i18n::format_number(
      static_cast<double>(total_count)));
  if (plainroot_ui_widget_set_text_v1(
          todo_count_label_, count_text.data(),
          static_cast<uint32_t>(count_text.size())) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to update the todo list view."));
    return false;
  }
  for (const auto& todo : todos)
    if (!append_todo_row(todo, error)) return false;
  return true;
}

bool TodoListView::append_todo_row(const Todo& todo, std::string* error) {
  auto* card = plainroot_ui_card_create_v1(
      context_, PLAINROOT_UI_CARD_OUTLINED, 0.0F);
  auto* checkbox = plainroot_ui_checkbox_create_v1(
      context_, todo.title.data(), static_cast<uint32_t>(todo.title.size()),
      todo.done ? 1U : 0U, 0.0F, checked_changed, this);
  const char* description_text = todo.description.empty()
                                    ? _("No description provided.")
                                    : todo.description.c_str();
  auto* description = paragraph(context_, description_text);
  std::string created_text = _("Created: %1");
  replace_placeholder(created_text, "%1",
                       created_at_text(todo.created_at_unix_seconds));
  auto* created_at = label(
      context_, created_text.c_str(), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const char* priority_text = todo.priority == 0
                                  ? _("Low priority")
                                  : todo.priority == 2 ? _("High priority")
                                                       : _("Medium priority");
  auto* priority = label(context_, priority_text,
                         PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* actions = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto* edit = button(context_, _("Edit"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED,
                      edit_activated, this);
  auto* remove = button(context_, _("Remove"), PLAINROOT_UI_BUTTON_STYLE_TEXT,
                        remove_activated, this);
  if (card == nullptr || checkbox == nullptr || description == nullptr ||
      created_at == nullptr || priority == nullptr || actions == nullptr || edit == nullptr ||
      remove == nullptr || !add_child(card, checkbox, error) ||
      !add_child(card, description, error) || !add_child(card, priority, error) ||
      !add_child(card, created_at, error) ||
      !add_child(card, actions, error) || !add_child(actions, edit, error) ||
      !add_child(actions, remove, error) || !add_child(todos_container_, card, error)) {
    if (card != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(card);
    return false;
  }
  todo_rows_.push_back(card);
  todo_ids_by_widget_.emplace(checkbox, todo.id);
  todo_ids_by_widget_.emplace(edit, todo.id);
  todo_ids_by_widget_.emplace(remove, todo.id);
  return true;
}

void TodoListView::title_changed(void* data, plainroot_ui_widget* field) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_text_changed(field, "title", self->form_title_field_);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::description_changed(void* data,
                                           plainroot_ui_widget* field) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_text_changed(field, "description",
                          self->form_description_field_);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::priority_changed(void* data,
                                        plainroot_ui_widget* dropdown) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_priority_changed(dropdown);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::search_changed(void* data, plainroot_ui_widget* field) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr || self->initializing_list_controls_) return;
  try {
    self->on_search_changed(field);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::sort_by_changed(void* data,
                                   plainroot_ui_widget* dropdown) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr || self->initializing_list_controls_) return;
  try {
    self->on_sort_changed(dropdown, self->sort_by_key_);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::sort_order_changed(void* data,
                                      plainroot_ui_widget* dropdown) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr || self->initializing_list_controls_) return;
  try {
    self->on_sort_changed(dropdown, self->sort_order_key_);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::add_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_add();
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::save_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_save();
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::cancel_activated(void* data, plainroot_ui_widget*) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    if (self->dialog_open_ &&
        plainroot_ui_context_dismiss_modal_v1(self->context_) !=
            PLAINROOT_UI_RESULT_OK)
      self->set_status(_("Unable to close the task form."));
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::dialog_dismissed(void* data, uint32_t reason) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_dialog_dismissed(reason);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::checked_changed(void* data,
                                      plainroot_ui_widget* checkbox) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_checked_changed(checkbox);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::edit_activated(void* data, plainroot_ui_widget* button) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_edit(button);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::remove_activated(void* data,
                                        plainroot_ui_widget* button) {
  auto* self = static_cast<TodoListView*>(data);
  if (self == nullptr) return;
  try {
    self->on_remove(button);
  } catch (...) {
    self->set_status(_("Unable to update task state."));
  }
}

void TodoListView::on_text_changed(
    plainroot_ui_widget* field,
    std::string_view form_field_name,
    plainroot_ui_widget* form_field) {
  const char* text = nullptr;
  uint32_t length = 0;
  if (field == nullptr || plainroot_ui_text_field_get_text_v1(
                              field, &text, &length) != PLAINROOT_UI_RESULT_OK)
    return;
  const std::string value(text == nullptr ? "" : text, length);
  uint64_t generation = 0;
  const auto result = form_state_.set_draft(form_field_name, value, generation);
  if (result != PLAINROOT_STATE_OK && result != PLAINROOT_STATE_UNCHANGED) {
    set_status(_("Unable to update task state."));
    return;
  }
  FormState form;
  if (!read_form(form)) {
    set_status(_("Unable to read the todo form state."));
    return;
  }
  const std::string& error = form_field_name == "title"
                                 ? form.title_error
                                 : form.description_error;
  if (form_field != nullptr)
    (void)plainroot_ui_form_field_set_error_v1(
        form_field, error.data(), static_cast<uint32_t>(error.size()));
  set_status({});
}

void TodoListView::on_priority_changed(plainroot_ui_widget* dropdown) {
  int32_t value = 1;
  uint32_t has_value = 0;
  if (dropdown == nullptr ||
      plainroot_ui_dropdown_get_value_v1(dropdown, &value, &has_value) !=
          PLAINROOT_UI_RESULT_OK ||
      has_value == 0 || value < 0 || value > 2)
    return;
  const std::string draft = std::to_string(value);
  uint64_t generation = 0;
  auto result = form_state_.set_draft("priority", draft, generation);
  if (result != PLAINROOT_STATE_OK && result != PLAINROOT_STATE_UNCHANGED) {
    set_status(_("Unable to update task state."));
    return;
  }
  plainroot::state::FormValidationRequest request;
  result = form_state_.begin_validation("priority", request);
  if (result != PLAINROOT_STATE_OK) {
    set_status(_("Unable to update task state."));
    return;
  }
  const auto validation =
      plainroot::validation::Validators::Numbers::with<int64_t>(value)
          .isInRange(0, 2)
          .validate("priority");
  const bool valid = validation.valid();
  std::vector<plainroot::state::FormDiagnostic> diagnostics;
  if (!valid) {
    const std::string message = _("Choose a priority");
    diagnostics.push_back({"invalid_priority", message});
  }
  bool applied = false;
  result = form_state_.complete_validation(
      "priority", request.generation, valid, diagnostics, applied,
      valid ? std::optional<plainroot::state::FormValue>{
                 plainroot::state::FormValue{static_cast<int64_t>(value)}}
            : std::nullopt);
  if (result != PLAINROOT_STATE_OK || !applied) {
    set_status(_("Unable to update task state."));
    return;
  }
  FormState form;
  if (!read_form(form)) {
    set_status(_("Unable to read the todo form state."));
    return;
  }
  (void)plainroot_ui_form_field_set_error_v1(
      form_priority_field_, form.priority_error.data(),
      static_cast<uint32_t>(form.priority_error.size()));
  set_status(valid ? std::string_view{} : std::string_view(_("Choose a priority")));
}

void TodoListView::on_search_changed(plainroot_ui_widget* field) {
  const char* text = nullptr;
  uint32_t length = 0;
  if (field == nullptr || plainroot_ui_text_field_get_text_v1(
                              field, &text, &length) != PLAINROOT_UI_RESULT_OK)
    return;
  const std::string value(text == nullptr ? "" : text, length);
  if (!update_state([this, &value](const plainroot::state::Snapshot&,
                                  plainroot::state::Transaction& tx) {
        return tx.set_text(search_query_key_, value);
      }))
    return;
  std::string error;
  if (!render_todos(&error)) {
    set_status(error);
    return;
  }
  set_status({});
}

void TodoListView::on_sort_changed(
    plainroot_ui_widget* dropdown,
    const plainroot::state::Key<int64_t>& key) {
  int32_t value = 0;
  uint32_t has_value = 0;
  if (dropdown == nullptr ||
      plainroot_ui_dropdown_get_value_v1(dropdown, &value, &has_value) !=
          PLAINROOT_UI_RESULT_OK ||
      has_value == 0 || value < 0 || value > 1)
    return;
  if (!update_state([key, value](const plainroot::state::Snapshot&,
                                plainroot::state::Transaction& tx) {
        return tx.set(key, static_cast<int64_t>(value));
      }))
    return;
  std::string error;
  if (!render_todos(&error)) {
    set_status(error);
    return;
  }
  set_status({});
}

void TodoListView::on_save() {
  FormState form;
  if (!read_form(form)) {
    set_status(_("Unable to read the todo form state."));
    return;
  }

  bool validation_failed = false;
  auto validate_text = [this, &validation_failed](
                           std::string_view field, bool is_title,
                           std::string& error, auto make_validation) {
    plainroot::state::FormValidationRequest request;
    if (form_state_.begin_validation(field, request) != PLAINROOT_STATE_OK) {
      validation_failed = true;
      return false;
    }
    const auto result = make_validation(request.draft);
    const bool valid = result.valid();
    error = valid ? std::string{} : validation_message(result, is_title);
    std::vector<plainroot::state::FormDiagnostic> diagnostics;
    std::optional<plainroot::state::FormValue> parsed_value;
    if (valid) {
      parsed_value = plainroot::state::FormValue{request.draft};
    } else {
      diagnostics.push_back(
          {is_title ? "invalid_title" : "invalid_description", error});
    }
    bool applied = false;
    const auto completion = form_state_.complete_validation(
        field, request.generation, valid, diagnostics, applied, parsed_value);
    if (completion != PLAINROOT_STATE_OK || !applied) {
      validation_failed = true;
      return false;
    }
    return valid;
  };

  std::string title_error;
  std::string description_error;
  const bool title_valid = validate_text(
      "title", true, title_error, [](std::string_view value) {
        return plainroot::validation::Validators::Text::with(value)
            .isNotBlank()
            .hasLength(3, kMaximumTitleCharacters)
            .hasMaximumBytes(kMaximumTitleBytes)
            .validate("title");
      });
  const bool description_valid = validate_text(
      "description", false, description_error,
      [](std::string_view value) {
        return plainroot::validation::Validators::Text::with(value)
            .hasMaximumBytes(kMaximumDescriptionBytes)
            .validate("description");
      });

  plainroot::state::FormValidationRequest priority_request;
  if (form_state_.begin_validation("priority", priority_request) !=
      PLAINROOT_STATE_OK) {
    set_status(_("Unable to update task state."));
    return;
  }
  int64_t priority = 0;
  const auto priority_parse = std::from_chars(
      priority_request.draft.data(),
      priority_request.draft.data() + priority_request.draft.size(), priority);
  const bool priority_parsed =
      priority_parse.ec == std::errc{} &&
      priority_parse.ptr ==
          priority_request.draft.data() + priority_request.draft.size();
  const auto priority_validation = priority_parsed
      ? plainroot::validation::Validators::Numbers::with<int64_t>(priority)
            .isInRange(0, 2)
            .validate("priority")
      : plainroot::validation::Validators::Numbers::with<int64_t>(-1)
            .isInRange(0, 2)
            .validate("priority");
  const bool priority_valid = priority_parsed && priority_validation.valid();
  std::string priority_error =
      priority_valid ? std::string{} : std::string(_("Choose a priority"));
  std::vector<plainroot::state::FormDiagnostic> priority_diagnostics;
  std::optional<plainroot::state::FormValue> parsed_priority;
  if (priority_valid)
    parsed_priority = plainroot::state::FormValue{priority};
  else
    priority_diagnostics.push_back({"invalid_priority", priority_error});
  bool priority_applied = false;
  const auto priority_completion = form_state_.complete_validation(
      "priority", priority_request.generation, priority_valid,
      priority_diagnostics, priority_applied, parsed_priority);
  if (priority_completion != PLAINROOT_STATE_OK || !priority_applied)
    validation_failed = true;

  if (validation_failed) {
    set_status(_("Unable to update task state."));
    return;
  }
  if (!title_valid || !description_valid || !priority_valid) {
    refresh_form_from_state();
    set_status(_("Fix the marked fields before saving."));
    return;
  }

  form.priority = priority;
  bool saved = false;
  bool limit_reached = false;
  bool updated_existing = false;
  const bool update_ok = update_state([this, &form, &saved, &limit_reached,
                                       &updated_existing](
          const plainroot::state::Snapshot& snapshot,
          plainroot::state::Transaction& transaction) {
        std::string document;
        uint64_t next_id = 0;
        std::vector<Todo> todos;
        if (!get_text(snapshot, todos_key_, document) ||
            !get_unsigned(snapshot, next_id_key_, next_id) ||
            !decode_todos(document, todos))
          return PLAINROOT_STATE_CALLBACK_FAILED;
        const auto existing = std::find_if(
            todos.begin(), todos.end(), [&form](const Todo& todo) {
              return todo.id == form.editing_id;
            });
        if (form.editing_id == 0) {
          if (todos.size() >= kMaximumTodos || next_id == 0 ||
              next_id == std::numeric_limits<uint64_t>::max()) {
            limit_reached = true;
            return PLAINROOT_STATE_CALLBACK_FAILED;
          }
          Todo todo;
          todo.id = next_id++;
          plainroot::core::datetime::Instant created_at;
          if (plainroot::core::datetime::now(created_at) !=
                  PLAINROOT_CORE_DATETIME_OK ||
              created_at.unix_seconds < 0)
            return PLAINROOT_STATE_CALLBACK_FAILED;
          todo.created_at_unix_seconds =
              static_cast<uint64_t>(created_at.unix_seconds);
          todo.title = form.title;
          todo.description = form.description;
          todo.priority = std::clamp<int64_t>(form.priority, 0, 2);
          todos.push_back(std::move(todo));
          updated_existing = false;
        } else {
          if (existing == todos.end()) return PLAINROOT_STATE_CALLBACK_FAILED;
          existing->title = form.title;
          existing->description = form.description;
          existing->priority = std::clamp<int64_t>(form.priority, 0, 2);
          updated_existing = true;
        }
        auto result = transaction.set_text(todos_key_, encode_todos(todos));
        if (result == PLAINROOT_STATE_OK && form.editing_id == 0)
          result = transaction.set(next_id_key_, next_id);
        saved = result == PLAINROOT_STATE_OK ||
                result == PLAINROOT_STATE_UNCHANGED;
        return result;
      });

  if (!update_ok || !saved) {
    if (limit_reached)
      set_status(_("The task list can contain up to 50 tasks."));
    return;
  }
  (void)form_state_.accept();
  editing_id_ = 0;
  std::string error;
  const bool rendered = render_todos(&error);
  dialog_save_completed_ = true;
  const auto dismiss_result = plainroot_ui_context_dismiss_modal_v1(context_);
  if (dismiss_result != PLAINROOT_UI_RESULT_OK) {
    dialog_save_completed_ = false;
    set_status(_("Unable to close the task form."));
    return;
  }
  if (!rendered) {
    set_status(error);
    return;
  }
  set_status(updated_existing ? _("Task updated.") : _("Task added."));
}

void TodoListView::on_cancel() {
  const auto result = form_state_.reset();
  if (result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED) {
    editing_id_ = 0;
    refresh_form_from_state();
    set_status(_("Task form canceled."));
  } else {
    set_status(_("Unable to update task state."));
  }
}

void TodoListView::on_add() {
  if (dialog_open_) return;
  FormState form;
  form.priority = 1;
  if (!write_form(form)) {
    set_status(_("Unable to update task state."));
    return;
  }
  refresh_form_from_state();
  open_form_dialog();
}

void TodoListView::open_form_dialog() {
  if (context_ == nullptr || dialog_content_ == nullptr || dialog_open_)
    return;
  plainroot_ui_modal_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.width = 560.0F;
  if (plainroot_ui_context_show_modal_v1(
          context_, dialog_content_, &options, dialog_dismissed, this) !=
      PLAINROOT_UI_RESULT_OK) {
    set_status(_("Unable to open the task form."));
    return;
  }
  dialog_open_ = true;
  set_status({});
}

void TodoListView::on_dialog_dismissed(uint32_t) {
  dialog_open_ = false;
  if (dialog_save_completed_) {
    dialog_save_completed_ = false;
    return;
  }
  on_cancel();
}

void TodoListView::refresh_form_from_state() {
  FormState form;
  if (!read_form(form)) return;
  (void)plainroot_ui_widget_set_text_v1(
      form_title_control_, form.title.data(),
      static_cast<uint32_t>(form.title.size()));
  (void)plainroot_ui_widget_set_text_v1(
      form_description_control_, form.description.data(),
      static_cast<uint32_t>(form.description.size()));
  (void)plainroot_ui_dropdown_set_value_v1(
      form_priority_dropdown_,
      static_cast<int32_t>(std::clamp<int64_t>(form.priority, 0, 2)));
  (void)plainroot_ui_form_field_set_error_v1(
      form_title_field_, form.title_error.data(),
      static_cast<uint32_t>(form.title_error.size()));
  (void)plainroot_ui_form_field_set_error_v1(
      form_description_field_, form.description_error.data(),
      static_cast<uint32_t>(form.description_error.size()));
  (void)plainroot_ui_form_field_set_error_v1(
      form_priority_field_, form.priority_error.data(),
      static_cast<uint32_t>(form.priority_error.size()));
  (void)plainroot_ui_widget_set_visible_v1(cancel_button_, 1);
  const char* button_text = form.editing_id == 0 ? _("Add") : _("Save");
  (void)plainroot_ui_widget_set_text_v1(
      save_button_, button_text,
      static_cast<uint32_t>(std::string_view(button_text).size()));
  const char* heading = form.editing_id == 0 ? _("New task") : _("Edit task");
  (void)plainroot_ui_widget_set_text_v1(
      form_heading_, heading,
      static_cast<uint32_t>(std::string_view(heading).size()));
}

bool TodoListView::mutate_todo(
    uint64_t id, const std::function<void(Todo&)>& mutation) {
  return update_state([this, id, &mutation](
                          const plainroot::state::Snapshot& snapshot,
                          plainroot::state::Transaction& transaction) {
    std::string document;
    std::vector<Todo> todos;
    if (!get_text(snapshot, todos_key_, document) ||
        !decode_todos(document, todos))
      return PLAINROOT_STATE_CALLBACK_FAILED;
    const auto found = std::find_if(
        todos.begin(), todos.end(), [id](const Todo& todo) {
          return todo.id == id;
        });
    if (found == todos.end()) return PLAINROOT_STATE_CALLBACK_FAILED;
    mutation(*found);
    return transaction.set_text(todos_key_, encode_todos(todos));
  });
}

bool TodoListView::remove_todo(uint64_t id) {
  const bool removed = update_state(
      [this, id](const plainroot::state::Snapshot& snapshot,
                 plainroot::state::Transaction& transaction) {
    std::string document;
    std::vector<Todo> todos;
    if (!get_text(snapshot, todos_key_, document) ||
        !decode_todos(document, todos))
      return PLAINROOT_STATE_CALLBACK_FAILED;
    const auto found = std::find_if(
        todos.begin(), todos.end(), [id](const Todo& todo) {
          return todo.id == id;
        });
    if (found == todos.end()) return PLAINROOT_STATE_CALLBACK_FAILED;
    todos.erase(found);
    return transaction.set_text(todos_key_, encode_todos(todos));
  });
  if (removed && editing_id_ == id) {
    FormState empty_form;
    empty_form.priority = 1;
    (void)write_form(empty_form);
    refresh_form_from_state();
  }
  return removed;
}

void TodoListView::on_checked_changed(plainroot_ui_widget* checkbox) {
  const auto found = todo_ids_by_widget_.find(checkbox);
  if (found == todo_ids_by_widget_.end()) return;
  const uint64_t id = found->second;
  uint32_t checked = 0;
  if (plainroot_ui_checkbox_get_checked_v1(checkbox, &checked) !=
      PLAINROOT_UI_RESULT_OK)
    return;
  if (!mutate_todo(id, [checked](Todo& todo) { todo.done = checked != 0; }))
    return;
  std::string error;
  if (!render_todos(&error)) {
    set_status(error);
    return;
  }
  set_status(checked != 0 ? _("Task completed.") : _("Task reopened."));
}

void TodoListView::on_edit(plainroot_ui_widget* button_widget) {
  if (dialog_open_) return;
  const auto found_id = todo_ids_by_widget_.find(button_widget);
  if (found_id == todo_ids_by_widget_.end()) return;
  std::vector<Todo> todos;
  if (!read_todos(todos)) return;
  const auto found = std::find_if(
      todos.begin(), todos.end(), [&found_id](const Todo& todo) {
        return todo.id == found_id->second;
      });
  if (found == todos.end()) return;
  FormState form;
  form.title = found->title;
  form.description = found->description;
  form.priority = found->priority;
  form.editing_id = found->id;
  if (!write_form(form)) return;
  refresh_form_from_state();
  open_form_dialog();
}

void TodoListView::on_remove(plainroot_ui_widget* button_widget) {
  const auto found = todo_ids_by_widget_.find(button_widget);
  if (found == todo_ids_by_widget_.end()) return;
  const uint64_t id = found->second;
  if (!remove_todo(id)) return;
  refresh_form_from_state();
  std::string error;
  if (!render_todos(&error)) {
    set_status(error);
    return;
  }
  set_status(_("Task removed."));
}

void TodoListView::set_status(std::string_view message) {
  const auto update = [message](plainroot_ui_widget* label_widget) {
    if (label_widget == nullptr) return;
    (void)plainroot_ui_widget_set_text_v1(
        label_widget, message.data(), static_cast<uint32_t>(message.size()));
    (void)plainroot_ui_widget_set_visible_v1(
        label_widget, message.empty() ? 0U : 1U);
  };
  update(status_label_);
  update(form_status_label_);
}

}  // namespace todos

#include "../tasks_presentation.hpp"
#include <plainroot/i18n/i18n.h>
#include <plainroot/state/form.hpp>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/toolkit_lua/toolkit_lua.h>
#include <plainroot/ui/widgets.h>
#include <plainroot/validation/validation.hpp>

#include "task_search.hpp"
#include "task_sort.hpp"
#include "resource_paths.hpp"

#include <plainroot/core/datetime.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef LUA_TODOS_MANIFEST_PATH
#define LUA_TODOS_MANIFEST_PATH "examples/lua_todos/application.lua"
#endif

#define _(message)                                                             \
  localized("plainroot-toolkit-lua-todos error", message).c_str()

namespace {

constexpr uint64_t kMaximumTasks = 50;
constexpr uint32_t kMaximumTitleBytes = 256;
constexpr uint32_t kMaximumTitleCharacters = 80;
constexpr uint32_t kMaximumDescriptionBytes = 2048;
constexpr char kTaskTitleBinding[] = "task_title";
constexpr char kTaskDescriptionBinding[] = "task_description";
constexpr char kTaskPriorityBinding[] = "task_priority";
constexpr char kTaskSearchBinding[] = "task_search";
constexpr char kTaskSortByBinding[] = "task_sort_by";
constexpr char kTaskSortOrderBinding[] = "task_sort_order";
constexpr char kTaskSummaryBinding[] = "task_summary";
constexpr char kTaskListStatusBinding[] = "task_list_status";
constexpr char kTaskDialogHeadingBinding[] = "task_dialog_heading";
constexpr char kTaskEditorStatusBinding[] = "task_editor_status";
constexpr char kTaskCollectionName[] = "tasks";
constexpr char kTaskIdArgument[] = "task_id";

struct Task {
  uint64_t id = 0;
  bool done = false;
  std::string title;
  std::string description;
  int64_t priority = 1;
  int64_t created_at_unix_seconds = 0;
  uint32_t created_at_nanoseconds = 0;
};

struct Resources {
  plainroot_ui_context *context = nullptr;
  plainroot_toolkit_application *application = nullptr;
  plainroot_toolkit_window *window = nullptr;
  plainroot_toolkit_lua_application_manifest *manifest = nullptr;
  plainroot_toolkit_lua_view *view = nullptr;
  plainroot_toolkit_lua_view *editor_view = nullptr;
  plainroot::state::FormController editor_form;
  plainroot_ui_widget *editor_host = nullptr;
  std::filesystem::path manifest_root;
  std::unordered_map<std::string, std::filesystem::path> view_paths;
  std::vector<plainroot_toolkit_lua_model_field_definition_v1> task_fields;
  plainroot_toolkit_lua_model_collection_v1 task_collection{};
  std::vector<plainroot_toolkit_lua_route_definition_v1> routes;

  ~Resources() {
    if (context != nullptr)
      (void)plainroot_ui_context_dismiss_modal_v1(context);
    if (view != nullptr) {
      std::array<char, 256> error{};
      (void)plainroot_toolkit_lua_view_destroy_v1(view, error.data(),
                                                  error.size());
    }
    if (editor_view != nullptr) {
      std::array<char, 256> error{};
      (void)plainroot_toolkit_lua_view_destroy_v1(
          editor_view, error.data(), error.size());
    }
    if (manifest != nullptr)
      plainroot_toolkit_lua_application_manifest_release_v1(manifest);
    if (window != nullptr)
      plainroot_toolkit_window_destroy(window);
    if (application != nullptr)
      plainroot_toolkit_application_destroy(application);
    if (context != nullptr)
      plainroot_ui_context_destroy(context);
  }
};

std::string localized(std::string_view context, std::string_view message) {
  const std::string context_string(context);
  const std::string message_string(message);
  const char *translated = plainroot_i18n_pgettext_v1(
      "plainroot-toolkit-lua-todos", context_string.c_str(),
      message_string.c_str());
  return translated == nullptr ? message_string : translated;
}

const char *translate_lua_message(void *, const char *message_utf8,
                                  uint32_t message_length,
                                  const char *context_utf8,
                                  uint32_t context_length,
                                  uint32_t *translated_length) {
  if (message_utf8 == nullptr || context_utf8 == nullptr ||
      translated_length == nullptr)
    return nullptr;
  try {
    thread_local std::string translated_storage;
    translated_storage =
        localized(std::string_view(context_utf8, context_length),
                  std::string_view(message_utf8, message_length));
    if (translated_storage.size() > std::numeric_limits<uint32_t>::max())
      return nullptr;
    *translated_length = static_cast<uint32_t>(translated_storage.size());
    return translated_storage.c_str();
  } catch (...) {
    return nullptr;
  }
}

bool load_manifest_resources(Resources *resources, std::string *error) {
  if (resources == nullptr || resources->manifest == nullptr) return false;
  std::error_code filesystem_error;
  const auto manifest_path =
      std::filesystem::canonical(LUA_TODOS_MANIFEST_PATH, filesystem_error);
  if (filesystem_error) {
    if (error != nullptr) *error = "unable to locate the application manifest";
    return false;
  }
  resources->manifest_root = manifest_path.parent_path();
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_resource_count_v1(
          resources->manifest);
  resources->view_paths.clear();
  resources->view_paths.reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_resource_v1 resource{};
    resource.struct_size = sizeof(resource);
    if (plainroot_toolkit_lua_application_manifest_get_resource_v1(
            resources->manifest, index, &resource) !=
            PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
        resource.resource_type != PLAINROOT_TOOLKIT_LUA_MANIFEST_RESOURCE_VIEW ||
        resource.id_utf8 == nullptr || resource.path_utf8 == nullptr) {
      if (error != nullptr) *error = "invalid manifest view resource";
      return false;
    }
    const std::string id(resource.id_utf8, resource.id_length);
    const std::filesystem::path relative(
        std::string(resource.path_utf8, resource.path_length));
    std::filesystem::path resolved;
    if (!plainroot::toolkit_lua_todos::resolve_file_within_root(
            resources->manifest_root, relative, &resolved, error) ||
        !resources->view_paths.emplace(id, std::move(resolved)).second) {
      if (error != nullptr && error->empty())
        *error = "manifest contains a duplicate view resource";
      return false;
    }
  }
  return true;
}

bool load_manifest_model(Resources *resources, std::string *error) {
  if (resources == nullptr || resources->manifest == nullptr) return false;
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_model_count_v1(
          resources->manifest);
  bool found = false;
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_model_v1 model{};
    model.struct_size = sizeof(model);
    if (plainroot_toolkit_lua_application_manifest_get_model_v1(
            resources->manifest, index, &model) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      if (error != nullptr) *error = "unable to read the task model declaration";
      return false;
    }
    if (model.id_length != sizeof(kTaskCollectionName) - 1 ||
        std::string_view(model.id_utf8, model.id_length) !=
            kTaskCollectionName)
      continue;
    if (model.key_type != PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64 ||
        model.maximum_items != kMaximumTasks) {
      if (error != nullptr)
        *error = "the task model key or size differs from the native host";
      return false;
    }
    constexpr std::string_view expected_fields[]{
        "title", "done", "has_description", "edit_label", "description",
        "priority", "created_at", "standard_priority", "high_priority"};
    if (model.field_count != std::size(expected_fields)) {
      if (error != nullptr)
        *error = "task model fields differ from the native projection";
      return false;
    }
    resources->task_fields.clear();
    resources->task_fields.reserve(model.field_count);
    for (uint32_t field_index = 0; field_index < model.field_count;
         ++field_index) {
      plainroot_toolkit_lua_manifest_model_field_v1 source{};
      source.struct_size = sizeof(source);
      const auto field_name = expected_fields[field_index];
      const auto expected_type = field_name == "done" || field_name == "has_description" ||
          field_name == "standard_priority" || field_name == "high_priority"
          ? PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL : PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
      if (plainroot_toolkit_lua_application_manifest_get_model_field_v1(
              resources->manifest, index, field_index, &source) !=
              PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
          source.value_type != expected_type) {
        if (error != nullptr)
          *error = "task model field type differs from the native projection";
        return false;
      }
      if (source.id_length != expected_fields[field_index].size() ||
          std::string_view(source.id_utf8, source.id_length) !=
              expected_fields[field_index]) {
        if (error != nullptr)
          *error = "task model field order differs from the native projection";
        return false;
      }
      plainroot_toolkit_lua_model_field_definition_v1 field{};
      field.struct_size = sizeof(field);
      field.name_utf8 = source.id_utf8;
      field.name_length = source.id_length;
      field.value_type = source.value_type;
      resources->task_fields.push_back(field);
    }
    resources->task_collection.struct_size =
        sizeof(resources->task_collection);
    resources->task_collection.name_utf8 = model.id_utf8;
    resources->task_collection.name_length = model.id_length;
    resources->task_collection.key_type = model.key_type;
    resources->task_collection.fields = resources->task_fields.data();
    resources->task_collection.field_count =
        static_cast<uint32_t>(resources->task_fields.size());
    found = true;
    break;
  }
  if (!found && error != nullptr) *error = "manifest is missing the task model";
  return found;
}

bool load_manifest_routes(Resources *resources, std::string *error) {
  if (resources == nullptr || resources->manifest == nullptr) return false;
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_route_count_v1(
          resources->manifest);
  resources->routes.clear();
  resources->routes.reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_route_v1 source{};
    source.struct_size = sizeof(source);
    if (plainroot_toolkit_lua_application_manifest_get_route_v1(
            resources->manifest, index, &source) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      if (error != nullptr) *error = "unable to read manifest route declarations";
      return false;
    }
    plainroot_toolkit_lua_route_definition_v1 route{};
    route.struct_size = sizeof(route);
    route.route_id_utf8 = source.id_utf8;
    route.route_id_length = source.id_length;
    resources->routes.push_back(route);
  }
  return true;
}

bool load_application_manifest(Resources *resources, std::string *error) {
  if (resources == nullptr) return false;
  constexpr const char *capability_ids[]{
      "commands.dispatch", "dialogs.present", "forms.validate",
      "models.read", "models.write", "state.read", "state.write"};
  std::array<plainroot_toolkit_lua_capability_definition_v1,
             std::size(capability_ids)> capabilities{};
  for (size_t index = 0; index < capabilities.size(); ++index) {
    capabilities[index].struct_size = sizeof(capabilities[index]);
    capabilities[index].id_utf8 = capability_ids[index];
    capabilities[index].id_length = static_cast<uint32_t>(
        std::char_traits<char>::length(capability_ids[index]));
  }
  plainroot_toolkit_lua_application_manifest_options_v1 options{};
  options.struct_size = sizeof(options);
  options.translate = translate_lua_message;
  options.capabilities = capabilities.data();
  options.capability_count = static_cast<uint32_t>(capabilities.size());
  std::array<char, 512> detail{};
  const auto result = plainroot_toolkit_lua_application_manifest_load_v1(
      LUA_TODOS_MANIFEST_PATH, &options, &resources->manifest,
      detail.data(), detail.size());
  if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    if (error != nullptr)
      *error = detail[0] == '\0' ? "unable to load the application manifest"
                                  : detail.data();
    return false;
  }
  return load_manifest_resources(resources, error) &&
      load_manifest_model(resources, error) &&
      load_manifest_routes(resources, error);
}

bool validate_manifest_views(
    Resources *resources,
    const plainroot_toolkit_lua_view_options_v1 *home_options,
    const plainroot_toolkit_lua_view_options_v1 *editor_options,
    std::string *error) {
  if (resources == nullptr || resources->manifest == nullptr ||
      home_options == nullptr || editor_options == nullptr)
    return false;
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_resource_count_v1(
          resources->manifest);
  std::vector<std::string> resolved_paths;
  std::vector<plainroot_toolkit_lua_manifest_view_source_v1> sources;
  resolved_paths.reserve(count);
  sources.reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_resource_v1 resource{};
    resource.struct_size = sizeof(resource);
    if (plainroot_toolkit_lua_application_manifest_get_resource_v1(
            resources->manifest, index, &resource) !=
            PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
        resource.resource_type != PLAINROOT_TOOLKIT_LUA_MANIFEST_RESOURCE_VIEW)
      return false;
    const std::string id(resource.id_utf8, resource.id_length);
    if (id != "home" && id != "editor") {
      if (error != nullptr)
        *error = "the todo host does not support this manifest view";
      return false;
    }
    const auto path = resources->view_paths.find(id);
    if (path == resources->view_paths.end()) {
      if (error != nullptr) *error = "manifest view resource was not resolved";
      return false;
    }
    resolved_paths.push_back(path->second.string());
    plainroot_toolkit_lua_manifest_view_source_v1 source{};
    source.struct_size = sizeof(source);
    source.resource_id_utf8 = resource.id_utf8;
    source.resource_id_length = resource.id_length;
    source.resolved_path_utf8 = resolved_paths.back().c_str();
    source.view_options = id == "home" ? home_options : editor_options;
    sources.push_back(source);
  }
  std::array<char, 1024> detail{};
  const auto result = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      resources->manifest, resources->context, sources.data(),
      static_cast<uint32_t>(sources.size()), detail.data(), detail.size());
  if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK) return true;
  if (error != nullptr)
    *error = detail[0] == '\0' ? "application view validation failed"
                                : detail.data();
  return false;
}

plainroot_ui_context *create_ui_context(const char *language_tag) {
  plainroot_ui_theme_v3 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v3(PLAINROOT_UI_THEME_DARK, &theme) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;

  plainroot_ui_context_options_v1 options_v1{};
  options_v1.struct_size = sizeof(options_v1);
  options_v1.text_direction =
      plainroot_i18n_get_layout_direction_for_tag_v1(language_tag) ==
              PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
          ? PLAINROOT_UI_TEXT_RTL
          : PLAINROOT_UI_TEXT_LTR;
  options_v1.language = language_tag;
  plainroot_ui_context_options_v2 options_v2{};
  options_v2.struct_size = sizeof(options_v2);
  options_v2.base = options_v1;
  plainroot_ui_context_options_v3 options_v3{};
  options_v3.struct_size = sizeof(options_v3);
  options_v3.base = options_v2;
  options_v3.theme = &theme.base;
  plainroot_ui_context_options_v4 options_v4{};
  options_v4.struct_size = sizeof(options_v4);
  options_v4.base = options_v3;
  options_v4.theme = &theme;

  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language_tag;
  auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0) {
    plainroot_toolkit_font_set_destroy(fonts);
    return nullptr;
  }
  plainroot_ui_context_options_v5 options_v5{};
  options_v5.struct_size = sizeof(options_v5);
  options_v5.base = options_v4;
  auto *context =
      plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options_v5);
  plainroot_toolkit_font_set_destroy(fonts);
  return context;
}

plainroot_toolkit_lua_model_value_v1 model_text(std::string_view value) {
  plainroot_toolkit_lua_model_value_v1 result{};
  result.struct_size = sizeof(result);
  result.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
  result.value.text.data = value.data();
  result.value.text.size = static_cast<uint32_t>(value.size());
  return result;
}

plainroot_toolkit_lua_model_value_v1 model_bool(bool checked) {
  plainroot_toolkit_lua_model_value_v1 result{};
  result.struct_size = sizeof(result);
  result.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL;
  result.value.boolean = checked;
  return result;
}

plainroot_toolkit_lua_model_value_v1 model_u64(uint64_t value) {
  plainroot_toolkit_lua_model_value_v1 result{};
  result.struct_size = sizeof(result);
  result.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
  result.value.u64 = value;
  return result;
}

std::string format_number(double value, uint32_t minimum_digits = 1) {
  std::array<char, 128> buffer{};
  size_t length = 0;
  if (plainroot_i18n_format_number_for_tag_v1(
          nullptr, value, minimum_digits, 0, 0, 0, buffer.data(),
          buffer.size(), &length) == PLAINROOT_I18N_RESULT_OK)
    return std::string(buffer.data(), length);
  std::array<char, 64> fallback{};
  const auto result = std::to_chars(fallback.data(),
                                    fallback.data() + fallback.size(), value,
                                    std::chars_format::general, 6);
  return result.ec == std::errc{} ? std::string(fallback.data(), result.ptr)
                                 : std::string("0");
}

std::string created_at_text(const Task &task) {
  using namespace plainroot::core::datetime;
  TimeZone time_zone;
  ZonedDateTime local;
  const Instant instant{task.created_at_unix_seconds,
                        task.created_at_nanoseconds};
  if (TimeZone::local(time_zone) != PLAINROOT_CORE_DATETIME_OK ||
      time_zone.to_local(instant, local) != PLAINROOT_CORE_DATETIME_OK)
    return localized("Lua tasks creation time",
                     "Creation time unavailable.");

  const auto &date = local.local.date;
  const auto &time = local.local.time;
  const std::string formatted =
      format_number(date.year, 4) + "-" + format_number(date.month, 2) + "-" +
      format_number(date.day, 2) + " " + format_number(time.hour, 2) + ":" +
      format_number(time.minute, 2) + ":" + format_number(time.second, 2);
  std::string label =
      localized("Lua tasks creation time", "Created: %1");
  const auto placeholder = label.find("%1");
  if (placeholder != std::string::npos)
    label.replace(placeholder, 2, formatted);
  return label;
}

enum class ActionKind { add, save, cancel, edit, set_done, remove };

class TasksApplication;

struct PendingAction {
  TasksApplication *owner = nullptr;
  ActionKind kind = ActionKind::save;
  uint64_t task_id = 0;
  bool done = false;
};

struct PendingSearchRefresh {
  TasksApplication *owner = nullptr;
};

void run_pending_action(void *user_data);
void destroy_pending_action(void *user_data);
void run_pending_search_refresh(void *user_data);
void destroy_pending_search_refresh(void *user_data);
void number_changed(void *user_data, const char *binding_id,
                    uint32_t binding_id_length, double value);

class TasksApplication final {
public:
  explicit TasksApplication(Resources *resources) : resources_(resources) {}

  void set_editor_root(plainroot_ui_widget *root) { editor_root_ = root; }

  void refresh_summary() {
    const size_t completed = std::ranges::count(tasks_, true, &Task::done);
    std::string summary = localized("Lua tasks summary", "%1 pending · %2 completed");
    const auto pending = summary.find("%1");
    if (pending != std::string::npos)
      summary.replace(pending, 2, format_number(tasks_.size() - completed));
    const auto done = summary.find("%2");
    if (done != std::string::npos)
      summary.replace(done, 2, format_number(completed));
    std::array<char, 512> error{};
    // Custom documents supplied with --ui may omit this presentation binding.
    (void)plainroot_toolkit_lua_view_set_string_v1(
        resources_->view, kTaskSummaryBinding, sizeof(kTaskSummaryBinding) - 1,
        summary.data(), summary.size(), error.data(), error.size());
  }

  void queue_action(const plainroot_toolkit_lua_action_event_v1 *event) {
    if (event == nullptr || event->action_id_utf8 == nullptr)
      return;
    const std::string_view action(event->action_id_utf8,
                                  event->action_id_length);
    ActionKind kind{};
    uint64_t task_id = 0;
    if (action == "tasks.add") {
      kind = ActionKind::add;
    } else if (action == "tasks.save") {
      kind = ActionKind::save;
    } else if (action == "tasks.cancel") {
      kind = ActionKind::cancel;
    } else if (action == "tasks.edit" || action == "tasks.remove") {
      kind = action == "tasks.edit" ? ActionKind::edit : ActionKind::remove;
      if (!read_task_id(event, task_id)) {
        std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                     _("The task action had invalid arguments."));
        return;
      }
    } else {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                   _("The task action is not supported."));
      return;
    }

    post_action(kind, task_id);
  }

  void post_action(ActionKind kind, uint64_t task_id, bool done = false) {
    auto pending = std::unique_ptr<PendingAction>(
        new (std::nothrow) PendingAction{this, kind, task_id, done});
    if (!pending) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                   _("Unable to queue the task action."));
      return;
    }
    const auto result = plainroot_toolkit_application_post_v1(
        resources_->application, run_pending_action, pending.get(),
        destroy_pending_action);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s (%d)\n",
                   _("Unable to queue the task action."),
                   static_cast<int>(result));
      return;
    }
    (void)pending.release();
  }

  void run(ActionKind kind, uint64_t task_id, bool done) {
    if (kind == ActionKind::add) {
      begin_add();
      return;
    }
    if (kind == ActionKind::save) {
      save_task();
      return;
    }
    if (kind == ActionKind::cancel) {
      cancel_edit();
      return;
    }
    if (kind == ActionKind::edit) {
      begin_edit(task_id);
      return;
    }

    auto candidate = tasks_;
    const auto found = std::find_if(
        candidate.begin(), candidate.end(),
        [task_id](const Task &task) { return task.id == task_id; });
    if (found == candidate.end())
      return;

    std::string feedback;
    if (kind == ActionKind::set_done) {
      found->done = done;
      feedback =
          localized("Lua tasks action feedback",
                    found->done ? "Task marked complete." : "Task reopened.");
    } else {
      candidate.erase(found);
      feedback = candidate.empty()
                     ? localized("Lua tasks empty state",
                                 "No tasks yet. Add one above.")
                     : localized("Lua tasks action feedback", "Task removed.");
    }
    (void)commit_tasks(std::move(candidate), feedback);
  }

  void search_changed(std::string_view query) {
    search_query_.assign(query);
    queue_list_refresh();
  }

  void sort_changed(std::string_view binding_id, double value) {
    if (!std::isfinite(value) || std::floor(value) != value || value < 0.0 ||
        value > 1.0)
      return;
    if (binding_id == kTaskSortByBinding)
      sort_by_ = static_cast<int64_t>(value);
    else if (binding_id == kTaskSortOrderBinding)
      sort_order_ = static_cast<int64_t>(value);
    else
      return;
    queue_list_refresh();
  }

  void queue_list_refresh() {
    if (search_refresh_pending_)
      return;
    auto pending = std::unique_ptr<PendingSearchRefresh>(
        new (std::nothrow) PendingSearchRefresh{this});
    if (!pending) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                   _("Unable to queue task list refresh."));
      return;
    }
    const auto result = plainroot_toolkit_application_post_v1(
        resources_->application, run_pending_search_refresh, pending.get(),
        destroy_pending_search_refresh);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s (%d)\n",
                   _("Unable to queue task list refresh."),
                   static_cast<int>(result));
      return;
    }
    search_refresh_pending_ = true;
    (void)pending.release();
  }

  void refresh_search_results() {
    search_refresh_pending_ = false;
    if (!update_collection(tasks_)) {
      set_list_status(localized("Lua tasks action feedback",
                                "Unable to update the task list."));
      return;
    }
    set_result_status({});
  }

private:
  static bool read_task_id(const plainroot_toolkit_lua_action_event_v1 *event,
                           uint64_t &task_id) {
    if (event->arguments == nullptr)
      return false;
    for (uint32_t index = 0; index < event->argument_count; ++index) {
      const auto &argument = event->arguments[index];
      if (argument.name_utf8 == nullptr ||
          std::string_view(argument.name_utf8, argument.name_length) !=
              kTaskIdArgument)
        continue;
      if (argument.value_type != PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64)
        return false;
      task_id = argument.value.u64;
      return task_id != 0;
    }
    return false;
  }

  bool update_collection(const std::vector<Task> &tasks) {
    std::vector<std::string> edit_labels;
    std::vector<std::string> priority_labels;
    std::vector<std::string> creation_time_labels;
    std::vector<std::array<plainroot_toolkit_lua_model_value_v1, 9>> values;
    std::vector<plainroot_toolkit_lua_model_item_v1> items;
    std::vector<const Task *> visible_tasks;
    for (const auto &task : tasks)
      if (plainroot::toolkit_lua_todos::matches_task_search(
              task.title, task.description, search_query_))
        visible_tasks.push_back(&task);
    const auto sort_less = [this](const Task *left, const Task *right) {
      return plainroot::toolkit_lua_todos::task_sort_less(
          *left, *right, sort_by_);
    };
    if (sort_order_ == plainroot::toolkit_lua_todos::kSortDescending) {
      std::stable_sort(visible_tasks.begin(), visible_tasks.end(),
                       [&sort_less](const Task *left, const Task *right) {
                         return sort_less(right, left);
                       });
    } else {
      std::stable_sort(visible_tasks.begin(), visible_tasks.end(), sort_less);
    }
    const size_t matching_count = visible_tasks.size();
    edit_labels.reserve(matching_count);
    priority_labels.reserve(matching_count);
    creation_time_labels.reserve(matching_count);
    values.reserve(matching_count);
    items.reserve(matching_count);

    for (const auto *task_pointer : visible_tasks) {
      const auto &task = *task_pointer;
      edit_labels.push_back(localized("Lua tasks edit action", "Edit"));
      priority_labels.push_back(localized(
          "Lua tasks priority", task.priority == 0
                                    ? "Low priority"
                                    : task.priority == 2 ? "High priority"
                                                         : "Medium priority"));
      creation_time_labels.push_back(created_at_text(task));
    }
    for (size_t index = 0; index < visible_tasks.size(); ++index) {
      const auto &task = *visible_tasks[index];
      values.push_back({model_text(task.title),
                        model_bool(task.done),
                        model_bool(!task.description.empty()),
                        model_text(edit_labels[index]),
                        model_text(task.description),
                        model_text(priority_labels[index]),
                        model_text(creation_time_labels[index]),
                        model_bool(task.priority != 2),
                        model_bool(task.priority == 2)});
      plainroot_toolkit_lua_model_item_v1 item{};
      item.struct_size = sizeof(item);
      item.key = model_u64(task.id);
      item.fields = values.back().data();
      item.field_count = static_cast<uint32_t>(values.back().size());
      items.push_back(item);
    }

    auto collection = resources_->task_collection;
    collection.items = items.empty() ? nullptr : items.data();
    collection.item_count = static_cast<uint32_t>(items.size());
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_collection_v1(
        resources_->view, &collection, error.data(), error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task list."),
                 error[0] == '\0' ? "unknown toolkit error" : error.data());
    return false;
  }

  bool commit_tasks(std::vector<Task> candidate, std::string_view feedback) {
    if (!update_collection(candidate)) {
      set_list_status(localized("Lua tasks action feedback",
                                "Unable to update the task list."));
      return false;
    }
    tasks_ = std::move(candidate);
    refresh_summary();
    set_result_status(feedback);
    return true;
  }

  void set_result_status(std::string_view feedback) {
    const auto matching_count = std::count_if(
        tasks_.begin(), tasks_.end(), [this](const Task &task) {
          return plainroot::toolkit_lua_todos::matches_task_search(
              task.title, task.description, search_query_);
        });
    if (matching_count != 0) {
      set_list_status(feedback);
    } else if (tasks_.empty()) {
      set_list_status(localized("Lua tasks empty state",
                                "No tasks yet. Add one above."));
    } else {
      set_list_status(localized("Lua tasks search feedback",
                                "No tasks match your search."));
    }
  }

  bool set_title(std::string_view title) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        resources_->editor_view, kTaskTitleBinding,
        static_cast<uint32_t>(sizeof(kTaskTitleBinding) - 1), title.data(),
        static_cast<uint32_t>(title.size()), error.data(), error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task title."), error.data());
    return false;
  }

  bool set_description(std::string_view description) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        resources_->editor_view, kTaskDescriptionBinding,
        static_cast<uint32_t>(sizeof(kTaskDescriptionBinding) - 1),
        description.data(), static_cast<uint32_t>(description.size()),
        error.data(), error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task description."), error.data());
    return false;
  }

  bool set_priority(int64_t priority) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_number_v1(
        resources_->editor_view, kTaskPriorityBinding,
        static_cast<uint32_t>(sizeof(kTaskPriorityBinding) - 1),
        static_cast<double>(priority), error.data(), error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update task priority."), error.data());
    return false;
  }

  bool accept_form() {
    std::array<char, 512> error{};
    uint32_t valid = 0;
    const auto validation = plainroot_toolkit_lua_view_validate_v1(
        resources_->editor_view, &valid, error.data(), error.size());
    if (validation != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to accept the task form."), error.data());
      return false;
    }
    if (valid == 0) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                   _("Unable to accept the task form."));
      return false;
    }
    const auto result = plainroot_toolkit_lua_view_form_accept_v1(
        resources_->editor_view, error.data(), error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to accept the task form."), error.data());
    return false;
  }

  void begin_edit(uint64_t task_id) {
    const auto found = std::find_if(
        tasks_.begin(), tasks_.end(),
        [task_id](const Task &task) { return task.id == task_id; });
    if (found == tasks_.end())
      return;
    std::array<char, 512> error{};
    if (!set_title(found->title))
      return;
    if (!set_description(found->description))
      return;
    if (!set_priority(found->priority))
      return;
    if (plainroot_toolkit_lua_view_reset_validation_v1(
            resources_->editor_view, error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to reset the task form."), error.data());
      return;
    }
    if (!accept_form())
      return;
    editing_task_id_ = task_id;
    if (!set_editor_status({}))
      return;
    const auto heading =
        localized("Lua tasks editor heading", "Edit task");
    if (!set_editor_heading(heading) || !open_editor_dialog())
      return;
    set_list_status(localized("Lua tasks action feedback", "Editing task."));
  }

  void begin_add() {
    if (dialog_open_)
      return;
    editing_task_id_ = 0;
    std::array<char, 512> error{};
    if (plainroot_toolkit_lua_view_reset_validation_v1(
            resources_->editor_view, error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
        !set_title("") || !set_description("") || !set_priority(1)) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to reset the task form."), error.data());
      return;
    }
    if (!set_editor_status({}))
      return;
    const auto heading = localized("Lua tasks add action", "Add task");
    if (!set_editor_heading(heading) || !open_editor_dialog())
      return;
    set_list_status({});
  }

  bool set_editor_heading(std::string_view heading) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        resources_->editor_view, kTaskDialogHeadingBinding,
        static_cast<uint32_t>(sizeof(kTaskDialogHeadingBinding) - 1),
        heading.data(), static_cast<uint32_t>(heading.size()), error.data(),
        error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task editor."), error.data());
    return false;
  }

  bool set_editor_status(std::string_view message) {
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        resources_->editor_view, kTaskEditorStatusBinding,
        static_cast<uint32_t>(sizeof(kTaskEditorStatusBinding) - 1),
        message.data(), static_cast<uint32_t>(message.size()), error.data(),
        error.size());
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return true;
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task editor."), error.data());
    return false;
  }

  bool open_editor_dialog() {
    if (resources_ == nullptr || resources_->context == nullptr ||
        resources_->editor_view == nullptr || dialog_open_)
      return false;
    plainroot_ui_modal_options_v1 options{};
    options.struct_size = sizeof(options);
    options.dismiss_on_escape = 1;
    options.dismiss_on_backdrop = 1;
    options.width = 560.0F;
    options.height = 0.0F;
    if (plainroot_ui_context_show_modal_v1(
            resources_->context, editor_root_, &options, editor_dismissed,
            this) != PLAINROOT_UI_RESULT_OK) {
      set_list_status(localized("plainroot-toolkit-lua-todos error",
                                "Unable to open the task editor."));
      return false;
    }
    (void)plainroot::toolkit::tasks::focus_editor_title(resources_->context, editor_root_);
    (void)plainroot_ui_scroll_area_set_offset_v1(editor_root_, 0, 0);
    dialog_open_ = true;
    return true;
  }

  void cancel_edit() {
    if (!dialog_open_)
      return;
    if (plainroot_ui_context_dismiss_modal_v1(resources_->context) !=
        PLAINROOT_UI_RESULT_OK)
      set_list_status(localized("plainroot-toolkit-lua-todos error",
                                "Unable to close the task editor."));
  }

  void editor_dismissed(uint32_t) {
    dialog_open_ = false;
    std::array<char, 512> error{};
    const auto reset = plainroot_toolkit_lua_view_form_reset_v1(
        resources_->editor_view, error.data(), error.size());
    if (reset != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to reset the task form."), error.data());
      return;
    }
    editing_task_id_ = 0;
    if (!set_title("") || !set_description("") || !set_priority(1))
      return;
    error.fill('\0');
    if (plainroot_toolkit_lua_view_reset_validation_v1(
            resources_->editor_view, error.data(), error.size()) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to reset the task form."), error.data());
      return;
    }
    if (!save_completed_)
      set_result_status(
          localized("Lua tasks action feedback", "Changes canceled."));
    save_completed_ = false;
  }

  void save_task() {
    std::array<char, 512> error{};
    uint32_t valid = 0;
    const auto validation = plainroot_toolkit_lua_view_validate_v1(
        resources_->editor_view, &valid, error.data(), error.size());
    if (validation != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to validate the task title."), error.data());
      (void)set_editor_status(
          localized("plainroot-toolkit-lua-todos error",
                    "Unable to validate the task title."));
      return;
    }
    if (valid == 0)
      return;

    const char *title_data = nullptr;
    uint32_t title_length = 0;
    const auto read_result = plainroot_toolkit_lua_view_get_string_v1(
        resources_->editor_view, kTaskTitleBinding,
        static_cast<uint32_t>(sizeof(kTaskTitleBinding) - 1), &title_data,
        &title_length, error.data(), error.size());
    if (read_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to read the task title."), error.data());
      return;
    }
    const std::string title(title_data == nullptr ? "" : title_data,
                            title_length);
    const char *description_data = nullptr;
    uint32_t description_length = 0;
    const auto description_result = plainroot_toolkit_lua_view_get_string_v1(
        resources_->editor_view, kTaskDescriptionBinding,
        static_cast<uint32_t>(sizeof(kTaskDescriptionBinding) - 1),
        &description_data, &description_length, error.data(), error.size());
    if (description_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to read the task description."), error.data());
      return;
    }
    const std::string description(
        description_data == nullptr ? "" : description_data,
        description_length);
    const auto description_validation =
        plainroot::validation::Validators::Text::with(description)
            .hasMaximumBytes(kMaximumDescriptionBytes)
            .validate("description");
    if (!description_validation.valid()) {
      (void)set_editor_status(localized("Lua tasks description validation",
                                        "Task description is too long."));
      return;
    }
    double priority_number = -1.0;
    const auto priority_read = plainroot_toolkit_lua_view_get_number_v1(
        resources_->editor_view, kTaskPriorityBinding,
        static_cast<uint32_t>(sizeof(kTaskPriorityBinding) - 1),
        &priority_number, error.data(), error.size());
    if (priority_read != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to read task priority."), error.data());
      return;
    }
    const bool priority_integral =
        std::isfinite(priority_number) &&
        std::floor(priority_number) == priority_number &&
        priority_number >= std::numeric_limits<int32_t>::min() &&
        priority_number <= std::numeric_limits<int32_t>::max();
    const int64_t priority = priority_integral
                                 ? static_cast<int64_t>(priority_number)
                                 : -1;
    const auto priority_validation =
        priority_integral
            ? plainroot::validation::Validators::Numbers::with<int64_t>(
                  priority)
                  .isInRange(0, 2)
                  .validate("priority")
            : plainroot::validation::Validators::Numbers::with<int64_t>(-1)
                  .isInRange(0, 2)
                  .validate("priority");
    if (!priority_integral || !priority_validation.valid()) {
      (void)set_editor_status(localized("Lua tasks priority validation",
                                        "Choose a priority."));
      return;
    }
    const auto domain_validation =
        plainroot::validation::Validators::Text::with(title)
            .isNotBlank()
            .hasLength(3, kMaximumTitleCharacters)
            .hasMaximumBytes(kMaximumTitleBytes)
            .validate("title");
    if (!domain_validation.valid()) {
      (void)set_editor_status(localized(
          "Lua tasks title validation",
          "Title must be between 3 and 80 characters."));
      return;
    }
    auto candidate = tasks_;
    std::string feedback;
    if (editing_task_id_ != 0) {
      const auto found = std::find_if(
          candidate.begin(), candidate.end(), [this](const Task &task) {
            return task.id == editing_task_id_;
          });
      if (found == candidate.end()) {
        (void)set_editor_status(localized("Lua tasks action feedback",
                                          "The task is no longer available."));
        return;
      }
      found->title = title;
      found->description = description;
      found->priority = priority;
      feedback = localized("Lua tasks action feedback", "Task updated.");
    } else {
      if (tasks_.size() >= kMaximumTasks) {
        (void)set_editor_status(localized("Lua tasks action feedback",
                                          "You can add up to 50 tasks."));
        return;
      }
      if (next_id_ == 0 || next_id_ == std::numeric_limits<uint64_t>::max()) {
        (void)set_editor_status(localized("Lua tasks action feedback",
                                          "Unable to update the task list."));
        return;
      }
      plainroot::core::datetime::Instant created_at{};
      if (plainroot::core::datetime::now(created_at) !=
          PLAINROOT_CORE_DATETIME_OK) {
        set_list_status(localized("plainroot-toolkit-lua-todos error",
                                  "Unable to record task creation time."));
        return;
      }
      candidate.push_back(Task{next_id_, false, title, description, priority,
                               created_at.unix_seconds,
                               created_at.nanoseconds});
      feedback = localized("Lua tasks action feedback", "Task added.");
    }
    if (!commit_tasks(std::move(candidate), feedback)) {
      (void)set_editor_status(localized("Lua tasks action feedback",
                                        "Unable to update the task list."));
      return;
    }

    if (editing_task_id_ == 0)
      ++next_id_;
    editing_task_id_ = 0;
    save_completed_ = true;
    if (plainroot_ui_context_dismiss_modal_v1(resources_->context) !=
        PLAINROOT_UI_RESULT_OK) {
      save_completed_ = false;
      set_list_status(localized("plainroot-toolkit-lua-todos error",
                                "Unable to close the task editor."));
      return;
    }
    set_result_status(feedback);
  }

  void set_list_status(std::string_view message) {
    if (resources_->view == nullptr)
      return;
    std::array<char, 512> error{};
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        resources_->view, kTaskListStatusBinding,
        static_cast<uint32_t>(sizeof(kTaskListStatusBinding) - 1),
        message.data(), static_cast<uint32_t>(message.size()), error.data(),
        error.size());
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                   _("Unable to update task feedback."), error.data());
  }

  Resources *resources_ = nullptr;
  static void editor_dismissed(void *user_data, uint32_t reason) {
    auto *owner = static_cast<TasksApplication *>(user_data);
    if (owner != nullptr)
      owner->editor_dismissed(reason);
  }
  std::vector<Task> tasks_;
  std::string search_query_;
  uint64_t next_id_ = 1;
  uint64_t editing_task_id_ = 0;
  int64_t sort_by_ = plainroot::toolkit_lua_todos::kSortByPriority;
  int64_t sort_order_ = plainroot::toolkit_lua_todos::kSortAscending;
  bool search_refresh_pending_ = false;
  bool dialog_open_ = false;
  bool save_completed_ = false;
  plainroot_ui_widget *editor_root_ = nullptr;
};

void run_pending_action(void *user_data) {
  auto *action = static_cast<PendingAction *>(user_data);
  if (action == nullptr || action->owner == nullptr)
    return;
  try {
    action->owner->run(action->kind, action->task_id, action->done);
  } catch (const std::exception &exception) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to update the task list."), exception.what());
  } catch (...) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to update the task list."));
  }
}

void destroy_pending_action(void *user_data) {
  delete static_cast<PendingAction *>(user_data);
}

void run_pending_search_refresh(void *user_data) {
  auto *pending = static_cast<PendingSearchRefresh *>(user_data);
  if (pending == nullptr || pending->owner == nullptr)
    return;
  try {
    pending->owner->refresh_search_results();
  } catch (const std::exception &exception) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to refresh search results."), exception.what());
  } catch (...) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to refresh search results."));
  }
}

void destroy_pending_search_refresh(void *user_data) {
  delete static_cast<PendingSearchRefresh *>(user_data);
}

void action_event(void *user_data,
                  const plainroot_toolkit_lua_action_event_v1 *event) {
  auto *owner = static_cast<TasksApplication *>(user_data);
  if (owner == nullptr)
    return;
  try {
    owner->queue_action(event);
  } catch (...) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to queue the task action."));
  }
}

void string_changed(void *user_data, const char *binding_id,
                    uint32_t binding_id_length, const char *value,
                    uint32_t value_length) {
  auto *owner = static_cast<TasksApplication *>(user_data);
  if (owner == nullptr || binding_id == nullptr ||
      (value == nullptr && value_length != 0) ||
      std::string_view(binding_id, binding_id_length) != kTaskSearchBinding)
    return;
  try {
    owner->search_changed(
        std::string_view(value == nullptr ? "" : value, value_length));
  } catch (...) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to queue task list refresh."));
  }
}

void number_changed(void *user_data, const char *binding_id,
                    uint32_t binding_id_length, double value) {
  auto *owner = static_cast<TasksApplication *>(user_data);
  if (owner == nullptr || binding_id == nullptr)
    return;
  try {
    owner->sort_changed(std::string_view(binding_id, binding_id_length), value);
  } catch (...) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to queue task list refresh."));
  }
}

bool create_host_root(Resources &resources, plainroot_ui_widget **host_widget) {
  auto *container = plainroot_ui_box_create_v1(
      resources.context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  if (container == nullptr ||
      plainroot_ui_context_set_root_v1(resources.context, container) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  *host_widget = container;
  return true;
}

} // namespace

int main(int argc, char **argv) {
  std::array<char, 512> error{};
  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  if (plainroot_i18n_initialize_v1(&i18n_options, error.data(), error.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n", error.data());
    return 1;
  }
  if (plainroot_i18n_bind_domain_v1("plainroot-toolkit-lua-todos", nullptr,
                                    error.data(),
                                    error.size()) != PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n", error.data());
    return 1;
  }

  std::string view_override;
  if (argc == 2 && std::string_view(argv[1]) == "--help") {
    const auto usage =
        localized("plainroot-toolkit-lua-todos CLI",
                  "Usage: plainroot-toolkit-lua-todos [--ui FILE]");
    std::puts(usage.c_str());
    return 0;
  }
  if (argc == 3 && std::string_view(argv[1]) == "--ui") {
    view_override = argv[2];
  } else if (argc != 1) {
    const auto usage =
        localized("plainroot-toolkit-lua-todos CLI",
                  "Usage: plainroot-toolkit-lua-todos [--ui FILE]");
    std::fprintf(stderr, "%s\n", usage.c_str());
    return 2;
  }

  const char *language_tag = plainroot_i18n_language_tag_v1();
  if (language_tag == nullptr)
    language_tag = "en";
  Resources resources;
  std::string manifest_error;
  if (!load_application_manifest(&resources, &manifest_error)) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to load the Lua application manifest."),
                 manifest_error.c_str());
    return 1;
  }
  if (!view_override.empty()) {
    std::error_code filesystem_error;
    const auto resolved =
        std::filesystem::canonical(view_override, filesystem_error);
    if (filesystem_error || !std::filesystem::is_regular_file(resolved)) {
      std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                   _("Unable to resolve the requested Lua view file."));
      return 1;
    }
    resources.view_paths["home"] = resolved;
  }
  resources.context = create_ui_context(language_tag);
  if (resources.context == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to create a UI context for the active language."));
    return 1;
  }

  if (!plainroot::toolkit::tasks::apply_styles(resources.context)) {
    std::fprintf(stderr, "%s\n", _("Unable to create the Lua task view."));
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  resources.application = plainroot_toolkit_application_create_v1(
      &application_options, error.data(), error.size());
  if (resources.application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n", error.data());
    return 1;
  }
  if (plainroot_toolkit_application_follow_active_theme_v1(
          resources.application, resources.context, error.data(),
          error.size()) != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to follow the active theme."));

  plainroot_ui_widget *host = nullptr;
  if (!create_host_root(resources, &host)) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to create task-list UI containers."));
    return 1;
  }
  resources.editor_host = plainroot_ui_box_create_v1(
      resources.context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  if (resources.editor_host == nullptr ||
      plainroot_ui_widget_add_child_v1(host, resources.editor_host) !=
          PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to create task-list UI containers."));
    return 1;
  }

  TasksApplication tasks(&resources);
  const char task_id_name[] = "task_id";
  const plainroot_toolkit_lua_action_argument_definition_v1 task_id_argument{
      sizeof(plainroot_toolkit_lua_action_argument_definition_v1), task_id_name,
      sizeof(task_id_name) - 1, PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64};
  const plainroot_toolkit_lua_action_definition_v1 main_action_definitions[]{
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.add", 9,
       nullptr, 0},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.edit", 10,
       &task_id_argument, 1},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.remove", 12,
       &task_id_argument, 1},
  };
  const auto &task_collection = resources.task_collection;
  plainroot_toolkit_lua_view_options_v1 view_options{};
  view_options.struct_size = sizeof(view_options);
  view_options.translate = translate_lua_message;
  view_options.user_data = &tasks;
  view_options.application = resources.application;
  view_options.action_event = action_event;
  view_options.row_edit = [](void *owner, const plainroot_toolkit_lua_row_edit_v1 *edit) {
    if (std::string_view(edit->collection_utf8, edit->collection_length) == kTaskCollectionName &&
        std::string_view(edit->field_utf8, edit->field_length) == "done" &&
        edit->key.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64 &&
        edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL) {
      static_cast<TasksApplication*>(owner)->post_action(
          ActionKind::set_done, edit->key.value.u64, edit->value.value.boolean != 0);
    }
  };
  view_options.action_definitions = main_action_definitions;
  view_options.action_definition_count =
      static_cast<uint32_t>(std::size(main_action_definitions));
  view_options.model_collections = &task_collection;
  view_options.model_collection_count = 1;
  view_options.route_definitions = resources.routes.data();
  view_options.route_definition_count =
      static_cast<uint32_t>(resources.routes.size());

  const plainroot_toolkit_lua_action_definition_v1 editor_action_definitions[]{
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.save", 10,
       nullptr, 0},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.cancel", 12,
       nullptr, 0},
  };
  plainroot_toolkit_lua_view_options_v1 editor_options{};
  editor_options.struct_size = sizeof(editor_options);
  editor_options.translate = translate_lua_message;
  editor_options.user_data = &tasks;
  editor_options.application = resources.application;
  editor_options.action_event = action_event;
  editor_options.action_definitions = editor_action_definitions;
  editor_options.action_definition_count =
      static_cast<uint32_t>(std::size(editor_action_definitions));
  editor_options.route_definitions = resources.routes.data();
  editor_options.route_definition_count =
      static_cast<uint32_t>(resources.routes.size());
  const std::vector<plainroot::state::FormFieldDefinition> editor_form_fields{
      {kTaskTitleBinding, ""},
      {kTaskDescriptionBinding, ""},
  };
  if (plainroot::state::FormController::create(editor_form_fields,
                                               resources.editor_form) !=
      PLAINROOT_STATE_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to create the Lua task editor."));
    return 1;
  }
  editor_options.form_controller = resources.editor_form.native_handle();
  if (!validate_manifest_views(&resources, &view_options, &editor_options,
                               &manifest_error)) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to validate the Lua application views."),
                 manifest_error.c_str());
    return 1;
  }
  const auto home_path = resources.view_paths.find("home");
  const auto editor_path = resources.view_paths.find("editor");
  if (host == nullptr || home_path == resources.view_paths.end() ||
      editor_path == resources.view_paths.end() ||
      plainroot_toolkit_lua_view_create_v1(
          resources.context, host, home_path->second.c_str(), &view_options,
          &resources.view, error.data(), error.size()) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to create the Lua task view."), error.data());
    return 1;
  }
  if (plainroot_toolkit_lua_view_set_string_changed_v1(
          resources.view, string_changed, &tasks, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to observe the search field."), error.data());
    return 1;
  }
  if (plainroot_toolkit_lua_view_set_number_changed_v1(
          resources.view, number_changed, &tasks, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to observe the sorting controls."), error.data());
    return 1;
  }
  if (plainroot_toolkit_lua_view_create_v1(
          resources.context, resources.editor_host, editor_path->second.c_str(),
          &editor_options, &resources.editor_view, error.data(),
          error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s: %s\n",
                 _("Unable to create the Lua task editor."), error.data());
    return 1;
  }
  auto *editor_root =
      plainroot_toolkit_lua_view_get_root_v1(resources.editor_view);
  if (editor_root == nullptr ||
      plainroot_ui_widget_remove_child_v1(resources.editor_host, editor_root) !=
          PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to prepare the task editor dialog."));
    return 1;
  }
  tasks.set_editor_root(editor_root);
  tasks.refresh_summary();

  plainroot_toolkit_lua_manifest_identity_v1 identity{};
  identity.struct_size = sizeof(identity);
  plainroot_toolkit_lua_manifest_window_v1 window{};
  window.struct_size = sizeof(window);
  if (plainroot_toolkit_lua_application_manifest_get_identity_v1(
          resources.manifest, &identity) != PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      plainroot_toolkit_lua_application_manifest_window_count_v1(
          resources.manifest) != 1 ||
      plainroot_toolkit_lua_application_manifest_get_window_v1(
          resources.manifest, 0, &window) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 _("Unable to read the application window declaration."));
    return 1;
  }
  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = window.title_utf8;
  window_options.app_id = identity.id_utf8;
  window_options.initial_width = 1024;
  window_options.initial_height = 720;
  window_options.minimum_width = 320;
  window_options.minimum_height = 320;
  window_options.maximum_width = 1600;
  window_options.maximum_height = 1200;
  window_options.content_max_width = 960.0F;
  window_options.ui_context = resources.context;
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;
  if (plainroot_toolkit_window_create_v1(resources.application, &window_options,
                                         nullptr, nullptr, &resources.window,
                                         error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n", error.data());
    return 1;
  }

  const auto run_result = plainroot_toolkit_application_run_v1(
      resources.application, error.data(), error.size());
  (void)plainroot_ui_context_dismiss_modal_v1(resources.context);
  if (run_result != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-lua-todos: %s\n",
                 error[0] == '\0' ? _("The application stopped unexpectedly.")
                                  : error.data());
    return 1;
  }
  return 0;
}

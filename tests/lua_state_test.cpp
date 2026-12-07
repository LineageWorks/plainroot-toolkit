#include "../examples/tasks_presentation.hpp"
#include <plainroot/ui/text_input.h>

#include "internal.hpp"

#include <plainroot/state/state.h>
#include <plainroot/state/form.h>
#include <plainroot/toolkit_lua/toolkit_lua.h>
#include <plainroot/ui/widgets.h>
#include <plainroot/ui/accessibility.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {

bool require(bool condition, const char *message) {
  if (condition)
    return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

void ignore_row_edit(void *, const plainroot_toolkit_lua_row_edit_v1 *) {}

void ignore_test_action(
    void*, const plainroot_toolkit_lua_action_event_v1*) {}

std::vector<char> load_font() {
  std::vector<std::string> paths;
  if (const char *configured = std::getenv("PLAINROOT_UI_TEST_FONT"))
    paths.emplace_back(configured);
  paths.insert(paths.end(), {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  });
  for (const auto &path : paths) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
      continue;
    std::vector<char> bytes{std::istreambuf_iterator<char>(input),
                            std::istreambuf_iterator<char>()};
    if (!bytes.empty())
      return bytes;
  }
  return {};
}

std::string make_document(const std::string &clean_default,
                          const std::string &dirty_default) {
  return "return { api_version = 1, root = { type = 'column', children = {"
         "{ type = 'text_field', binding = 'display', value = 'doc-name', "
         "accessible_name = 'Display name', "
         "state_key = 'profile.name' },"
         "{ type = 'label', binding = 'display' },"
         "{ type = 'switch', text = 'Enabled', binding = 'enabled', "
         "checked = false, state_key = 'prefs.enabled' },"
         "{ type = 'slider', text = 'Amount', binding = 'amount', min = 0, "
         "max = 10, step = 1, value = 3, state_key = 'prefs.amount' },"
         "{ type = 'text_field', binding = 'local_clean', "
         "accessible_name = 'Local clean', value = '" +
         clean_default + "' },"
         "{ type = 'text_field', binding = 'local_dirty', "
         "accessible_name = 'Local dirty', value = '" +
         dirty_default + "' },"
         "{ type = 'checkbox', text = 'Enabled checkbox', binding = 'enabled', "
         "checked = false, state_key = 'prefs.enabled' }"
         "} } }";
}

std::string make_form_document(const std::string &default_value,
                               const std::string &email_message,
                               const std::string &pattern =
                                   "[^ ]+@[^ ]+[.][^ ]+") {
  return "return { api_version = 1, root = { type = 'column', children = {"
         "{ type = 'form_field', label = 'Email', "
         "description = 'Account contact', binding = 'email', rules = {"
         "{ type = 'required', message = 'Enter an email address' },"
         "{ type = 'nonblank', message = 'Email cannot be blank' },"
         "{ type = 'email', message = '" + email_message + "' },"
         "{ type = 'length', minimum = 6, maximum = 254, "
         "message = 'Email length is invalid' },"
         "{ type = 'max_bytes', maximum = 1024, "
         "message = 'Email is too long' },"
         "{ type = 'pattern', pattern = '" + pattern + "', "
         "message = 'Email format is invalid' }"
         "}, children = { { type = 'text_field', binding = 'email', "
         "value = '" + default_value + "', "
         "accessible_name = 'Email address' } } }"
         "} } }";
}

std::string make_multiline_form_document(std::string_view initial_value) {
  std::string escaped;
  escaped.reserve(initial_value.size());
  for (char character : initial_value) {
    if (character == '\\' || character == '\'') escaped.push_back('\\');
    if (character == '\n') {
      escaped += "\\n";
    } else {
      escaped.push_back(character);
    }
  }
  return "return { api_version = 1, root = { type = 'column', children = {"
         "{ type = 'form_field', label = 'Description', "
         "description = 'Add a few details', binding = 'description', rules = {"
         "{ type = 'max_bytes', maximum = 2048, "
         "message = 'Description is too long' } }, children = { "
         "{ type = 'text_area', binding = 'description', value = '" +
         escaped + "', visible_lines = 4, max_bytes = 2048, "
         "placeholder = 'Add details', accessible_name = 'Description' } } }"
         "} } }";
}

std::string make_dropdown_document() {
  return "return { api_version = 1, root = { type = 'dropdown', "
         "placeholder = 'Choose priority', value = 1, binding = 'priority', "
         "accessible_name = 'Priority', options = {"
         "{ label = 'Low', value = 0 },"
         "{ label = 'Medium', value = 1 },"
         "{ label = 'High', value = 2 }"
         "} } }";
}

std::string make_action_document(uint64_t task_id, const std::string &note,
                                 const std::string &amount_literal,
                                 const std::string &action = "tasks.remove") {
  return "return { api_version = 1, root = { type = 'column', children = {"
         "{ type = 'button', text = 'Remove', action = '" + action + "', "
         "arguments = { task_id = " + std::to_string(task_id) +
         ", note = '" + note + "', force = true, offset = -3, amount = " +
         amount_literal + " } } } } }";
}

std::string make_repeat_document(std::string_view button_text = "Remove") {
  return "return { api_version = 1, root = { type = 'column', children = {"
         "{ type = 'repeat', collection = 'tasks', spacing = 8, template = {"
         "type = 'row', spacing = 8, children = {"
         "{ type = 'label', text = { item = 'title' } },"
         "{ type = 'button', text = '" + std::string(button_text) +
         "', accessible_name = { item = 'title' }, action = 'tasks.remove', "
         "arguments = { task_id = { key = true } } },"
         "{ type = 'image', resource = 'task_art', width = 16, height = 16, decorative = true }"
         "} } } } } }";
}

bool write_file(const std::filesystem::path &path, const std::string &content) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output << content;
  return output.good();
}

bool read_file(const std::filesystem::path &path, std::string *content) {
  if (content == nullptr)
    return false;
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return false;
  *content = std::string(std::istreambuf_iterator<char>(input),
                         std::istreambuf_iterator<char>());
  return input.good() || input.eof();
}

class TemporaryLuaFile {
 public:
  explicit TemporaryLuaFile(std::string_view prefix) {
    const auto suffix = std::chrono::steady_clock::now()
                            .time_since_epoch()
                            .count();
    path_ = std::filesystem::temp_directory_path() /
        (std::string(prefix) + "-" + std::to_string(suffix) + ".lua");
  }

  ~TemporaryLuaFile() {
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }

  const std::filesystem::path &path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
};

struct ManifestLease {
  plainroot_toolkit_lua_application_manifest *manifest = nullptr;
  ~ManifestLease() {
    plainroot_toolkit_lua_application_manifest_release_v1(manifest);
  }
};

std::string make_manifest_document(std::string_view form_field) {
  return "return { manifest_version = 1, "
         "identity = { id = 'org.plainroot.test', "
         "name = { message = 'Test', context = 'Application' }, "
         "version = '1.0.0' }, "
         "resources = { views = { home = 'home.ui.lua' } }, "
         "windows = { { id = 'main', "
         "title = { message = 'Test', context = 'Window' }, "
         "initial_route = 'home' } }, "
         "routes = { { id = 'home', window = 'main', view = 'home' } }, "
         "models = { { id = 'items', key_type = 'u64', maximum_items = 10, "
         "fields = { { id = 'title', type = 'text' } } } }, "
         "forms = { { id = 'editor', view = 'home', fields = { '" +
         std::string(form_field) + "' } } }, "
         "required_capabilities = {} }";
}

std::string make_manifest_view_document(std::string_view collection,
                                        std::string_view form_field,
                                        std::string_view route) {
  return "return { api_version = 1, navigation = { "
         "application_title = { message = 'Test', context = 'Title' }, "
         "open_navigation = { message = 'Open', context = 'Navigation' }, "
         "close_navigation = { message = 'Close', context = 'Navigation' }, "
         "start_destination = '" + std::string(route) + "', "
         "destinations = { { id = 1, route_id = '" + std::string(route) +
         "', label = { message = 'Home', context = 'Destination' }, "
         "icon = 'home', page = 'home' } } }, "
         "root = { type = 'column', children = { "
         "{ type = 'repeat', collection = '" + std::string(collection) +
         "', template = { type = 'label', text = { item = 'title' } } }, "
         "{ type = 'form_field', label = 'Name', binding = '" +
         std::string(form_field) + "', rules = { "
         "{ type = 'required', message = 'Required' } }, children = { "
         "{ type = 'text_field', binding = '" + std::string(form_field) +
         "', value = '', accessible_name = 'Name' } } } } } }";
}

bool replace_once(std::string *document, std::string_view from,
                  std::string_view to) {
  if (document == nullptr) return false;
  const size_t position = document->find(from);
  if (position == std::string::npos) return false;
  document->replace(position, from.size(), to);
  return true;
}

const char *translate_manifest_text(
    void *, const char *message_utf8, uint32_t message_length,
    const char *context_utf8, uint32_t context_length,
    uint32_t *translated_length) {
  if (message_utf8 == nullptr || context_utf8 == nullptr ||
      translated_length == nullptr)
    return nullptr;
  thread_local std::string translated;
  const std::string_view context(context_utf8, context_length);
  if (context == "Application")
    translated = "App: ";
  else if (context == "Window")
    translated = "Window: ";
  else
    return nullptr;
  translated.append(message_utf8, message_length);
  *translated_length = static_cast<uint32_t>(translated.size());
  return translated.c_str();
}

bool set_values(plainroot_state_store *store, plainroot_state_key_v1 name_key,
                std::string_view name, plainroot_state_key_v1 enabled_key,
                bool enabled, plainroot_state_key_v1 amount_key,
                double amount) {
  plainroot_state_snapshot *snapshot = nullptr;
  if (plainroot_state_store_acquire_snapshot_v1(store, &snapshot) !=
      PLAINROOT_STATE_OK)
    return false;
  plainroot_state_transaction *transaction = nullptr;
  auto result = plainroot_state_transaction_begin_v1(snapshot, &transaction);
  plainroot_state_snapshot_release_v1(snapshot);
  if (result != PLAINROOT_STATE_OK)
    return false;

  plainroot_state_value_v1 name_value{};
  name_value.struct_size = sizeof(name_value);
  name_value.type = PLAINROOT_STATE_VALUE_TEXT;
  name_value.as.text.data = name.data();
  name_value.as.text.size = name.size();
  plainroot_state_value_v1 enabled_value{};
  enabled_value.struct_size = sizeof(enabled_value);
  enabled_value.type = PLAINROOT_STATE_VALUE_BOOL;
  enabled_value.as.boolean = enabled ? 1U : 0U;
  plainroot_state_value_v1 amount_value{};
  amount_value.struct_size = sizeof(amount_value);
  amount_value.type = PLAINROOT_STATE_VALUE_F64;
  amount_value.as.f64 = amount;
  result = plainroot_state_transaction_set_v1(transaction, name_key,
                                               &name_value);
  if (result == PLAINROOT_STATE_OK)
    result = plainroot_state_transaction_set_v1(transaction, enabled_key,
                                                 &enabled_value);
  if (result == PLAINROOT_STATE_OK)
    result = plainroot_state_transaction_set_v1(transaction, amount_key,
                                                 &amount_value);
  uint64_t revision = 0;
  if (result == PLAINROOT_STATE_OK)
    result = plainroot_state_transaction_commit_v1(transaction, &revision);
  else
    (void)plainroot_state_transaction_abort_v1(transaction);
  plainroot_state_transaction_release_v1(transaction);
  return result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED ||
         result == PLAINROOT_STATE_WAKEUP_FAILED;
}

struct Fixture {
  plainroot_toolkit_application application;
  std::vector<char> font = load_font();
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *parent = nullptr;
  plainroot_state_store *store = nullptr;
  plainroot_toolkit_lua_view *view = nullptr;
  plainroot_toolkit_lua_view *secondary_view = nullptr;
  std::filesystem::path path;
  plainroot_state_key_v1 name_key{};
  plainroot_state_key_v1 enabled_key{};
  plainroot_state_key_v1 amount_key{};
  plainroot_toolkit_lua_result_v1 create_result =
      PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  std::string create_error;

  Fixture() {
    application.owner_thread = std::this_thread::get_id();
  }

  ~Fixture() {
    std::array<char, 512> error{};
    if (view != nullptr)
      (void)plainroot_toolkit_lua_view_destroy_v1(view, error.data(),
                                                  error.size());
    if (secondary_view != nullptr)
      (void)plainroot_toolkit_lua_view_destroy_v1(
          secondary_view, error.data(), error.size());
    if (context != nullptr)
      plainroot_ui_context_destroy(context);
    if (store != nullptr) {
      (void)plainroot_state_store_close_v1(store);
      plainroot_state_store_release_v1(store);
    }
    if (!path.empty()) {
      std::error_code ignored;
      std::filesystem::remove(path, ignored);
    }
  }

  bool initialize(
      const std::string &document,
      plainroot_toolkit_lua_action_event_fn action_event = nullptr,
      const plainroot_toolkit_lua_action_definition_v1 *action_definitions =
          nullptr,
      uint32_t action_definition_count = 0, void *action_user_data = nullptr,
      const plainroot_toolkit_lua_model_collection_v1 *model_collections =
          nullptr,
      uint32_t model_collection_count = 0, uint32_t maximum_nodes = 0,
      bool quiet_failure = false, float layout_width = 640.0F,
      float layout_height = 480.0F,
      plainroot_state_form *form_controller = nullptr,
      plainroot_toolkit_lua_row_edit_fn row_edit = nullptr) {
    plainroot_ui_context_options_v1 ui_options{};
    ui_options.struct_size = sizeof(ui_options);
    ui_options.font_data = font.data();
    ui_options.font_data_size = font.size();
    ui_options.text_direction = PLAINROOT_UI_TEXT_LTR;
    ui_options.language = "en";
    context = plainroot_ui_context_create_v1(&ui_options);
    if (context == nullptr)
      return false;
    parent = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL,
                                       0.0F, 1.0F);
    if (parent == nullptr ||
        plainroot_ui_context_set_root_v1(context, parent) !=
            PLAINROOT_UI_RESULT_OK)
      return false;

    static const char name[] = "profile.name";
    static const char enabled[] = "prefs.enabled";
    static const char amount[] = "prefs.amount";
    const std::array definitions{
        plainroot_state_key_definition_v1{
            sizeof(plainroot_state_key_definition_v1), name,
            sizeof(name) - 1, PLAINROOT_STATE_VALUE_TEXT},
        plainroot_state_key_definition_v1{
            sizeof(plainroot_state_key_definition_v1), enabled,
            sizeof(enabled) - 1, PLAINROOT_STATE_VALUE_BOOL},
        plainroot_state_key_definition_v1{
            sizeof(plainroot_state_key_definition_v1), amount,
            sizeof(amount) - 1, PLAINROOT_STATE_VALUE_F64},
    };
    if (plainroot_state_store_create_v1(definitions.data(), definitions.size(),
                                        nullptr, &store) != PLAINROOT_STATE_OK ||
        plainroot_state_store_get_key_v1(store, name, sizeof(name) - 1,
                                         &name_key) != PLAINROOT_STATE_OK ||
        plainroot_state_store_get_key_v1(store, enabled, sizeof(enabled) - 1,
                                         &enabled_key) != PLAINROOT_STATE_OK ||
        plainroot_state_store_get_key_v1(store, amount, sizeof(amount) - 1,
                                         &amount_key) != PLAINROOT_STATE_OK ||
        !set_values(store, name_key, "initial state", enabled_key, false,
                    amount_key, 3.0))
      return false;

    const auto suffix = std::chrono::steady_clock::now()
                            .time_since_epoch()
                            .count();
    path = std::filesystem::temp_directory_path() /
           ("plainroot-toolkit-lua-state-" + std::to_string(suffix) + ".lua");
    if (!write_file(path, document))
      return false;

    plainroot_toolkit_lua_view_options_v1 options{};
    options.struct_size = sizeof(options);
    options.application = &application;
    options.state_store = store;
    options.action_event = action_event;
    options.action_definitions = action_definitions;
    options.action_definition_count = action_definition_count;
    options.model_collections = model_collections;
    options.model_collection_count = model_collection_count;
    options.maximum_nodes = maximum_nodes;
    options.form_controller = form_controller;
    options.row_edit = row_edit;
    options.user_data = action_user_data;
    std::array<char, 1024> error{};
    create_result = plainroot_toolkit_lua_view_create_v1(
        context, parent, path.c_str(), &options, &view, error.data(),
        error.size());
    create_error = error.data();
    if (create_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK && !quiet_failure)
      std::cerr << "view create failed: " << error.data() << '\n';
    if (create_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;
    plainroot_ui_rect_v1 bounds{};
    bounds.struct_size = sizeof(bounds);
    bounds.width = layout_width;
    bounds.height = layout_height;
    return plainroot_ui_context_layout_v1(context, &bounds) ==
           PLAINROOT_UI_RESULT_OK;
  }
};

bool get_string(plainroot_toolkit_lua_view *view, const char *id,
                std::string *value) {
  const char *data = nullptr;
  uint32_t size = 0;
  std::array<char, 512> error{};
  const auto result = plainroot_toolkit_lua_view_get_string_v1(
      view, id, static_cast<uint32_t>(std::char_traits<char>::length(id)),
      &data, &size, error.data(), error.size());
  if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK ||
      (size != 0 && data == nullptr))
    return false;
  value->assign(data == nullptr ? "" : data, size);
  return true;
}

bool get_boolean(plainroot_toolkit_lua_view *view, const char *id,
                 bool *value) {
  uint32_t checked = 0;
  std::array<char, 512> error{};
  const auto result = plainroot_toolkit_lua_view_get_boolean_v1(
      view, id, static_cast<uint32_t>(std::char_traits<char>::length(id)),
      &checked, error.data(), error.size());
  *value = checked != 0;
  return result == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

bool get_number(plainroot_toolkit_lua_view *view, const char *id,
                double *value) {
  std::array<char, 512> error{};
  return plainroot_toolkit_lua_view_get_number_v1(
             view, id,
             static_cast<uint32_t>(std::char_traits<char>::length(id)), value,
             error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

plainroot_ui_widget *view_child(plainroot_toolkit_lua_view *view,
                                size_t child_index) {
  const auto *root = plainroot_toolkit_lua_view_get_root_v1(view);
  const plainroot_ui_widget *child = nullptr;
  if (root == nullptr ||
      plainroot_ui_widget_accessibility_child_at_v1(root, child_index,
                                                    &child) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return const_cast<plainroot_ui_widget *>(child);
}

plainroot_ui_widget *widget_child(plainroot_ui_widget *widget,
                                  size_t child_index) {
  const plainroot_ui_widget *child = nullptr;
  if (widget == nullptr ||
      plainroot_ui_widget_accessibility_child_at_v1(widget, child_index,
                                                    &child) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return const_cast<plainroot_ui_widget *>(child);
}

bool set_string(plainroot_toolkit_lua_view *view, const char *id,
                std::string_view value) {
  std::array<char, 512> error{};
  return plainroot_toolkit_lua_view_set_string_v1(
             view, id,
             static_cast<uint32_t>(std::char_traits<char>::length(id)),
             value.data(), static_cast<uint32_t>(value.size()), error.data(),
             error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

bool widget_is_invalid(plainroot_ui_widget *widget, bool *invalid) {
  if (widget == nullptr || invalid == nullptr)
    return false;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  *invalid = (info.state & PLAINROOT_UI_WIDGET_STATE_INVALID) != 0;
  return true;
}

struct ActionCapture {
  uint32_t calls = 0;
  std::string action_id;
  uint64_t task_id = 0;
  std::string note;
  bool force = false;
  int64_t offset = 0;
  double amount = 0.0;
  bool valid_payload = false;
};

void capture_action(void *user_data,
                    const plainroot_toolkit_lua_action_event_v1 *event) {
  auto *capture = static_cast<ActionCapture *>(user_data);
  if (capture == nullptr || event == nullptr) return;
  ++capture->calls;
  capture->valid_payload = event->struct_size >= sizeof(*event) &&
      event->action_id_utf8 != nullptr && event->arguments != nullptr &&
      event->argument_count == 5;
  if (!capture->valid_payload) return;
  capture->action_id.assign(event->action_id_utf8, event->action_id_length);
  for (uint32_t index = 0; index < event->argument_count; ++index) {
    const auto &argument = event->arguments[index];
    if (argument.struct_size < sizeof(argument) ||
        argument.name_utf8 == nullptr) {
      capture->valid_payload = false;
      return;
    }
    const std::string_view name(argument.name_utf8, argument.name_length);
    switch (argument.value_type) {
      case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT:
        if (name == "note" && argument.value.text.data != nullptr)
          capture->note.assign(argument.value.text.data,
                               argument.value.text.size);
        else
          capture->valid_payload = false;
        break;
      case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL:
        if (name == "force")
          capture->force = argument.value.boolean != 0;
        else
          capture->valid_payload = false;
        break;
      case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64:
        if (name == "offset")
          capture->offset = argument.value.i64;
        else
          capture->valid_payload = false;
        break;
      case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64:
        if (name == "task_id")
          capture->task_id = argument.value.u64;
        else
          capture->valid_payload = false;
        break;
      case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64:
        if (name == "amount")
          capture->amount = argument.value.f64;
        else
          capture->valid_payload = false;
        break;
      default:
        capture->valid_payload = false;
        break;
    }
  }
}

struct ModelActionCapture {
  uint32_t calls = 0;
  uint64_t task_id = 0;
  bool valid = false;
};

void capture_model_action(
    void *user_data, const plainroot_toolkit_lua_action_event_v1 *event) {
  auto *capture = static_cast<ModelActionCapture *>(user_data);
  if (capture == nullptr || event == nullptr) return;
  ++capture->calls;
  capture->valid = event->struct_size >= sizeof(*event) &&
      event->action_id_utf8 != nullptr &&
      std::string_view(event->action_id_utf8, event->action_id_length) ==
          "tasks.remove" &&
      event->argument_count == 1 && event->arguments != nullptr;
  if (!capture->valid) return;
  const auto &argument = event->arguments[0];
  capture->valid = argument.struct_size >= sizeof(argument) &&
      argument.name_utf8 != nullptr &&
      std::string_view(argument.name_utf8, argument.name_length) == "task_id" &&
      argument.value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64;
  if (capture->valid) capture->task_id = argument.value.u64;
}

struct ModalDismissCapture {
  bool called = false;
  uint32_t reason = 0;
};

void capture_modal_dismiss(void *user_data, uint32_t reason) {
  auto *capture = static_cast<ModalDismissCapture *>(user_data);
  if (capture == nullptr) return;
  capture->called = true;
  capture->reason = reason;
}

bool activate_model_row(plainroot_toolkit_lua_view *view, size_t row_index) {
  auto *list = view_child(view, 0);
  auto *row = widget_child(list, row_index);
  auto *button = widget_child(row, 1);
  return button != nullptr &&
      plainroot_ui_widget_accessibility_perform_action_v1(
          button, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
          PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_widget *model_row_widget(plainroot_toolkit_lua_view *view,
                                      size_t row_index) {
  return widget_child(view_child(view, 0), row_index);
}

plainroot_ui_widget *model_row_action(plainroot_toolkit_lua_view *view,
                                      size_t row_index) {
  return widget_child(model_row_widget(view, row_index), 1);
}

bool widget_accessibility_id(plainroot_ui_widget *widget, uint64_t *id) {
  return widget != nullptr && id != nullptr &&
      plainroot_ui_widget_get_accessibility_id_v1(widget, id) ==
          PLAINROOT_UI_RESULT_OK;
}

bool widget_accessible_name_is(plainroot_ui_widget *widget,
                               std::string_view expected) {
  if (widget == nullptr) return false;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) ==
             PLAINROOT_UI_RESULT_OK &&
         info.name_utf8 != nullptr &&
         std::string_view(info.name_utf8, info.name_length) == expected;
}

bool focus_widget(plainroot_ui_widget *widget) {
  return widget != nullptr &&
      plainroot_ui_widget_accessibility_perform_action_v1(
          widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
          PLAINROOT_UI_RESULT_OK;
}

bool widget_is_focused(plainroot_ui_widget *widget) {
  if (widget == nullptr) return false;
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  return plainroot_ui_widget_accessibility_v1(widget, &information) ==
          PLAINROOT_UI_RESULT_OK &&
      (information.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool activate_action_button(plainroot_toolkit_lua_view *view) {
  auto *button = view_child(view, 0);
  return button != nullptr &&
      plainroot_ui_widget_accessibility_perform_action_v1(
          button, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
          PLAINROOT_UI_RESULT_OK;
}

bool dispatch_state(Fixture &fixture) {
  return plainroot::toolkit::run_posted_tasks(&fixture.application, nullptr,
                                               0) ==
         PLAINROOT_TOOLKIT_RESULT_OK;
}

bool check_store_values(Fixture &fixture, const std::string &expected_name,
                        bool expected_enabled, double expected_amount) {
  plainroot_state_snapshot *snapshot = nullptr;
  if (plainroot_state_store_acquire_snapshot_v1(fixture.store, &snapshot) !=
      PLAINROOT_STATE_OK)
    return false;
  plainroot_state_value_v1 name{};
  name.struct_size = sizeof(name);
  plainroot_state_value_v1 enabled{};
  enabled.struct_size = sizeof(enabled);
  plainroot_state_value_v1 amount{};
  amount.struct_size = sizeof(amount);
  const auto name_result = plainroot_state_snapshot_get_v1(
      snapshot, fixture.name_key, &name);
  const auto enabled_result = plainroot_state_snapshot_get_v1(
      snapshot, fixture.enabled_key, &enabled);
  const auto amount_result = plainroot_state_snapshot_get_v1(
      snapshot, fixture.amount_key, &amount);
  const bool matches =
      name_result == PLAINROOT_STATE_OK &&
      name.type == PLAINROOT_STATE_VALUE_TEXT &&
      std::string(name.as.text.data, name.as.text.size) == expected_name &&
      enabled_result == PLAINROOT_STATE_OK &&
      enabled.type == PLAINROOT_STATE_VALUE_BOOL &&
      enabled.as.boolean == (expected_enabled ? 1U : 0U) &&
      amount_result == PLAINROOT_STATE_OK &&
      amount.type == PLAINROOT_STATE_VALUE_F64 &&
      std::abs(amount.as.f64 - expected_amount) < 1e-9;
  plainroot_state_snapshot_release_v1(snapshot);
  return matches;
}

bool test_external_state_and_reload() {
  Fixture fixture;
  if (!require(fixture.initialize(make_document("clean-v1", "dirty-v1")),
               "creates a Lua view with external state bindings"))
    return false;

  std::string text;
  bool enabled = true;
  double amount = 0.0;
  auto *enabled_switch = view_child(fixture.view, 2);
  auto *enabled_checkbox = view_child(fixture.view, 6);
  const auto checkbox_is = [enabled_checkbox](uint32_t expected) {
    uint32_t checked = 0;
    return plainroot_ui_checkbox_get_checked_v1(enabled_checkbox, &checked) ==
        PLAINROOT_UI_RESULT_OK && checked == expected;
  };
  if (!require(get_string(fixture.view, "display", &text) &&
                   text == "initial state" &&
                   get_boolean(fixture.view, "enabled", &enabled) &&
                   !enabled && checkbox_is(0) && get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 3.0) < 1e-9,
               "initializes Lua bindings from a single state snapshot"))
    return false;

  if (!require(set_string(fixture.view, "display", "set through view") &&
                   plainroot_toolkit_lua_view_set_boolean_v1(
                       fixture.view, "enabled", 7, 1, nullptr, 0) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   checkbox_is(1) &&
                   plainroot_toolkit_lua_view_set_number_v1(
                       fixture.view, "amount", 6, 8.0, nullptr, 0) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   check_store_values(fixture, "set through view", true, 8.0),
               "native Lua binding setters commit into app-owned state"))
    return false;

  std::thread producer([&] {
    (void)set_values(fixture.store, fixture.name_key, "from worker",
                     fixture.enabled_key, false, fixture.amount_key, 6.0);
  });
  producer.join();
  if (!require(dispatch_state(fixture) &&
                   get_string(fixture.view, "display", &text) &&
                   text == "from worker" &&
                   get_boolean(fixture.view, "enabled", &enabled) &&
                   !enabled && get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 6.0) < 1e-9,
               "worker changes update bindings on the toolkit thread"))
    return false;

  auto *amount_slider = view_child(fixture.view, 3);
  if (!require(enabled_switch != nullptr && amount_slider != nullptr &&
                   plainroot_ui_widget_accessibility_perform_action_v1(
                       enabled_switch,
                       PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
                       PLAINROOT_UI_RESULT_OK &&
                   get_boolean(fixture.view, "enabled", &enabled) && enabled &&
                   checkbox_is(1) &&
                   plainroot_ui_widget_accessibility_perform_action_v1(
                       amount_slider,
                       PLAINROOT_UI_ACCESSIBILITY_ACTION_INCREMENT) ==
                       PLAINROOT_UI_RESULT_OK &&
                   get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 7.0) < 1e-9 &&
                   check_store_values(fixture, "from worker", true, 7.0),
               "switch and slider interactions commit external state"))
    return false;
  uint32_t switch_checked = 1;
  if (!require(plainroot_ui_widget_accessibility_perform_action_v1(
                   enabled_checkbox, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
                   PLAINROOT_UI_RESULT_OK &&
                   get_boolean(fixture.view, "enabled", &enabled) && !enabled &&
                   plainroot_ui_switch_get_checked_v1(enabled_switch, &switch_checked) ==
                       PLAINROOT_UI_RESULT_OK && switch_checked == 0 &&
                   check_store_values(fixture, "from worker", false, 7.0),
               "a checkbox updates its switch peer and external boolean state"))
    return false;
  if (!require(plainroot_toolkit_lua_view_set_boolean_v1(
                   fixture.view, "enabled", 7, 1, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK && checkbox_is(1),
               "restores the shared boolean for the snapshot rollback test"))
    return false;

  std::thread invalid_producer([&] {
    (void)set_values(fixture.store, fixture.name_key, "invalid snapshot",
                     fixture.enabled_key, false, fixture.amount_key, 11.0);
  });
  invalid_producer.join();
  if (!require(dispatch_state(fixture) &&
                   get_string(fixture.view, "display", &text) &&
                   text == "from worker" &&
                   get_boolean(fixture.view, "enabled", &enabled) &&
                   enabled && get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 7.0) < 1e-9,
               "an invalid external snapshot does not partially update widgets"))
    return false;

  std::thread recovery_producer([&] {
    (void)set_values(fixture.store, fixture.name_key, "recovered",
                     fixture.enabled_key, true, fixture.amount_key, 5.0);
  });
  recovery_producer.join();
  if (!require(dispatch_state(fixture) &&
                   get_string(fixture.view, "display", &text) &&
                   text == "recovered" &&
                   get_boolean(fixture.view, "enabled", &enabled) &&
                   enabled && get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 5.0) < 1e-9,
               "external state recovers on the next valid snapshot"))
    return false;

  std::array<char, 512> error{};
  if (!require(plainroot_toolkit_lua_view_reset_binding_v1(
                   fixture.view, "display", 7, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING,
               "external bindings cannot reset to document defaults"))
    return false;

  if (!require(set_string(fixture.view, "local_dirty", "edited locally") &&
                   write_file(fixture.path,
                              make_document("clean-v2", "dirty-v2")) &&
                   set_values(fixture.store, fixture.name_key,
                              "before reload", fixture.enabled_key, true,
                              fixture.amount_key, 4.0) &&
                   dispatch_state(fixture),
               "prepares the next view revision"))
    return false;

  if (!require(plainroot_toolkit_lua_view_reload_v1(
                   fixture.view, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "display", &text) &&
                   text == "before reload" &&
                   get_string(fixture.view, "local_clean", &text) &&
                   text == "clean-v2" &&
                   get_string(fixture.view, "local_dirty", &text) &&
                   text == "edited locally" &&
                   get_boolean(fixture.view, "enabled", &enabled) &&
                   enabled && get_number(fixture.view, "amount", &amount) &&
                   std::abs(amount - 4.0) < 1e-9,
               "reload adopts clean defaults and preserves external and dirty values"))
    return false;

  if (!require(write_file(fixture.path,
                          "return { api_version = 1, root = { type = 'bad' } }") &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) !=
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "local_dirty", &text) &&
                   text == "edited locally",
               "a malformed replacement leaves the live view usable"))
    return false;

  std::thread second_producer([&] {
    (void)set_values(fixture.store, fixture.name_key, "after failed reload",
                     fixture.enabled_key, false, fixture.amount_key, 2.0);
  });
  second_producer.join();
  if (!require(dispatch_state(fixture) &&
                   get_string(fixture.view, "display", &text) &&
                   text == "after failed reload",
               "the live subscription remains active after reload failure"))
    return false;

  if (!require(write_file(fixture.path,
                          make_document("clean-v3", "dirty-v3")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "local_clean", &text) &&
                   text == "clean-v3" &&
                   get_string(fixture.view, "local_dirty", &text) &&
                   text == "edited locally" &&
                   get_string(fixture.view, "display", &text) &&
                   text == "after failed reload",
               "a later valid reload replaces the view and preserves current state"))
    return false;

  return true;
}

bool test_form_validation_and_reload() {
  Fixture fixture;
  if (!require(fixture.initialize(make_form_document("", "Enter a valid email")),
               "creates a declarative form field with independent validation rules"))
    return false;

  std::array<char, 512> error{};
  uint32_t valid = 1;
  auto *form_field = view_child(fixture.view, 0);
  bool invalid = false;
  if (!require(form_field != nullptr &&
                   plainroot_toolkit_lua_view_validate_v1(
                       fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 0 && widget_is_invalid(form_field, &invalid) &&
                   invalid,
               "validation reports invalid input and marks the form field"))
    return false;

  plainroot_state_form_snapshot *form_snapshot = nullptr;
  uint8_t form_dirty = 1;
  uint8_t form_valid = 1;
  uint8_t form_pending = 1;
  plainroot_state_form_field_v1 form_value{};
  form_value.struct_size = sizeof(form_value);
  plainroot_state_form_diagnostic_v1 diagnostic{};
  diagnostic.struct_size = sizeof(diagnostic);
  if (!require(plainroot_toolkit_lua_view_form_snapshot_v1(
                   fixture.view, &form_snapshot, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   plainroot_state_form_snapshot_status_v1(
                       form_snapshot, &form_dirty, &form_valid,
                       &form_pending) == PLAINROOT_STATE_OK &&
                   form_dirty == 0 && form_valid == 0 && form_pending == 0 &&
                   plainroot_state_form_snapshot_field_v1(
                       form_snapshot, 0, &form_value) == PLAINROOT_STATE_OK &&
                   form_value.touched == 1 && form_value.dirty == 0 &&
                   form_value.validation_state ==
                       PLAINROOT_STATE_FORM_INVALID &&
                   form_value.diagnostic_count == 1 &&
                   plainroot_state_form_snapshot_diagnostic_v1(
                       form_snapshot, 0, 0, &diagnostic) == PLAINROOT_STATE_OK &&
                   std::string_view(diagnostic.code, diagnostic.code_size) ==
                       "required",
               "Lua form exposes typed validation and touch projections")) {
    plainroot_state_form_snapshot_release_v1(form_snapshot);
    return false;
  }
  plainroot_state_form_snapshot_release_v1(form_snapshot);
  form_snapshot = nullptr;

  if (!require(set_string(fixture.view, "email", "not-an-email") &&
                   widget_is_invalid(form_field, &invalid) && invalid,
               "editing an invalid field keeps its feedback current"))
    return false;

  if (!require(set_string(fixture.view, "email", "person@example.org") &&
                   widget_is_invalid(form_field, &invalid) && !invalid &&
                   plainroot_toolkit_lua_view_validate_v1(
                       fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 1,
               "valid input clears feedback and passes every declared rule"))
    return false;

  std::string value;
  if (!require(plainroot_toolkit_lua_view_reset_validation_v1(
                   fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "email", &value) &&
                   value == "person@example.org" &&
                   widget_is_invalid(form_field, &invalid) && !invalid &&
                   set_string(fixture.view, "email", "invalid again") &&
                   widget_is_invalid(form_field, &invalid) && !invalid,
               "reset clears messages without changing the draft or revalidating edits"))
    return false;

  if (!require(plainroot_toolkit_lua_view_form_snapshot_v1(
                   fixture.view, &form_snapshot, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   plainroot_state_form_snapshot_field_v1(
                       form_snapshot, 0, &form_value) == PLAINROOT_STATE_OK &&
                   form_value.draft_size ==
                       std::string_view("invalid again").size() &&
                   std::string_view(form_value.draft, form_value.draft_size) ==
                       "invalid again" &&
                   form_value.validation_state ==
                       PLAINROOT_STATE_FORM_UNVALIDATED &&
                   form_value.diagnostic_count == 0,
               "reset validation clears state diagnostics but preserves draft")) {
    plainroot_state_form_snapshot_release_v1(form_snapshot);
    return false;
  }
  plainroot_state_form_snapshot_release_v1(form_snapshot);
  form_snapshot = nullptr;

  if (!require(plainroot_toolkit_lua_view_validate_v1(
                   fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 0 &&
                   widget_is_invalid(form_field, &invalid) && invalid,
               "a later submit validates again after validation reset"))
    return false;

  if (!require(write_file(fixture.path,
                          make_form_document("new-default@example.org",
                                             "Please enter a valid address")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "email", &value) &&
                   value == "invalid again",
               "hot reload preserves a dirty local form draft"))
    return false;
  form_field = view_child(fixture.view, 0);
  if (!require(form_field != nullptr &&
                   widget_is_invalid(form_field, &invalid) && invalid,
               "reload reapplies validation feedback to the replacement tree"))
    return false;

  if (!require(write_file(fixture.path,
                          make_form_document("", "Enter a valid email", "(")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                   set_string(fixture.view, "email", "person@example.org") &&
                   widget_is_invalid(form_field, &invalid) && !invalid,
               "an invalid rule set leaves the live form and feedback usable"))
    return false;

  if (!require(set_string(fixture.view, "email", "person@example.org") &&
                   plainroot_toolkit_lua_view_validate_v1(
                       fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 1 &&
                   plainroot_toolkit_lua_view_form_accept_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   set_string(fixture.view, "email", "other@example.org") &&
                   plainroot_toolkit_lua_view_form_reset_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "email", &value) &&
                   value == "person@example.org" &&
                   widget_is_invalid(view_child(fixture.view, 0), &invalid) &&
                   !invalid,
               "accept advances the baseline and reset restores it in the view"))
    return false;

  return true;
}

bool test_app_owned_form_controller_binding() {
  constexpr char field_name[] = "email";
  constexpr char baseline[] = "original@example.org";
  plainroot_state_form_field_definition_v1 definition{};
  definition.struct_size = sizeof(definition);
  definition.name = field_name;
  definition.name_size = sizeof(field_name) - 1;
  definition.initial_value = baseline;
  definition.initial_value_size = sizeof(baseline) - 1;
  definition.has_initial_accepted_value = 1;
  definition.initial_accepted_value.struct_size =
      sizeof(definition.initial_accepted_value);
  definition.initial_accepted_value.type = PLAINROOT_STATE_VALUE_TEXT;
  definition.initial_accepted_value.as.text.data = baseline;
  definition.initial_accepted_value.as.text.size = sizeof(baseline) - 1;

  plainroot_state_form *raw_controller = nullptr;
  if (!require(plainroot_state_form_create_v1(
                   &definition, 1, nullptr, &raw_controller) ==
                   PLAINROOT_STATE_OK,
               "creates an application-owned form controller"))
    return false;
  std::unique_ptr<plainroot_state_form,
                  decltype(&plainroot_state_form_release_v1)>
      controller(raw_controller, &plainroot_state_form_release_v1);

  constexpr char mismatched_field_name[] = "other";
  plainroot_state_form_field_definition_v1 mismatched_definition = definition;
  mismatched_definition.name = mismatched_field_name;
  mismatched_definition.name_size = sizeof(mismatched_field_name) - 1;
  plainroot_state_form *mismatched_controller = nullptr;
  if (!require(plainroot_state_form_create_v1(
                   &mismatched_definition, 1, nullptr,
                   &mismatched_controller) == PLAINROOT_STATE_OK,
               "creates a deliberately mismatched external form"))
    return false;
  {
    std::unique_ptr<plainroot_state_form,
                    decltype(&plainroot_state_form_release_v1)>
        mismatch_guard(mismatched_controller,
                       &plainroot_state_form_release_v1);
    Fixture mismatch_fixture;
    const bool created = mismatch_fixture.initialize(
        make_form_document("document@example.org", "Enter a valid email"),
        nullptr, nullptr, 0, nullptr, nullptr, 0, 0, true, 640.0F, 480.0F,
        mismatch_guard.get());
    if (!require(!created &&
                     mismatch_fixture.create_result ==
                         PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR &&
                     mismatch_fixture.create_error.find(
                         "missing Lua field 'email'") != std::string::npos,
                 "rejects an app-owned controller with a different field set"))
      return false;
  }

  constexpr char initial_draft[] = "draft@example.org";
  uint64_t generation = 0;
  if (!require(plainroot_state_form_set_draft_v1(
                   controller.get(), field_name, sizeof(field_name) - 1,
                   initial_draft, sizeof(initial_draft) - 1, 1,
                   &generation) == PLAINROOT_STATE_OK,
               "prepares an app-owned draft before creating a view"))
    return false;

  Fixture fixture;
  if (!require(fixture.initialize(
                   make_form_document("document@example.org",
                                      "Enter a valid email"),
                   nullptr, nullptr, 0, nullptr, nullptr, 0, 0, false,
                   640.0F, 480.0F, controller.get()),
               "binds a Lua form to an app-owned controller")) {
    std::cerr << "view creation result: " << fixture.create_result
              << " error: " << fixture.create_error << '\n';
    return false;
  }

  std::string value;
  auto *form_field = view_child(fixture.view, 0);
  bool invalid = true;
  if (!require(form_field != nullptr &&
                   get_string(fixture.view, field_name, &value) &&
                   value == initial_draft &&
                   widget_is_invalid(form_field, &invalid) && !invalid,
               "app-owned drafts override Lua document defaults"))
    return false;

  const auto complete_valid = [&](std::string_view text) {
    uint64_t token = 0;
    if (plainroot_state_form_begin_validation_v1(
            controller.get(), field_name, sizeof(field_name) - 1,
            &token) != PLAINROOT_STATE_OK)
      return false;
    plainroot_state_value_v1 parsed{};
    parsed.struct_size = sizeof(parsed);
    parsed.type = PLAINROOT_STATE_VALUE_TEXT;
    parsed.as.text.data = text.data();
    parsed.as.text.size = text.size();
    uint8_t applied = 0;
    return plainroot_state_form_complete_validation_v1(
               controller.get(), field_name, sizeof(field_name) - 1, token, 1,
               &parsed, nullptr, 0, &applied) == PLAINROOT_STATE_OK &&
           applied != 0;
  };
  const auto refresh_view = [&] {
    std::array<char, 512> error{};
    return plainroot_toolkit_lua_view_refresh_form_v1(
               fixture.view, error.data(), error.size()) ==
           PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  };

  constexpr char host_draft[] = "host@example.org";
  if (!require(plainroot_state_form_set_draft_v1(
                   controller.get(), field_name, sizeof(field_name) - 1,
                   host_draft, sizeof(host_draft) - 1, 1, &generation) ==
                   PLAINROOT_STATE_OK &&
                   complete_valid(host_draft) && refresh_view() &&
                   get_string(fixture.view, field_name, &value) &&
                   value == host_draft,
               "explicit form refresh projects app-owned draft changes"))
    return false;

  std::array<char, 512> error{};
  uint32_t valid = 1;
  if (!require(set_string(fixture.view, field_name, "") &&
                   plainroot_toolkit_lua_view_validate_v1(
                       fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 0 && widget_is_invalid(form_field, &invalid) &&
                   invalid,
               "Lua validation updates the app-owned form controller"))
    return false;

  plainroot_state_form_snapshot *snapshot = nullptr;
  plainroot_state_form_field_v1 state_field{};
  state_field.struct_size = sizeof(state_field);
  plainroot_state_form_diagnostic_v1 diagnostic{};
  diagnostic.struct_size = sizeof(diagnostic);
  if (!require(plainroot_state_form_snapshot_acquire_v1(controller.get(),
                                                       &snapshot) ==
                   PLAINROOT_STATE_OK &&
                   plainroot_state_form_snapshot_field_v1(
                       snapshot, 0, &state_field) == PLAINROOT_STATE_OK &&
                   state_field.validation_state ==
                       PLAINROOT_STATE_FORM_INVALID &&
                   state_field.diagnostic_count == 1 &&
                   plainroot_state_form_snapshot_diagnostic_v1(
                       snapshot, 0, 0, &diagnostic) == PLAINROOT_STATE_OK &&
                   std::string_view(diagnostic.code, diagnostic.code_size) ==
                       "required",
               "host snapshots observe Lua validation diagnostics")) {
    plainroot_state_form_snapshot_release_v1(snapshot);
    return false;
  }
  plainroot_state_form_snapshot_release_v1(snapshot);
  snapshot = nullptr;

  constexpr char accepted[] = "accepted@example.org";
  if (!require(set_string(fixture.view, field_name, accepted) &&
                   plainroot_toolkit_lua_view_form_accept_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   set_string(fixture.view, field_name,
                              "temporary@example.org") &&
                   plainroot_toolkit_lua_view_form_reset_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, field_name, &value) &&
                   value == accepted,
               "accept and reset operate on the app-owned controller"))
    return false;

  constexpr char later_draft[] = "later@example.org";
  if (!require(plainroot_state_form_set_draft_v1(
                   controller.get(), field_name, sizeof(field_name) - 1,
                   later_draft, sizeof(later_draft) - 1, 1, &generation) ==
                   PLAINROOT_STATE_OK &&
                   complete_valid(later_draft) &&
                   write_file(fixture.path,
                              make_form_document("new-default@example.org",
                                                 "Enter another valid email")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, field_name, &value) &&
                   value == later_draft,
               "app-owned draft and diagnostics survive Lua view replacement"))
    return false;

  form_field = view_child(fixture.view, 0);
  auto mismatched_document = make_form_document(
      "new-default@example.org", "Enter another valid email");
  const auto email_binding = mismatched_document.find("binding = 'email'");
  const auto second_email_binding = mismatched_document.find(
      "binding = 'email'", email_binding + 1);
  if (!require(email_binding != std::string::npos &&
                   second_email_binding != std::string::npos,
               "locates both form binding declarations for reload mismatch"))
    return false;
  mismatched_document.replace(email_binding, sizeof("binding = 'email'") - 1,
                              "binding = 'other'");
  const auto updated_second_binding = mismatched_document.find(
      "binding = 'email'", email_binding + sizeof("binding = 'other'") - 1);
  if (!require(updated_second_binding != std::string::npos,
               "locates the field widget binding for reload mismatch"))
    return false;
  mismatched_document.replace(
      updated_second_binding, sizeof("binding = 'email'") - 1,
      "binding = 'other'");
  if (!require(write_file(fixture.path, mismatched_document) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR &&
                   get_string(fixture.view, field_name, &value) &&
                   value == later_draft &&
                   widget_is_invalid(form_field, &invalid) && !invalid,
               "field mismatch rejects reload and preserves the live form"))
    return false;

  if (!require(write_file(fixture.path,
                          make_form_document("", "Invalid pattern", "(")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                   set_string(fixture.view, field_name, "still-live@example.org") &&
                   widget_is_invalid(form_field, &invalid) && !invalid,
               "failed replacement keeps the shared form view usable"))
    return false;

  plainroot_state_form_release_v1(controller.release());
  if (!require(plainroot_toolkit_lua_view_form_snapshot_v1(
                   fixture.view, &snapshot, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   plainroot_state_form_snapshot_field_v1(
                       snapshot, 0, &state_field) == PLAINROOT_STATE_OK &&
                   std::string_view(state_field.draft,
                                    state_field.draft_size) ==
                       "still-live@example.org",
               "the Lua view retains its app-owned form controller")) {
    plainroot_state_form_snapshot_release_v1(snapshot);
    return false;
  }
  plainroot_state_form_snapshot_release_v1(snapshot);
  return true;
}

bool test_multiline_form_field() {
  Fixture fixture;
  const std::string initial = "first line\nsecond line";
  if (!require(fixture.initialize(make_multiline_form_document(initial)),
               "creates a form field backed by a multiline text area"))
    return false;

  auto *field = view_child(fixture.view, 0);
  auto *text_area = widget_child(field, 1);
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  const char *widget_text = nullptr;
  uint32_t widget_text_length = 0;
  std::string value;
  if (!require(text_area != nullptr,
               "form field exposes its multiline child"))
    return false;
  const auto accessibility_result =
      plainroot_ui_widget_accessibility_v1(text_area, &information);
  if (!require(accessibility_result == PLAINROOT_UI_RESULT_OK &&
                   information.role == PLAINROOT_UI_WIDGET_TEXT_AREA,
               "multiline child has text area accessibility role"))
    return false;
  if (!require(plainroot_ui_text_field_get_text_v1(
                   text_area, &widget_text, &widget_text_length) ==
                   PLAINROOT_UI_RESULT_OK &&
                   std::string_view(widget_text, widget_text_length) == initial,
               "text area exposes its initial multiline content"))
    return false;
  if (!require(get_string(fixture.view, "description", &value) &&
                   value == initial,
               "text area initializes its local string binding"))
    return false;

  const std::string edited = "edited first line\nedited second line\nthird";
  std::array<char, 512> error{};
  uint32_t valid = 0;
  plainroot_state_form_snapshot *snapshot = nullptr;
  uint8_t dirty = 0;
  uint8_t snapshot_valid = 0;
  uint8_t pending = 0;
  plainroot_state_form_field_v1 form_value{};
  form_value.struct_size = sizeof(form_value);
  if (!require(set_string(fixture.view, "description", edited) &&
                   plainroot_toolkit_lua_view_validate_v1(
                       fixture.view, &valid, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   valid == 1 &&
                   plainroot_toolkit_lua_view_form_snapshot_v1(
                       fixture.view, &snapshot, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   plainroot_state_form_snapshot_status_v1(
                       snapshot, &dirty, &snapshot_valid, &pending) ==
                       PLAINROOT_STATE_OK &&
                   dirty == 1 &&
                   plainroot_state_form_snapshot_field_v1(
                       snapshot, 0, &form_value) == PLAINROOT_STATE_OK &&
                   std::string_view(form_value.draft, form_value.draft_size) ==
                       edited,
               "multiline edits validate and appear in the typed form snapshot")) {
    plainroot_state_form_snapshot_release_v1(snapshot);
    return false;
  }
  plainroot_state_form_snapshot_release_v1(snapshot);

  if (!require(plainroot_toolkit_lua_view_form_accept_v1(
                   fixture.view, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   set_string(fixture.view, "description", "temporary") &&
                   plainroot_toolkit_lua_view_form_reset_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   get_string(fixture.view, "description", &value) &&
                   value == edited,
               "accept and reset preserve the full multiline value"))
    return false;

  const std::string reloaded_draft = "edited after reset\nsecond line";
  if (!require(set_string(fixture.view, "description", reloaded_draft) &&
                   write_file(fixture.path,
                          make_multiline_form_document("new default\nline")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "reloads a replacement multiline form document"))
    return false;
  return require(get_string(fixture.view, "description", &value) &&
                     value == reloaded_draft,
                 "reload preserves a dirty multiline form draft");
}

bool test_dropdown_numeric_binding() {
  Fixture fixture;
  if (!require(fixture.initialize(make_dropdown_document()),
               "creates a localized numeric dropdown"))
    return false;

  auto *dropdown = const_cast<plainroot_ui_widget *>(
      plainroot_toolkit_lua_view_get_root_v1(fixture.view));
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  int32_t selected = -1;
  uint32_t has_selection = 0;
  double binding_value = -1.0;
  if (!require(dropdown != nullptr &&
                   plainroot_ui_widget_accessibility_v1(dropdown,
                                                        &information) ==
                       PLAINROOT_UI_RESULT_OK &&
                   information.role == PLAINROOT_UI_WIDGET_DROPDOWN,
               "Lua dropdown has dropdown accessibility role"))
    return false;
  if (!require(plainroot_ui_dropdown_get_value_v1(
                   dropdown, &selected, &has_selection) ==
                   PLAINROOT_UI_RESULT_OK &&
                   has_selection == 1 && selected == 1,
               "Lua dropdown initializes its selected option"))
    return false;
  if (!require(get_number(fixture.view, "priority", &binding_value) &&
                   binding_value == 1.0,
               "Lua dropdown initializes its numeric binding"))
    return false;

  std::array<char, 512> error{};
  if (!require(plainroot_toolkit_lua_view_set_number_v1(
                   fixture.view, "priority", 8, 2.0, error.data(),
                   error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   plainroot_ui_dropdown_get_value_v1(
                       dropdown, &selected, &has_selection) ==
                       PLAINROOT_UI_RESULT_OK &&
                   has_selection == 1 && selected == 2 &&
                   get_number(fixture.view, "priority", &binding_value) &&
                   binding_value == 2.0,
               "native numeric updates select the matching dropdown option"))
    return false;

  return require(plainroot_toolkit_lua_view_set_number_v1(
                     fixture.view, "priority", 8, 1.5, error.data(),
                     error.size()) != PLAINROOT_TOOLKIT_LUA_RESULT_OK,
                 "dropdown numeric bindings reject non-option values");
}

bool test_lua_todos_view_document() {
#ifndef PLAINROOT_TOOLKIT_LUA_TODOS_VIEW_PATH
  return require(false, "build provides the Lua todo view source path");
#else
  std::string document;
  if (!require(read_file(PLAINROOT_TOOLKIT_LUA_TODOS_VIEW_PATH, &document),
               "reads the Lua todo view source"))
    return false;

  const char task_id_name[] = "task_id";
  const plainroot_toolkit_lua_action_argument_definition_v1 task_id_argument{
      sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
      task_id_name, sizeof(task_id_name) - 1,
      PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64};
  const std::array actions{
      plainroot_toolkit_lua_action_definition_v1{
          sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.add", 9,
          nullptr, 0},
      plainroot_toolkit_lua_action_definition_v1{
          sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.edit", 10,
          &task_id_argument, 1},
      plainroot_toolkit_lua_action_definition_v1{
          sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.remove",
          12, &task_id_argument, 1},
  };
  const std::string_view field_names[] = {"title", "done", "has_description",
      "edit_label", "description", "priority", "created_at", "standard_priority", "high_priority"};
  std::array<plainroot_toolkit_lua_model_field_definition_v1, std::size(field_names)> fields{};
  for (size_t index = 0; index < fields.size(); ++index) {
    fields[index].struct_size = sizeof(fields[index]);
    fields[index].name_utf8 = field_names[index].data();
    fields[index].name_length = static_cast<uint32_t>(field_names[index].size());
    fields[index].value_type = index == 1 || index == 2 || index >= 7
        ? PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL :
        PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
  }
  const char collection_name[] = "tasks";
  plainroot_toolkit_lua_model_collection_v1 collection{};
  collection.struct_size = sizeof(collection);
  collection.name_utf8 = collection_name;
  collection.name_length = sizeof(collection_name) - 1;
  collection.key_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
  collection.fields = fields.data();
  collection.field_count = static_cast<uint32_t>(fields.size());
  ModelActionCapture capture;
  Fixture fixture;
  const bool initialized = fixture.initialize(
      document, capture_model_action, actions.data(),
      static_cast<uint32_t>(actions.size()), &capture, &collection, 1, 0,
      false, 1600.0F, 2400.0F, nullptr, ignore_row_edit);
  if (!initialized)
    std::cerr << "Lua todo fixture setup failed (result="
              << static_cast<int>(fixture.create_result)
              << ", error='" << fixture.create_error << "')\n";
  if (!require(initialized,
               "loads the complete Lua todo list document with sorting"))
    return false;

#ifndef PLAINROOT_TOOLKIT_LUA_TODOS_EDITOR_VIEW_PATH
  return require(false, "build provides the Lua todo editor source path");
#else
  std::string editor_document;
  if (!require(read_file(PLAINROOT_TOOLKIT_LUA_TODOS_EDITOR_VIEW_PATH,
                        &editor_document),
               "reads the Lua todo editor source"))
    return false;
  const std::array editor_actions{
      plainroot_toolkit_lua_action_definition_v1{
          sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.save", 10,
          nullptr, 0},
      plainroot_toolkit_lua_action_definition_v1{
          sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.cancel",
          12, nullptr, 0},
  };
  auto *editor_host = plainroot_ui_box_create_v1(
      fixture.context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  if (!require(editor_host != nullptr &&
                   plainroot_ui_widget_add_child_v1(fixture.parent,
                                                    editor_host) ==
                       PLAINROOT_UI_RESULT_OK,
               "creates the editor view host beside the task list"))
    return false;
  plainroot_toolkit_lua_view_options_v1 editor_view_options{};
  editor_view_options.struct_size = sizeof(editor_view_options);
  editor_view_options.application = &fixture.application;
  editor_view_options.action_event = capture_model_action;
  editor_view_options.action_definitions = editor_actions.data();
  editor_view_options.action_definition_count =
      static_cast<uint32_t>(editor_actions.size());
  editor_view_options.user_data = &capture;
  std::array<char, 1024> editor_error{};
  if (!require(plainroot_toolkit_lua_view_create_v1(
                   fixture.context, editor_host,
                   PLAINROOT_TOOLKIT_LUA_TODOS_EDITOR_VIEW_PATH,
                   &editor_view_options, &fixture.secondary_view,
                   editor_error.data(), editor_error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "loads the Lua todo dialog form with registered actions"))
    return false;

  if (!require(plainroot_toolkit_lua_view_form_accept_v1(
                   fixture.secondary_view, editor_error.data(),
                   editor_error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR,
               "keeps the new-task form empty until the user enters a title"))
    return false;

  auto *editor_root =
      plainroot_toolkit_lua_view_get_root_v1(fixture.secondary_view);
  if (!require(editor_root != nullptr &&
                   plainroot_ui_widget_remove_child_v1(editor_host,
                                                       editor_root) ==
                       PLAINROOT_UI_RESULT_OK,
               "detaches the Lua editor for modal presentation"))
    return false;
  plainroot_ui_modal_options_v1 modal_options{};
  modal_options.struct_size = sizeof(modal_options);
  modal_options.dismiss_on_escape = 1;
  modal_options.dismiss_on_backdrop = 1;
  modal_options.width = 560.0F;
  ModalDismissCapture dismissed;
  if (!require(plainroot_ui_context_show_modal_v1(
                   fixture.context, editor_root, &modal_options,
                   capture_modal_dismiss, &dismissed) == PLAINROOT_UI_RESULT_OK,
               "presents the Lua editor as a modal"))
    return false;

  plainroot_ui_text_input_state_v1 text_input{};
  text_input.struct_size = sizeof(text_input);
  if (!require(plainroot::toolkit::tasks::focus_editor_title(fixture.context, editor_root) &&
               plainroot_ui_context_get_text_input_v1(fixture.context, &text_input) ==
                   PLAINROOT_UI_RESULT_OK && text_input.field_id != 0 && !text_input.multiline,
               "opens the editor with the title ready for keyboard input"))
    return false;

  for (const auto &[width, height] :
       std::array<std::pair<float, float>, 4>{{{390.0F, 844.0F},
                                               {768.0F, 1024.0F},
                                               {1366.0F, 768.0F},
                                               {320.0F, 320.0F}}}) {
    plainroot_ui_rect_v1 bounds{};
    bounds.struct_size = sizeof(bounds);
    bounds.width = width;
    bounds.height = height;
    if (!require(plainroot_ui_context_layout_v1(fixture.context,
                                               &bounds) ==
                     PLAINROOT_UI_RESULT_OK,
                 "lays out the Lua task editor at adaptive reference sizes"))
      return false;
  }
  const bool dismissed_ok =
      plainroot_ui_context_dismiss_modal_v1(fixture.context) ==
          PLAINROOT_UI_RESULT_OK &&
      dismissed.called;
  return require(dismissed_ok,
                 "dismisses the Lua editor and returns modal completion");
#endif
#endif
}

bool test_old_options_prefix() {
  Fixture fixture;
  if (fixture.font.empty())
    return require(false, "loads a test font for Lua view fixtures");

  plainroot_ui_context_options_v1 ui_options{};
  ui_options.struct_size = sizeof(ui_options);
  ui_options.font_data = fixture.font.data();
  ui_options.font_data_size = fixture.font.size();
  ui_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  ui_options.language = "en";
  fixture.context = plainroot_ui_context_create_v1(&ui_options);
  if (fixture.context == nullptr)
    return require(false, "creates UI context for old options prefix");
  fixture.parent = plainroot_ui_box_create_v1(
      fixture.context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  if (fixture.parent == nullptr)
    return require(false, "creates parent for old options prefix");

  const auto suffix = std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count();
  fixture.path = std::filesystem::temp_directory_path() /
                 ("plainroot-toolkit-lua-prefix-" + std::to_string(suffix) +
                  ".lua");
  if (!write_file(fixture.path,
                  "return { api_version = 1, root = { type = 'label', "
                  "text = 'legacy options' } }"))
    return require(false, "writes legacy local-only Lua document");
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = offsetof(plainroot_toolkit_lua_view_options_v1,
                                 application);
  std::array<char, 512> error{};
  const auto result = plainroot_toolkit_lua_view_create_v1(
      fixture.context, fixture.parent, fixture.path.c_str(), &options,
      &fixture.view, error.data(), error.size());
  if (!require(result == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "accepts the previous Lua view options struct size"))
    return false;
  if (plainroot_ui_context_set_root_v1(fixture.context, fixture.parent) !=
          PLAINROOT_UI_RESULT_OK)
    return require(false, "sets root for legacy options test");
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = 640.0F;
  bounds.height = 480.0F;
  if (plainroot_ui_context_layout_v1(fixture.context, &bounds) !=
      PLAINROOT_UI_RESULT_OK)
    return require(false, "lays out legacy options test");
  const auto destroy_result = plainroot_toolkit_lua_view_destroy_v1(
      fixture.view, error.data(), error.size());
  fixture.view = nullptr;
  return require(destroy_result == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
                 "destroys a view created with the previous options prefix");
}

bool test_typed_host_actions_and_reload() {
  Fixture fixture;
  ActionCapture capture;
  const char action_id[] = "tasks.remove";
  const char task_id_name[] = "task_id";
  const char note_name[] = "note";
  const char force_name[] = "force";
  const char offset_name[] = "offset";
  const char amount_name[] = "amount";
  const std::array arguments{
      plainroot_toolkit_lua_action_argument_definition_v1{
          sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
          task_id_name, sizeof(task_id_name) - 1,
          PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64},
      plainroot_toolkit_lua_action_argument_definition_v1{
          sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
          note_name, sizeof(note_name) - 1,
          PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT},
      plainroot_toolkit_lua_action_argument_definition_v1{
          sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
          force_name, sizeof(force_name) - 1,
          PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL},
      plainroot_toolkit_lua_action_argument_definition_v1{
          sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
          offset_name, sizeof(offset_name) - 1,
          PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64},
      plainroot_toolkit_lua_action_argument_definition_v1{
          sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
          amount_name, sizeof(amount_name) - 1,
          PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64},
  };
  const plainroot_toolkit_lua_action_definition_v1 definition{
      sizeof(plainroot_toolkit_lua_action_definition_v1), action_id,
      sizeof(action_id) - 1, arguments.data(),
      static_cast<uint32_t>(arguments.size())};
  if (fixture.font.empty() ||
      !require(fixture.initialize(make_action_document(17, "initial", "2.5"),
                                  capture_action, &definition, 1, &capture),
               "creates a view with a typed, allowlisted host action"))
    return false;

  if (!require(activate_action_button(fixture.view) && capture.calls == 1 &&
                   capture.valid_payload && capture.action_id == action_id &&
                   capture.task_id == 17 && capture.note == "initial" &&
                   capture.force && capture.offset == -3 &&
                   std::abs(capture.amount - 2.5) < 1e-9,
               "dispatches copied typed scalar arguments to the host"))
    return false;

  std::array<char, 512> error{};
  if (!require(write_file(fixture.path,
                          make_action_document(99, "invalid", "'not-a-number'")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                   activate_action_button(fixture.view) &&
                   capture.calls == 2 && capture.valid_payload &&
                   capture.task_id == 17 && capture.note == "initial",
               "rejects an invalid action reload and keeps the live action"))
    return false;

  if (!require(write_file(fixture.path,
                          make_action_document(99, "unregistered", "4.0",
                                               "tasks.erase")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                   activate_action_button(fixture.view) &&
                   capture.calls == 3 && capture.valid_payload &&
                   capture.task_id == 17 && capture.note == "initial",
               "rejects actions outside the host allowlist"))
    return false;

  if (!require(write_file(fixture.path,
                          make_action_document(42, "reloaded", "7.25")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   activate_action_button(fixture.view) &&
                   capture.calls == 4 && capture.valid_payload &&
                   capture.task_id == 42 && capture.note == "reloaded" &&
                   std::abs(capture.amount - 7.25) < 1e-9,
               "retains host action schemas across a successful reload"))
    return false;
  return true;
}

bool test_host_model_repeat_and_refresh() {
  Fixture fixture;
  ModelActionCapture capture;
  const char action_id[] = "tasks.remove";
  const char task_id_name[] = "task_id";
  const plainroot_toolkit_lua_action_argument_definition_v1 action_argument{
      sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
      task_id_name, sizeof(task_id_name) - 1,
      PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64};
  const plainroot_toolkit_lua_action_definition_v1 action_definition{
      sizeof(plainroot_toolkit_lua_action_definition_v1), action_id,
      sizeof(action_id) - 1, &action_argument, 1};
  const char id_field_name[] = "id";
  const char title_field_name[] = "title";
  const std::array field_definitions{
      plainroot_toolkit_lua_model_field_definition_v1{
          sizeof(plainroot_toolkit_lua_model_field_definition_v1),
          id_field_name, sizeof(id_field_name) - 1,
          PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64},
      plainroot_toolkit_lua_model_field_definition_v1{
          sizeof(plainroot_toolkit_lua_model_field_definition_v1),
          title_field_name, sizeof(title_field_name) - 1,
          PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT},
  };
  const auto u64_value = [](uint64_t value) {
    plainroot_toolkit_lua_model_value_v1 result{};
    result.struct_size = sizeof(result);
    result.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
    result.value.u64 = value;
    return result;
  };
  const auto text_value = [](const char *text) {
    plainroot_toolkit_lua_model_value_v1 result{};
    result.struct_size = sizeof(result);
    result.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
    result.value.text.data = text;
    result.value.text.size = static_cast<uint32_t>(std::char_traits<char>::length(text));
    return result;
  };
  const std::array<std::array<plainroot_toolkit_lua_model_value_v1, 2>, 2>
      initial_values{{
          {u64_value(11), text_value("Task eleven")},
          {u64_value(22), text_value("Task twenty-two")},
      }};
  std::array<plainroot_toolkit_lua_model_item_v1, 2> initial_items{};
  for (size_t index = 0; index < initial_items.size(); ++index) {
    initial_items[index].struct_size = sizeof(initial_items[index]);
    initial_items[index].key = u64_value(index == 0 ? 11 : 22);
    initial_items[index].fields = initial_values[index].data();
    initial_items[index].field_count =
        static_cast<uint32_t>(initial_values[index].size());
  }
  const char collection_name[] = "tasks";
  plainroot_toolkit_lua_model_collection_v1 collection{};
  collection.struct_size = sizeof(collection);
  collection.name_utf8 = collection_name;
  collection.name_length = sizeof(collection_name) - 1;
  collection.key_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
  collection.fields = field_definitions.data();
  collection.field_count = static_cast<uint32_t>(field_definitions.size());
  collection.items = initial_items.data();
  collection.item_count = static_cast<uint32_t>(initial_items.size());

  if (fixture.font.empty() ||
      !require(fixture.initialize(make_repeat_document(), capture_model_action,
                                  &action_definition, 1, &capture, &collection,
                                  1),
               "creates a repeated Lua view from a host model snapshot"))
    return false;

  if (!require(plainroot_toolkit_lua_view_set_image_resource_v1(
                   fixture.view, "task_art", 8, 42, 48, 32) == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "assigns a shared image resource to repeated decorative widgets"))
    return false;

  if (!require(activate_model_row(fixture.view, 0) && capture.calls == 1 &&
                   capture.valid && capture.task_id == 11 &&
                   activate_model_row(fixture.view, 1) && capture.calls == 2 &&
                   capture.valid && capture.task_id == 22,
               "binds repeated row actions to each typed stable item key"))
    return false;

  if (!require(widget_accessible_name_is(model_row_action(fixture.view, 0),
                                         "Task eleven") &&
                   widget_accessible_name_is(model_row_action(fixture.view, 1),
                                             "Task twenty-two"),
               "uses each model field as its row action accessible name"))
    return false;

  auto *row_eleven = model_row_widget(fixture.view, 0);
  auto *row_twenty_two = model_row_widget(fixture.view, 1);
  auto *button_twenty_two = model_row_action(fixture.view, 1);
  uint64_t row_twenty_two_id = 0;
  if (!require(row_eleven != nullptr && row_twenty_two != nullptr &&
                   widget_accessibility_id(row_twenty_two,
                                           &row_twenty_two_id) &&
                   focus_widget(button_twenty_two),
               "focuses a control inside a repeated row"))
    return false;

  std::array<char, 512> error{};
  if (!require(plainroot_toolkit_lua_view_set_collection_v1(
                   fixture.view, &collection, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   model_row_widget(fixture.view, 0) == row_eleven &&
                   model_row_widget(fixture.view, 1) == row_twenty_two &&
                   widget_is_focused(button_twenty_two),
               "retains unchanged row widgets and focus across refresh"))
    return false;

  const std::array reordered_items{initial_items[1], initial_items[0]};
  collection.items = reordered_items.data();
  collection.item_count = static_cast<uint32_t>(reordered_items.size());
  if (!require(plainroot_toolkit_lua_view_set_collection_v1(
                   fixture.view, &collection, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   model_row_widget(fixture.view, 0) == row_twenty_two &&
                   model_row_widget(fixture.view, 1) == row_eleven &&
                   widget_is_focused(button_twenty_two),
               "reorders keyed rows without transferring focus"))
    return false;

  if (!require(activate_model_row(fixture.view, 0) && capture.calls == 3 &&
                   capture.valid && capture.task_id == 22 &&
                   activate_model_row(fixture.view, 1) && capture.calls == 4 &&
                   capture.valid && capture.task_id == 11,
               "keeps keyed row actions attached to their original items"))
    return false;

  const std::array updated_values{
      u64_value(22), text_value("Updated task twenty-two")};
  plainroot_toolkit_lua_model_item_v1 updated_item{};
  updated_item.struct_size = sizeof(updated_item);
  updated_item.key = u64_value(22);
  updated_item.fields = updated_values.data();
  updated_item.field_count = static_cast<uint32_t>(updated_values.size());
  const std::array changed_items{updated_item, initial_items[0]};
  collection.items = changed_items.data();
  collection.item_count = static_cast<uint32_t>(changed_items.size());
  if (!require(focus_widget(button_twenty_two),
               "keeps the intended row action focused before content update"))
    return false;
  const auto changed_result = plainroot_toolkit_lua_view_set_collection_v1(
      fixture.view, &collection, error.data(), error.size());
  if (!require(changed_result == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "refreshes a changed model row"))
    return false;
  if (!require(plainroot_toolkit_lua_view_set_image_resource_v1(
                   fixture.view, "task_art", 8, 43, 64, 32) == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "updates the images in both a retained row and a replacement row"))
    return false;
  uint64_t updated_row_twenty_two_id = 0;
  if (!require(widget_accessibility_id(model_row_widget(fixture.view, 0),
                                       &updated_row_twenty_two_id) &&
                   updated_row_twenty_two_id != row_twenty_two_id &&
                   model_row_widget(fixture.view, 1) == row_eleven,
               "rebuilds changed rows while retaining unchanged rows"))
    return false;
  if (!require(widget_is_focused(model_row_action(fixture.view, 0)),
               "restores focus to the same key after its row changes"))
    return false;
  if (!require(widget_accessible_name_is(model_row_action(fixture.view, 0),
                                         "Updated task twenty-two"),
               "refreshes model-backed accessible names with changed rows"))
    return false;

  if (!require(activate_model_row(fixture.view, 0) && capture.calls == 5 &&
                   capture.valid && capture.task_id == 22 &&
                   activate_model_row(fixture.view, 1) && capture.calls == 6 &&
                   capture.valid && capture.task_id == 11,
               "rebinds changed row actions to the updated model item"))
    return false;

  collection.items = initial_items.data();
  collection.item_count = static_cast<uint32_t>(initial_items.size());
  uint64_t reverted_row_twenty_two_id = 0;
  if (!require(plainroot_toolkit_lua_view_set_collection_v1(
                   fixture.view, &collection, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   model_row_widget(fixture.view, 0) == row_eleven &&
                   widget_accessibility_id(model_row_widget(fixture.view, 1),
                                           &reverted_row_twenty_two_id) &&
                   reverted_row_twenty_two_id != row_twenty_two_id &&
                   focus_widget(model_row_action(fixture.view, 1)),
               "focuses the last row before testing previous-row fallback"))
    return false;

  collection.items = &initial_items[0];
  collection.item_count = 1;
  if (!require(plainroot_toolkit_lua_view_set_collection_v1(
                   fixture.view, &collection, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   model_row_widget(fixture.view, 0) == row_eleven &&
                   widget_is_focused(model_row_action(fixture.view, 0)),
               "moves focus to the previous surviving row when the last row is removed"))
    return false;

  if (!require(activate_model_row(fixture.view, 0) && capture.calls == 7 &&
                   capture.valid && capture.task_id == 11,
               "preserves surviving row actions after removal"))
    return false;

  std::array<plainroot_toolkit_lua_model_item_v1, 2> duplicate_items{};
  std::array<std::array<plainroot_toolkit_lua_model_value_v1, 2>, 2>
      duplicate_values{{
          {u64_value(22), text_value("First")},
          {u64_value(23), text_value("Second")},
      }};
  for (size_t index = 0; index < duplicate_items.size(); ++index) {
    duplicate_items[index].struct_size = sizeof(duplicate_items[index]);
    duplicate_items[index].key = u64_value(22);
    duplicate_items[index].fields = duplicate_values[index].data();
    duplicate_items[index].field_count = 2;
  }
  collection.items = duplicate_items.data();
  collection.item_count = static_cast<uint32_t>(duplicate_items.size());
  const auto duplicate_result = plainroot_toolkit_lua_view_set_collection_v1(
      fixture.view, &collection, error.data(), error.size());
  if (!require(duplicate_result == PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR &&
                   activate_model_row(fixture.view, 0) && capture.calls == 8 &&
                   capture.valid && capture.task_id == 11,
               "rejects duplicate keys without replacing the live rows"))
    return false;

  const auto *row_before_reload = model_row_widget(fixture.view, 0);
  if (!require(plainroot_toolkit_lua_view_reload_v1(
                   fixture.view, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   model_row_widget(fixture.view, 0) == row_before_reload &&
                   widget_is_focused(model_row_action(fixture.view, 0)) &&
                   activate_model_row(fixture.view, 0) && capture.calls == 9 &&
                   capture.valid && capture.task_id == 11,
               "retains unchanged rows and the current model on Lua reload"))
    return false;

  auto *row_before_template_change = model_row_widget(fixture.view, 0);
  uint64_t row_before_template_change_id = 0;
  if (!require(widget_accessibility_id(row_before_template_change,
                                      &row_before_template_change_id),
               "reads the current row identity before template reload"))
    return false;
  uint64_t row_after_template_change_id = 0;
  if (!require(write_file(fixture.path, make_repeat_document("Delete")) &&
                   plainroot_toolkit_lua_view_reload_v1(
                       fixture.view, error.data(), error.size()) ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                   widget_accessibility_id(model_row_widget(fixture.view, 0),
                                           &row_after_template_change_id) &&
                   row_after_template_change_id !=
                       row_before_template_change_id &&
                   widget_is_focused(model_row_action(fixture.view, 0)) &&
                   activate_model_row(fixture.view, 0) && capture.calls == 10 &&
                   capture.valid && capture.task_id == 11,
               "rebuilds rows when their Lua template changes"))
    return false;
  return true;
}

bool test_search_focus_after_collection_update() {
  const std::string document = R"(return {api_version=1,root={type='column',children={
    {type='search_field',accessible_name='Search tasks',binding='search',value='café'},
    {type='repeat',collection='tasks',template={type='label',text={item='title'}}}
  }}})";
  using Field = plainroot_toolkit_model_field_definition_v1;
  using Value = plainroot_toolkit_model_value_v1;
  using Item = plainroot_toolkit_model_item_v1;
  const Field fields[] = {{sizeof(Field), "title", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT}};
  Value title{sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT, {}};
  title.value.text = {"Draft", 5};
  Value id{sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_U64, {}};
  id.value.u64 = 1;
  const Item item{sizeof(Item), id, &title, 1};
  plainroot_toolkit_model_collection_v1 collection{
      sizeof(collection), "tasks", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_U64,
      fields, 1, &item, 1};
  Fixture fixture;
  if (!fixture.initialize(document, nullptr, nullptr, 0, nullptr, &collection, 1))
    return false;
  auto *search = view_child(fixture.view, 0);
  if (!focus_widget(search) || plainroot_ui_widget_accessible_select_text_v1(search, 1, 5))
    return false;
  collection.items = nullptr;
  collection.item_count = 0;
  if (!require(plainroot_toolkit_lua_view_set_collection_v1(fixture.view, &collection,
                 nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "replace a collection next to a focused search field"))
    return false;

  search = view_child(fixture.view, 0);
  plainroot_ui_accessible_details_v1 detail{};
  detail.struct_size = sizeof(detail);
  if (!require(widget_is_focused(search) &&
               !plainroot_ui_widget_accessible_details_v1(search, &detail) &&
               detail.anchor_byte == 1 && detail.caret_byte == 5,
               "collection replacement retains search focus and UTF-8 selection"))
    return false;
  if (plainroot_ui_context_insert_text_v1(fixture.context, "x", 1)) return false;
  const char *value = nullptr;
  uint32_t length = 0;
  return require(!plainroot_toolkit_lua_view_get_string_v1(fixture.view, "search", 6,
                     &value, &length, nullptr, 0) && std::string_view(value, length) == "cx",
                 "typing continues in the search field after the replacement");
}

bool test_writable_repeat() {
  const std::string document = R"(return {api_version=1,root={
    type='repeat',collection='tasks',template={type='column',children={
      {type='checkbox',text='',accessible_name={item='title'},binding={item='done'}},
      {type='text_field',accessible_name='Title',binding={item='title'}},
      {type='number_stepper',text='Points',min=0,max=10,step=1,binding={item='points'}},
      {type='label',text='Finished',visible_when={item='done'},enabled_state_key='prefs.enabled'},
      {type='label',text='Task',enabled_when={item='done'}},
      {type='button',text='Open',action='open',visible_state_key='prefs.enabled',
       arguments={key={key=true}}}
    }}}})";
  using Field = plainroot_toolkit_model_field_definition_v1;
  using Value = plainroot_toolkit_model_value_v1;
  const Field fields[] = {{sizeof(Field),"done",4,PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL},
      {sizeof(Field),"title",5,PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
      {sizeof(Field),"points",6,PLAINROOT_TOOLKIT_MODEL_VALUE_I64}};
  auto text = [](std::string_view str) {
    Value v{sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT, {}};
    v.value.text = {str.data(),static_cast<uint32_t>(str.size())};
    return v;
  };
  Value points{sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_I64, {}};
  points.value.i64 = 2;
  Value values[]{ {sizeof(Value), PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL, {}}, text("Draft"), points };
  using Item = plainroot_toolkit_model_item_v1;
  Item items[] = {{sizeof(Item),text("a:1"),values,3}, {sizeof(Item),text("b:2"),values,3}};
  plainroot_toolkit_model_collection_v1 collection{sizeof(collection),"tasks",5,
      PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT,fields,3,items,2};
  struct Capture {
    plainroot_toolkit_lua_view *view = nullptr;
    std::vector<std::string> changes;
    std::string opened;
    bool valid = true;
  } capture;
  const auto edited = [](void *data, const plainroot_toolkit_lua_row_edit_v1 *edit) {
    auto &c = *static_cast<Capture*>(data);
    c.valid &= std::string_view(edit->collection_utf8, edit->collection_length) == "tasks" &&
        edit->key.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT &&
        plainroot_toolkit_lua_view_reload_v1(c.view,nullptr,0) == PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR &&
        plainroot_toolkit_lua_view_destroy_v1(c.view,nullptr,0) == PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    std::string entry(edit->key.value.text.data, edit->key.value.text.size);
    entry += "/" + std::string(edit->field_utf8, edit->field_length) + "/";
    if (edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL)
      entry += edit->value.value.boolean ? "true" : "false";
    else if (edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT)
      entry.append(edit->value.value.text.data, edit->value.value.text.size);
    else if (edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64)
      entry += std::to_string(edit->value.value.i64);
    else c.valid = false;
    c.changes.push_back(entry);
  };
  Fixture fixture;
  const plainroot_toolkit_lua_action_argument_definition_v1 arg{
      sizeof(arg),"key",3,PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT};
  const plainroot_toolkit_lua_action_definition_v1 action{sizeof(action),"open",4,&arg,1};
  const auto open = [](void *data, const plainroot_toolkit_lua_action_event_v1 *action) {
    auto &c = *static_cast<Capture *>(data);
    if (action->argument_count != 1 || action->arguments[0].value_type != PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT)
      c.valid = false;
    else c.opened.assign(action->arguments[0].value.text.data,action->arguments[0].value.text.size);
  };
  if (!fixture.initialize(document,open,&action,1,&capture,&collection,1,0,false,640,480,nullptr,edited))
    return false;
  capture.view = fixture.view;
  auto row = [&](size_t index) { return view_child(fixture.view,index); };
  auto publish = [&] { return plainroot_toolkit_lua_view_set_collection_v1(
      fixture.view,&collection,nullptr,0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK; };
  auto enabled = [](plainroot_ui_widget *w) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return !plainroot_ui_widget_accessibility_v1(w,&info) && (info.state & PLAINROOT_UI_WIDGET_STATE_ENABLED);
  };
  auto *first = row(0);
  auto *second = row(1);
  std::swap(items[0],items[1]);
  if (!require(publish() && row(0) == second && row(1) == first &&
               !plainroot_toolkit_lua_view_reload_v1(fixture.view,nullptr,0) && row(1) == first &&
               widget_child(first,4) == nullptr && !enabled(widget_child(first,3)),
               "reorder and reload retain keyed editors and item conditions")) return false;
  const auto rect = plainroot_ui_rect_v1{sizeof(plainroot_ui_rect_v1),0,0,640,480};
  if (plainroot_ui_context_layout_v1(fixture.context,&rect)) return false;
  plainroot_ui_accessibility_info_v1 checkbox_info{};
  checkbox_info.struct_size = sizeof(checkbox_info);
  if (!require(plainroot_ui_widget_accessibility_v1(widget_child(first, 0), &checkbox_info) ==
                   PLAINROOT_UI_RESULT_OK &&
               std::string_view(checkbox_info.name_utf8, checkbox_info.name_length) == "Draft",
               "a checkbox without visible text gets its task name from the model"))
    return false;
  if (!require(!plainroot_ui_widget_accessibility_perform_action_v1(widget_child(first,0),
          PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) && focus_widget(widget_child(first,1)) &&
          !plainroot_ui_context_insert_text_v1(fixture.context,"!",1) &&
          !plainroot_ui_widget_accessibility_perform_action_v1(widget_child(first,2),
          PLAINROOT_UI_ACCESSIBILITY_ACTION_INCREMENT) && capture.valid && capture.changes.size() == 3 &&
          capture.changes[0] == "a:1/done/true" && capture.changes[1].starts_with("a:1/title/") &&
          capture.changes[1].find('!') != std::string::npos && capture.changes[2] == "a:1/points/3",
          "callbacks carry collection, stable key, field and original scalar type")) return false;
  if (!focus_widget(widget_child(first,1)) ||
      plainroot_ui_widget_accessible_select_text_v1(widget_child(first,1),1,3)) return false;
  values[2].value.i64 = 50;
  if (!require(!publish() && row(1) == first && capture.changes.size() == 3,
               "invalid model update preserves mounted row editors without feedback")) return false;
  values[2].value.i64 = 2;
  if (!require(publish() && row(0) == second && row(1) != first && capture.changes.size() == 3,
               "republishing the host snapshot restores a declined edit and retains clean siblings")) return false;
  plainroot_ui_accessible_details_v1 detail{};
  detail.struct_size = sizeof(detail);
  if (!require(widget_is_focused(widget_child(row(1),1)) &&
               !plainroot_ui_widget_accessible_details_v1(widget_child(row(1),1), &detail) &&
               detail.anchor_byte == 1 && detail.caret_byte == 3,
               "focus and text selection stay on the same field after a published row replacement")) return false;
  values[0].value.boolean = 1;
  if (!require(publish() && widget_accessible_name_is(widget_child(row(0),3),"Finished") &&
               !enabled(widget_child(row(0),3)) && enabled(widget_child(row(0),4)),
               "publishing Boolean item fields updates visibility and enablement")) return false;
  auto *retained_label = widget_child(row(0),3);
  if (!require(publish() && widget_child(row(0),3) == retained_label &&
               set_values(fixture.store,fixture.name_key,"state",fixture.enabled_key,true,fixture.amount_key,1) &&
               dispatch_state(fixture) && enabled(retained_label) &&
               !plainroot_ui_widget_accessibility_perform_action_v1(widget_child(row(0),5),
                   PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) && capture.opened == "b:2",
               "global Boolean conditions track retained row widgets after recreation of the state listener")) return false;
  --collection.item_count;
  if (!require(publish() && row(1) == nullptr && !plainroot_ui_widget_accessibility_perform_action_v1(
          widget_child(row(0),0),PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) &&
          capture.changes.back() == "b:2/done/false",
          "removing an edited key preserves the remaining editor's callback identity")) return false;
  auto bad = document;
  replace_once(&bad,"visible_when={item='done'}","visible_when={item='title'}");
  if (!write_file(fixture.path,bad)) return false;
  return require(plainroot_toolkit_lua_view_reload_v1(fixture.view,nullptr,0) ==
                 PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT && row(0),
                 "rejecting a mismatched condition leaves the live view usable");
}

bool test_numeric_row_edits() {
  const std::string document = R"(return {api_version=1,root={type='repeat',collection='rows',
    template={type='column',children={
      {type='slider',text='Scale',binding={item='scale'},min=0,max=2,step=0.25},
      {type='dropdown',placeholder='Priority',accessible_name='Priority',binding={item='priority'},
       options={{value=0,label='Low'},{value=2,label='High'}}}
    }}}})";
  using Value = plainroot_toolkit_model_value_v1;
  const plainroot_toolkit_model_field_definition_v1 fields[] = {
      {sizeof(*fields),"scale",5,PLAINROOT_TOOLKIT_MODEL_VALUE_F64},
      {sizeof(*fields),"priority",8,PLAINROOT_TOOLKIT_MODEL_VALUE_U64}};
  Value values[] = {{sizeof(Value),PLAINROOT_TOOLKIT_MODEL_VALUE_F64,{}},
                    {sizeof(Value),PLAINROOT_TOOLKIT_MODEL_VALUE_U64,{}}};
  values[0].value.f64 = 0.5;
  Value key{sizeof(Value),PLAINROOT_TOOLKIT_MODEL_VALUE_I64,{}};
  key.value.i64 = INT64_MIN;
  const plainroot_toolkit_model_item_v1 item{sizeof(item),key,values,2};
  const plainroot_toolkit_model_collection_v1 collection{
      sizeof(collection),"rows",4,key.value_type,fields,2,&item,1};
  struct Changes { size_t calls = 0; bool valid = true; } changes;
  const auto edited = [](void *raw, const plainroot_toolkit_lua_row_edit_v1 *edit) {
    auto &c = *static_cast<Changes*>(raw);
    c.valid &= edit->key.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64 && edit->key.value.i64 == INT64_MIN;
    if (c.calls++ == 0)
      c.valid &= edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_F64 && edit->value.value.f64 == 0.75;
    else
      c.valid &= edit->value.value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64 && edit->value.value.u64 == 2;
  };
  Fixture fixture;
  if (!fixture.initialize(document,nullptr,nullptr,0,&changes,&collection,1,0,false,640,480,nullptr,edited)) return false;
  auto *row = view_child(fixture.view,0);
  return require(changes.calls == 0 &&
                 !plainroot_ui_widget_accessibility_perform_action_v1(widget_child(row,0),
                     PLAINROOT_UI_ACCESSIBILITY_ACTION_INCREMENT) &&
                 !plainroot_ui_dropdown_set_value_v1(widget_child(row,1),2) &&
                 changes.calls == 2 && changes.valid,
                 "numeric edits preserve fractional and unsigned types with a signed 64-bit key");
}

bool test_repeat_expansion_byte_limit() {
  constexpr uint32_t item_count = 256;
  constexpr uint32_t label_count = 14;
  const std::string title(3800, 'x');
  std::string document =
      "return { api_version = 1, root = { type = 'repeat', "
      "collection = 'tasks', template = { type = 'column', children = {";
  for (uint32_t label = 0; label < label_count; ++label)
    document += "{ type = 'label', text = { item = 'title' } },";
  document += "} } } }";

  const char title_field_name[] = "title";
  const std::array fields{
      plainroot_toolkit_lua_model_field_definition_v1{
          sizeof(plainroot_toolkit_lua_model_field_definition_v1),
          title_field_name, sizeof(title_field_name) - 1,
          PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT},
  };
  std::vector<plainroot_toolkit_lua_model_value_v1> values(item_count);
  std::vector<plainroot_toolkit_lua_model_item_v1> items(item_count);
  for (uint32_t index = 0; index < item_count; ++index) {
    values[index].struct_size = sizeof(values[index]);
    values[index].value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
    values[index].value.text.data = title.data();
    values[index].value.text.size = static_cast<uint32_t>(title.size());

    items[index].struct_size = sizeof(items[index]);
    items[index].key.struct_size = sizeof(items[index].key);
    items[index].key.value_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
    items[index].key.value.u64 = index + 1;
    items[index].fields = &values[index];
    items[index].field_count = 1;
  }
  const char collection_name[] = "tasks";
  plainroot_toolkit_lua_model_collection_v1 collection{};
  collection.struct_size = sizeof(collection);
  collection.name_utf8 = collection_name;
  collection.name_length = sizeof(collection_name) - 1;
  collection.key_type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
  collection.fields = fields.data();
  collection.field_count = static_cast<uint32_t>(fields.size());
  collection.items = items.data();
  collection.item_count = item_count;

  Fixture fixture;
  if (fixture.font.empty()) return false;
  const bool initialized = fixture.initialize(
      document, nullptr, nullptr, 0, nullptr, &collection, 1, 4096, true);
  return require(!initialized &&
                     fixture.create_result ==
                         PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR &&
                     fixture.view == nullptr &&
                     fixture.create_error.find(
                         "expanded repeat data exceeds its aggregate byte limit") !=
                         std::string::npos,
                 "rejects repeated string expansion beyond its aggregate limit");
}

bool test_adaptive_grid_document() {
  const std::string document =
      "return { api_version = 1, root = { type = 'adaptive_grid', "
      "min_column_width = 280, max_columns = 3, spacing = 16, "
      "children = { { type = 'label', text = 'League' }, "
      "{ type = 'label', text = 'Tournament' }, "
      "{ type = 'label', text = 'Open match' } } } }";
  for (const float width : {390.0F, 768.0F, 1366.0F}) {
    Fixture fixture;
    if (!require(fixture.initialize(document, nullptr, nullptr, 0, nullptr,
                                    nullptr, 0, 0, false, width, 844.0F),
                 "lays out adaptive Lua grids at phone, tablet, and laptop widths"))
      return false;
    const auto *grid = plainroot_toolkit_lua_view_get_root_v1(fixture.view);
    std::array<plainroot_ui_rect_v1, 3> cells{};
    for (size_t index = 0; index < cells.size(); ++index) {
      const plainroot_ui_widget *child = nullptr;
      cells[index].struct_size = sizeof(cells[index]);
      if (!require(plainroot_ui_widget_accessibility_child_at_v1(
                       grid, index, &child) == PLAINROOT_UI_RESULT_OK &&
                       plainroot_ui_widget_bounds_v1(child, &cells[index]) ==
                           PLAINROOT_UI_RESULT_OK,
                   "exposes each adaptive grid cell"))
        return false;
    }
    const bool phone = width == 390.0F;
    const bool tablet = width == 768.0F;
    if (!require((phone && cells[0].y < cells[1].y &&
                  cells[1].y < cells[2].y) ||
                     (tablet && cells[0].y == cells[1].y &&
                      cells[1].y < cells[2].y) ||
                     (!phone && !tablet && cells[0].y == cells[1].y &&
                      cells[1].y == cells[2].y),
                 "reflows three cells into one, two, then three columns"))
      return false;
  }
  return true;
}

bool test_host_slot_document() {
  const std::string document = R"lua(return {
    api_version = 1,
    root = { type = "column", children = {
      { type = "slot", id = "graph_panel", flex = 1 },
    } },
  })lua";
  Fixture fixture;
  if (!require(fixture.initialize(document),
               "creates a Lua view with a host integration slot"))
    return false;
  auto *slot = plainroot_toolkit_lua_view_get_slot_v1(
      fixture.view, "graph_panel", sizeof("graph_panel") - 1);
  if (!require(slot != nullptr &&
                   plainroot_toolkit_lua_view_get_slot_v1(
                       fixture.view, "missing", sizeof("missing") - 1) ==
                       nullptr,
               "looks up only declared host slots"))
    return false;
  auto *host_label = plainroot_ui_label_create_v1(
      fixture.context, "Host content", sizeof("Host content") - 1,
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  if (!require(host_label != nullptr &&
                   plainroot_ui_widget_add_child_v1(slot, host_label) ==
                       PLAINROOT_UI_RESULT_OK,
               "attaches a native widget beneath a Lua-declared slot"))
    return false;
  size_t child_count = 0;
  if (!require(plainroot_ui_widget_accessibility_child_count_v1(
                   slot, &child_count) == PLAINROOT_UI_RESULT_OK &&
                   child_count == 1,
               "host slot participates in the ordinary UI tree"))
    return false;

  const std::string duplicate = R"lua(return {
    api_version = 1,
    root = { type = "column", children = {
      { type = "slot", id = "graph_panel" },
      { type = "slot", id = "graph_panel" },
    } },
  })lua";
  Fixture duplicate_fixture;
  return require(!duplicate_fixture.initialize(duplicate, nullptr, nullptr, 0,
                                               nullptr, nullptr, 0, 0, true) &&
                     duplicate_fixture.create_result ==
                         PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                     duplicate_fixture.view == nullptr,
                 "rejects duplicate host slot IDs transactionally");
}

bool test_date_time_picker_document() {
  const std::string document = R"lua(return {
    api_version = 1,
    root = { type = "column", children = {
      { type = "date_picker", binding = "day", accessible_name = "Start date",
        value = "2024-02-29", minimum = "2024-02-28", maximum = "2024-03-01",
        today = "2024-02-28", calendar = "hebrew", first_weekday = 1 },
      { type = "time_picker", binding = "clock", accessible_name = "Start time",
        value = "13:45", minimum = "13:30", maximum = "14:15",
        hour_cycle = 12, mode = "input", am_label = "a.m.", pm_label = "p.m.",
        dial_label = "Clock", input_label = "Keyboard" },
    } },
  })lua";
  Fixture fixture;
  if (!require(fixture.initialize(document, nullptr, nullptr, 0, nullptr,
                                  nullptr, 0, 0, false, 640.0F, 900.0F),
               "loads native date and time pickers"))
    return false;
  const auto picker = [&](std::string_view binding) {
    return plainroot_toolkit_lua_view_get_date_time_picker_v1(
        fixture.view, binding.data(), static_cast<uint32_t>(binding.size()));
  };
  auto* date_picker = picker("day");
  auto* time_picker = picker("clock");
  plainroot_core_civil_date_v1 date{sizeof(date), 0, 0, 0};
  const plainroot_core_civil_date_v1 outside_date{sizeof(date), 2024, 3, 2};
  plainroot_core_time_of_day_v1 time{sizeof(time), 0, 0, 0, 0};
  const plainroot_core_time_of_day_v1 outside_time{sizeof(time), 14, 16, 0, 0};
  const plainroot_core_time_of_day_v1 maximum{sizeof(time), 14, 15, 0, 0};
  uint32_t has_date = 0;
  uint32_t calendar = 0;
  uint32_t mode = 0;
  if (!require(date_picker && time_picker && !picker("unknown") &&
                   plainroot_ui_date_picker_get_date_v1(date_picker, &date, &has_date) ==
                       PLAINROOT_UI_RESULT_OK &&
                   has_date == 1 && date.year == 2024 && date.month == 2 && date.day == 29 &&
                   plainroot_ui_date_picker_get_calendar_system_v1(date_picker, &calendar) ==
                       PLAINROOT_UI_RESULT_OK && calendar == PLAINROOT_UI_CALENDAR_HEBREW &&
                   plainroot_ui_date_picker_set_date_v1(date_picker, &outside_date) ==
                       PLAINROOT_UI_RESULT_INVALID_ARGUMENT,
               "binds the authored civil date and preserves its bounds in the alternate calendar") ||
      !require(plainroot_ui_time_picker_get_time_v1(time_picker, &time) ==
                   PLAINROOT_UI_RESULT_OK && time.hour == 13 && time.minute == 45 &&
                   plainroot_ui_time_picker_get_mode_v1(time_picker, &mode) ==
                       PLAINROOT_UI_RESULT_OK && mode == PLAINROOT_UI_TIME_PICKER_INPUT &&
                   plainroot_ui_time_picker_set_time_v1(time_picker, &outside_time) ==
                       PLAINROOT_UI_RESULT_INVALID_ARGUMENT &&
                   plainroot_ui_time_picker_set_time_v1(time_picker, &maximum) ==
                       PLAINROOT_UI_RESULT_OK,
               "binds the authored wall-clock time, mode, and inclusive limits"))
    return false;

  std::array<char, 512> error{};
  const auto rejects = [&](std::string_view from, std::string_view to,
                           std::string_view diagnostic) {
    auto invalid = document;
    invalid.replace(invalid.find(from), from.size(), to);
    return require(write_file(fixture.path, invalid) &&
                       plainroot_toolkit_lua_view_reload_v1(
                           fixture.view, error.data(), error.size()) ==
                           PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                       std::string_view(error.data()).contains(diagnostic) &&
                       picker("clock") == time_picker &&
                       plainroot_ui_time_picker_get_time_v1(time_picker, &time) ==
                           PLAINROOT_UI_RESULT_OK && time.hour == 14 && time.minute == 15,
                   "rejects an invalid picker document without changing the live view");
  };
  if (!rejects("2024-02-29", "2025-02-29", "YYYY-MM-DD") ||
      !rejects("13:45", "13:65", "HH:MM") ||
      !rejects("14:15", "13:29", "inclusive") ||
      !rejects("binding = \"clock\"", "binding = \"day\"", "duplicate date/time picker binding"))
    return false;
  return require(write_file(fixture.path, document) &&
                     plainroot_toolkit_lua_view_reload_v1(
                         fixture.view, error.data(), error.size()) ==
                         PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     plainroot_ui_time_picker_get_time_v1(picker("clock"), &time) ==
                         PLAINROOT_UI_RESULT_OK && time.hour == 13 && time.minute == 45,
                 "reacquires a native picker with its authored selection after reload");
}

bool test_invalid_rich_text_documents() {
  const std::string prefix = R"lua(return { api_version = 1,
      root = { type = "rich_text", spans = {)lua";
  const auto rejects = [&](std::string spans, std::string_view message) {
    Fixture fixture;
    return require(!fixture.initialize(prefix + spans + "} } }", nullptr, nullptr, 0,
                                       nullptr, nullptr, 0, 0, true) &&
                       fixture.create_result == PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                       fixture.view == nullptr && std::string_view(fixture.create_error).contains(message),
                   "invalid rich text descriptors are rejected before mounting");
  };
  return rejects(R"lua({id = "same", text = "One"}, {id = "same", text = "Two"})lua",
                 "unique span identifier") &&
         rejects(R"lua({id = "link", text = "Guide", action = "https://example.test/"})lua",
                 "must name a host action") &&
         rejects(R"lua({id = "span", text = "Sample", style = "unknown"})lua",
                 "style is unsupported");
}

bool test_responsive_view_document() {
  const std::string document = R"lua(return {
    api_version = 1,
    root = {
      type = "responsive_view",
      default = { type = "column", children = {
        { type = "text_field", binding = "name", value = "Ada",
          accessible_name = "Name" },
        { type = "label", text = "Tablet layout" },
      } },
      rules = {
        { when = { width_class = "compact" }, view = {
          type = "column", children = {
            { type = "text_field", binding = "name", value = "Ada",
              accessible_name = "Name" },
            { type = "label", text = "Phone layout" },
          },
        } },
        { when = { width_class = "expanded" }, view = {
          type = "row", spacing = 12, children = {
            { type = "text_field", binding = "name", value = "Ada",
              accessible_name = "Name" },
            { type = "label", binding = "name" },
          },
        } },
      },
    },
  })lua";
  Fixture fixture;
  if (!require(fixture.initialize(document, nullptr, nullptr, 0, nullptr,
                                  nullptr, 0, 0, false, 390.0F, 800.0F),
               "creates and lays out a responsive Lua view")) {
    std::cerr << "responsive view error: " << fixture.create_error << '\n';
    return false;
  }
  auto *responsive = const_cast<plainroot_ui_widget *>(
      plainroot_toolkit_lua_view_get_root_v1(fixture.view));
  if (!require(responsive != nullptr,
               "gets the responsive Lua root"))
    return false;

  const std::array<std::pair<float, std::string_view>, 4> cases = {{
      {390.0F, "Phone layout"},
      {768.0F, "Tablet layout"},
      {900.0F, "Grace"},
      {1366.0F, "Tablet layout"},
  }};
  std::string binding_value;
  for (size_t index = 0; index < cases.size(); ++index) {
    plainroot_ui_rect_v1 rect{};
    rect.struct_size = sizeof(rect);
    rect.width = cases[index].first;
    rect.height = 800.0F;
    if (!require(plainroot_ui_context_layout_v1(fixture.context, &rect) ==
                     PLAINROOT_UI_RESULT_OK,
                 "resolves a Lua responsive view after a window resize"))
      return false;
    const plainroot_ui_widget *branch = nullptr;
    size_t accessible_count = 0;
    const plainroot_ui_widget *first_child = nullptr;
    const plainroot_ui_widget *second_child = nullptr;
    if (!require(plainroot_ui_responsive_view_get_active_v1(
                     responsive, &branch) == PLAINROOT_UI_RESULT_OK &&
                     branch != nullptr &&
                     plainroot_ui_widget_accessibility_child_count_v1(
                         responsive, &accessible_count) ==
                         PLAINROOT_UI_RESULT_OK && accessible_count == 1,
                 "Lua responsive root exposes exactly its active branch") ||
        !require(plainroot_ui_widget_accessibility_child_at_v1(
                     branch, 0, &first_child) == PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_widget_accessibility_child_at_v1(
                         branch, 1, &second_child) == PLAINROOT_UI_RESULT_OK,
                 "active Lua layout exposes its native children"))
      return false;

    if (index == 0) {
      if (!require(set_string(fixture.view, "name", "Grace"),
                   "edits the compact alternative's shared binding"))
        return false;
    }
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (!require(plainroot_ui_widget_accessibility_v1(second_child, &info) ==
                     PLAINROOT_UI_RESULT_OK && info.name_utf8 != nullptr &&
                     std::string_view(info.name_utf8, info.name_length) ==
                         cases[index].second,
                 "selects the expected declarative layout alternative") ||
        !require(get_string(fixture.view, "name", &binding_value) &&
                     binding_value == "Grace",
                 "shared binding changes survive responsive view switches"))
      return false;
  }

  const auto rejects = [](const std::string &bad_document,
                          std::string_view expected_error) {
    Fixture bad;
    if (bad.initialize(bad_document, nullptr, nullptr, 0, nullptr, nullptr,
                       0, 0, true))
      return require(false, "rejects an invalid responsive Lua definition");
    return require(bad.create_result ==
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
                       bad.create_error.find(expected_error) !=
                           std::string::npos,
                   "reports the responsive Lua validation error");
  };
  if (!rejects(
          "return { api_version = 1, root = { type = 'responsive_view', "
          "rules = { { when = { width_class = 'phone' }, view = "
          "{ type = 'label', text = 'Bad' } } } } }",
          "unsupported size class") ||
      !rejects(
          "return { api_version = 1, root = { type = 'responsive_view', "
          "rules = { { when = {}, view = { type = 'label', text = 'Bad' } } } } }",
          "must include a size class or bound") ||
      !rejects(
          "return { api_version = 1, root = { type = 'responsive_view', "
          "rules = { { when = { min_width = 100, max_width = 100 }, "
          "view = { type = 'label', text = 'Bad' } } } } }",
          "maximum must exceed its minimum") ||
      !rejects(
          "return { api_version = 1, root = { type = 'responsive_view' } }",
          "requires a default branch"))
    return false;

  Fixture no_match;
  const std::string target_only = R"lua(return {
    api_version = 1,
    root = { type = "responsive_view", rules = {
      { when = { min_width = 7000 }, view = { type = "label", text = "Hidden" } },
    } },
  })lua";
  if (!require(no_match.initialize(target_only, nullptr, nullptr, 0, nullptr,
                                   nullptr, 0, 0, false, 640.0F, 480.0F),
               "creates a target-only Lua responsive view"))
    return false;
  const plainroot_ui_widget *active =
      plainroot_toolkit_lua_view_get_root_v1(no_match.view);
  const plainroot_ui_widget *active_branch = active;
  size_t child_count = 1;
  return require(plainroot_ui_responsive_view_get_active_v1(
                     active, &active_branch) == PLAINROOT_UI_RESULT_OK &&
                     active_branch == nullptr &&
                     plainroot_ui_widget_accessibility_child_count_v1(
                         active, &child_count) == PLAINROOT_UI_RESULT_OK &&
                     child_count == 0,
                 "hides the Lua target-only branch when no rule matches");
}

bool test_scoped_form_validation() {
  Fixture fixture;
  const std::string document =
      "return { api_version = 1, root = { type = 'column', children = {"
      "{ type = 'form_field', label = 'Event', binding = 'event', "
      "rules = { { type = 'nonblank', message = 'Enter an event' } }, "
      "children = { { type = 'text_field', value = '', binding = 'event', "
      "accessible_name = 'Event' } } },"
      "{ type = 'form_field', label = 'Player', binding = 'player', "
      "rules = { { type = 'nonblank', message = 'Enter a player' } }, "
      "children = { { type = 'text_field', value = 'Ada', binding = 'player', "
      "accessible_name = 'Player' } } } } } }";
  if (!require(fixture.initialize(document),
               "creates a view with independently submitted form fields"))
    return false;
  uint32_t valid = 0;
  std::array<char, 256> error{};
  const auto validate = [&](const char *binding, uint32_t length) {
    return plainroot_toolkit_lua_view_validate_field_v1(
        fixture.view, binding, length, &valid, error.data(), error.size());
  };
  return require(validate("player", 6) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     valid == 1,
                 "accepts a populated field while another field is blank") &&
         require(validate("event", 5) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     valid == 0,
                 "rejects only the submitted blank field");
}

bool test_bound_paragraph() {
  Fixture fixture;
  if (!fixture.initialize(R"(return { api_version = 1, root = {
      type = 'column', children = {
        { type = 'paragraph', text = 'Initial', binding = 'summary' },
        { type = 'label', binding = 'summary' },
      },
    } })", nullptr, nullptr, 0, nullptr, nullptr, 0, 0, false, 225, 240))
    return false;
  auto *paragraph = view_child(fixture.view, 0);
  auto *label = view_child(fixture.view, 1);
  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 225, 240};
  plainroot_ui_rect_v1 original{sizeof(original), 0, 0, 0, 0};
  if (plainroot_ui_widget_bounds_v1(paragraph, &original) != PLAINROOT_UI_RESULT_OK)
    return false;
  const std::string message = "A longer graph summary keeps every word visible in a narrow application window.";
  std::array<char, 512> error{};
  plainroot_ui_rect_v1 wrapped{sizeof(wrapped), 0, 0, 0, 0};
  return require(plainroot_toolkit_lua_view_set_string_v1(fixture.view, "summary", 7,
                     message.data(), message.size(), error.data(), error.size()) ==
                     PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     plainroot_ui_context_layout_v1(fixture.context, &bounds) == PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_widget_bounds_v1(paragraph, &wrapped) == PLAINROOT_UI_RESULT_OK &&
                     wrapped.height > original.height && widget_accessible_name_is(label, message),
                 "reflows a paragraph while updating another control that shares its binding");
}

bool test_manifest_view_validation() {
  Fixture fixture;
  if (!require(fixture.initialize(
                   "return { api_version = 1, root = { type = 'column' } }"),
               "creates a UI context for manifest view validation"))
    return false;

  TemporaryLuaFile manifest_file("plainroot-toolkit-lua-manifest");
  TemporaryLuaFile view_file("plainroot-toolkit-lua-manifest-view");
  if (!require(write_file(manifest_file.path(), make_manifest_document("name")),
               "writes a valid application manifest") ||
      !require(write_file(view_file.path(),
                          make_manifest_view_document("items", "name", "home")),
               "writes a view matching the application manifest"))
    return false;

  ManifestLease manifest;
  std::array<char, 1024> error{};
  if (!require(plainroot_toolkit_lua_application_manifest_load_v1(
                   manifest_file.path().c_str(), nullptr, &manifest.manifest,
                   error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "loads a manifest for view validation"))
    return false;

  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.application = &fixture.application;
  plainroot_toolkit_lua_manifest_view_source_v1 source{};
  source.struct_size = sizeof(source);
  source.resource_id_utf8 = "home";
  source.resource_id_length = 4;
  source.resolved_path_utf8 = view_file.path().c_str();
  source.view_options = &options;

  auto result = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest.manifest, fixture.context, &source, 1, error.data(),
      error.size());
  if (!require(result == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "accepts matching model, route, and form declarations")) {
    std::cerr << "manifest validation error: " << error.data() << '\n';
    return false;
  }

  if (!require(write_file(view_file.path(),
                          make_manifest_view_document("items", "other", "home")),
               "writes a view with a mismatched form binding"))
    return false;
  result = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest.manifest, fixture.context, &source, 1, error.data(),
      error.size());
  if (!require(result == PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
               "rejects form fields that differ from manifest declarations")) {
    std::cerr << "manifest validation error: " << error.data() << '\n';
    return false;
  }

  if (!require(write_file(view_file.path(),
                          make_manifest_view_document("unknown", "name", "home")),
               "writes a view with an undeclared model reference"))
    return false;
  result = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest.manifest, fixture.context, &source, 1, error.data(),
      error.size());
  if (!require(result != PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "rejects model references absent from the manifest")) {
    std::cerr << "manifest validation error: " << error.data() << '\n';
    return false;
  }

  if (!require(write_file(view_file.path(),
                          make_manifest_view_document("items", "name", "missing")),
               "writes a view with an undeclared route reference"))
    return false;
  result = plainroot_toolkit_lua_application_manifest_validate_views_v1(
      manifest.manifest, fixture.context, &source, 1, error.data(),
      error.size());
  if (!require(result != PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "rejects route references absent from the manifest")) {
    std::cerr << "manifest validation error: " << error.data() << '\n';
    return false;
  }
  return true;
}

bool test_directory_manifest_view_reloads() {
  char pattern[] = "/tmp/plainroot-toolkit-bundle-XXXXXX";
  if (!require(::mkdtemp(pattern) != nullptr, "creates a private view bundle"))
    return false;
  struct Directory {
    std::filesystem::path path;
    ~Directory() {
      std::error_code ignored;
      std::filesystem::remove_all(path, ignored);
    }
  } directory{pattern};
  const auto path = directory.path / "bundle";
  std::filesystem::create_directory(path);
  if (!require(write_file(path / "application.lua", make_manifest_document("name")) &&
               write_file(path / "view.lua", make_manifest_view_document("items", "name", "home")),
               "writes the manifest and view"))
    return false;
  std::filesystem::create_symlink("view.lua", path / "home.ui.lua");

  ManifestLease manifest;
  std::array<char, 1024> error{};
  const auto loaded = plainroot_toolkit_lua_application_manifest_load_from_directory_v1(
      path.c_str(), "application.lua", nullptr, &manifest.manifest,
      error.data(), error.size());
  if (!require(loaded == PLAINROOT_TOOLKIT_LUA_RESULT_OK, error.data())) return false;

  struct EditDuringTranslation {
    std::filesystem::path path;
    std::string replacement;
    bool written = false;
  } edit{path / "view.lua", make_manifest_view_document("items", "other", "home")};
  const plainroot_toolkit_lua_model_field_definition_v1 field{
      sizeof(field), "title", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT};
  const plainroot_toolkit_lua_model_collection_v1 collection{
      sizeof(collection), "items", 5, PLAINROOT_TOOLKIT_MODEL_VALUE_U64,
      &field, 1, nullptr, 0};
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.model_collections = &collection;
  options.model_collection_count = 1;
  options.user_data = &edit;
  options.translate = [](void *data, const char *, uint32_t,
                         const char *, uint32_t, uint32_t *) -> const char * {
    auto &edit = *static_cast<EditDuringTranslation *>(data);
    if (!edit.written) edit.written = write_file(edit.path, edit.replacement);
    return nullptr;
  };

  Fixture fixture;
  if (!require(fixture.initialize(
        "return { api_version = 1, root = { type = 'column' } }"),
        "creates a UI context for a directory-backed view")) return false;
  const auto created = plainroot_toolkit_lua_application_manifest_create_view_v1(
      manifest.manifest, fixture.context, fixture.parent, "home", 4,
      &options, &fixture.secondary_view, error.data(), error.size());
  if (!require(created == PLAINROOT_TOOLKIT_LUA_RESULT_OK && edit.written,
               "attaches the validated candidate even when its source changes during translation")) {
    std::cerr << error.data() << '\n';
    return false;
  }

  plainroot_toolkit_lua_application_manifest_release_v1(manifest.manifest);
  manifest.manifest = nullptr;
  const auto *root = plainroot_toolkit_lua_view_get_root_v1(fixture.secondary_view);
  const auto rejected = plainroot_toolkit_lua_view_reload_v1(
      fixture.secondary_view, error.data(), error.size());
  if (!require(rejected == PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT &&
               plainroot_toolkit_lua_view_get_root_v1(fixture.secondary_view) == root,
               "retains the live tree when new source disagrees with the manifest"))
    return false;

  if (!require(write_file(edit.path, make_manifest_view_document("items", "name", "home")),
               "restores a view matching the manifest")) return false;
  const auto reloaded = plainroot_toolkit_lua_view_reload_v1(
      fixture.secondary_view, error.data(), error.size());
  return require(reloaded == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                 plainroot_toolkit_lua_view_get_root_v1(fixture.secondary_view) != root,
                 "reloads through its retained manifest and directory after host release");
}

bool test_application_manifest_rejections_and_translation() {
  TemporaryLuaFile manifest_file("plainroot-toolkit-lua-manifest-matrix");
  std::array<char, 1024> error{};
  const auto expect_rejected = [&](const std::string &document,
                                   plainroot_toolkit_lua_result_v1 expected,
                                   const char *message) {
    if (!require(write_file(manifest_file.path(), document),
                 "writes a manifest rejection fixture"))
      return false;
    ManifestLease candidate;
    const auto result = plainroot_toolkit_lua_application_manifest_load_v1(
        manifest_file.path().c_str(), nullptr, &candidate.manifest,
        error.data(), error.size());
    return require(result == expected && candidate.manifest == nullptr,
                   message);
  };

  if (!expect_rejected(
          "return { manifest_version = 1",
          PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR,
          "rejects malformed Lua manifest syntax") ||
      !expect_rejected(
          "return {}\n--" + std::string(512U * 1024U, 'x') + "\n",
          PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR,
          "rejects a manifest source larger than 512 KiB"))
    return false;

  std::string excessive_resources = make_manifest_document("name");
  std::string resource_table =
      "resources = { views = { home = 'home.ui.lua'";
  for (uint32_t index = 0; index < 64; ++index) {
    const std::string id = "extra" + std::to_string(index);
    resource_table += ", " + id + " = '" + id + ".ui.lua'";
  }
  resource_table += " } }";
  if (!require(replace_once(
                   &excessive_resources,
                   "resources = { views = { home = 'home.ui.lua' } }",
                   resource_table),
               "prepares a manifest exceeding the resource count bound") ||
      !expect_rejected(excessive_resources,
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
                       "rejects a manifest collection exceeding its bound"))
    return false;

  std::string traversal = make_manifest_document("name");
  if (!require(replace_once(&traversal, "home.ui.lua", "../home.ui.lua"),
               "prepares a traversing resource path") ||
      !expect_rejected(traversal, PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
                       "rejects a manifest resource path that traverses upward"))
    return false;

  std::string duplicate = make_manifest_document("name");
  if (!require(replace_once(
                   &duplicate,
                   "routes = { { id = 'home', window = 'main', view = 'home' } },",
                   "routes = { { id = 'home', window = 'main', view = 'home' }, "
                   "{ id = 'home', window = 'main', view = 'home' } },"),
               "prepares a duplicate route ID") ||
      !expect_rejected(duplicate, PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
                       "rejects duplicate IDs in manifest collections"))
    return false;

  std::string unresolved = make_manifest_document("name");
  if (!require(replace_once(&unresolved, "window = 'main'",
                            "window = 'missing'"),
               "prepares an unresolved route reference") ||
      !expect_rejected(unresolved,
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
                       "rejects unresolved manifest references"))
    return false;

  std::string unsupported = make_manifest_document("name");
  if (!require(replace_once(&unsupported, "required_capabilities = {}",
                            "required_capabilities = { 'network.connect' }"),
               "prepares an unsupported capability declaration") ||
      !expect_rejected(unsupported,
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT,
                       "rejects a required capability absent from the host allowlist"))
    return false;

  if (!require(write_file(manifest_file.path(), make_manifest_document("name")),
               "writes a manifest for translation coverage"))
    return false;
  plainroot_toolkit_lua_application_manifest_options_v1 options{};
  options.struct_size = sizeof(options);
  options.translate = translate_manifest_text;
  ManifestLease translated_manifest;
  if (!require(plainroot_toolkit_lua_application_manifest_load_v1(
                   manifest_file.path().c_str(), &options,
                   &translated_manifest.manifest, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "loads a manifest through its translation callback"))
    return false;

  plainroot_toolkit_lua_manifest_identity_v1 identity{};
  identity.struct_size = sizeof(identity);
  plainroot_toolkit_lua_manifest_window_v1 window{};
  window.struct_size = sizeof(window);
  return require(plainroot_toolkit_lua_application_manifest_get_identity_v1(
                     translated_manifest.manifest, &identity) ==
                     PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     std::string_view(identity.name_utf8, identity.name_length) ==
                         "App: Test",
                 "stores translated application identity text") &&
         require(plainroot_toolkit_lua_application_manifest_get_window_v1(
                     translated_manifest.manifest, 0, &window) ==
                     PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     std::string_view(window.title_utf8, window.title_length) ==
                         "Window: Test",
                 "stores translated window title text");
}

bool test_lua_todos_application_manifest() {
  Fixture fixture;
  if (!require(fixture.initialize(
                   "return { api_version = 1, root = { type = 'column' } }"),
               "creates a UI context for the Lua todo manifest"))
    return false;

  constexpr std::string_view capability_ids[]{
      "commands.dispatch", "dialogs.present", "forms.validate",
      "models.read", "models.write", "state.read", "state.write"};
  std::array<plainroot_toolkit_lua_capability_definition_v1,
             std::size(capability_ids)> capabilities{};
  for (std::size_t index = 0; index < capabilities.size(); ++index) {
    capabilities[index].struct_size = sizeof(capabilities[index]);
    capabilities[index].id_utf8 = capability_ids[index].data();
    capabilities[index].id_length =
        static_cast<uint32_t>(capability_ids[index].size());
  }
  plainroot_toolkit_lua_application_manifest_options_v1 manifest_options{};
  manifest_options.struct_size = sizeof(manifest_options);
  manifest_options.capabilities = capabilities.data();
  manifest_options.capability_count =
      static_cast<uint32_t>(capabilities.size());
  ManifestLease manifest;
  std::array<char, 1024> error{};
  if (!require(plainroot_toolkit_lua_application_manifest_load_v1(
                   PLAINROOT_TOOLKIT_LUA_TODOS_MANIFEST_PATH,
                   &manifest_options, &manifest.manifest, error.data(),
                   error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "loads the Lua todo application's production manifest")) {
    std::cerr << "todo manifest error: " << error.data() << '\n';
    return false;
  }

  constexpr char task_id_argument_name[] = "task_id";
  const plainroot_toolkit_lua_action_argument_definition_v1 task_id_argument{
      sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
      task_id_argument_name, sizeof(task_id_argument_name) - 1,
      PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64};
  const plainroot_toolkit_lua_action_definition_v1 main_actions[]{
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.add", 9,
       nullptr, 0},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.edit", 10,
       &task_id_argument, 1},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.remove", 12,
       &task_id_argument, 1},
  };
  const plainroot_toolkit_lua_action_definition_v1 editor_actions[]{
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.save", 10,
       nullptr, 0},
      {sizeof(plainroot_toolkit_lua_action_definition_v1), "tasks.cancel", 12,
       nullptr, 0},
  };
  plainroot_toolkit_lua_view_options_v1 home_options{};
  home_options.struct_size = sizeof(home_options);
  home_options.row_edit = ignore_row_edit;
  home_options.application = &fixture.application;
  home_options.action_event = ignore_test_action;
  home_options.action_definitions = main_actions;
  home_options.action_definition_count =
      static_cast<uint32_t>(std::size(main_actions));
  plainroot_toolkit_lua_view_options_v1 editor_options{};
  editor_options.struct_size = sizeof(editor_options);
  editor_options.application = &fixture.application;
  editor_options.action_event = ignore_test_action;
  editor_options.action_definitions = editor_actions;
  editor_options.action_definition_count =
      static_cast<uint32_t>(std::size(editor_actions));

  std::vector<std::string> resolved_paths;
  std::vector<plainroot_toolkit_lua_manifest_view_source_v1> sources;
  const auto resource_count =
      plainroot_toolkit_lua_application_manifest_resource_count_v1(
          manifest.manifest);
  resolved_paths.reserve(resource_count);
  sources.reserve(resource_count);
  const auto bundle_root =
      std::filesystem::canonical(PLAINROOT_TOOLKIT_LUA_TODOS_MANIFEST_PATH)
          .parent_path();
  for (uint32_t index = 0; index < resource_count; ++index) {
    plainroot_toolkit_lua_manifest_resource_v1 resource{};
    resource.struct_size = sizeof(resource);
    if (!require(plainroot_toolkit_lua_application_manifest_get_resource_v1(
                     manifest.manifest, index, &resource) ==
                     PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
                     resource.resource_type ==
                         PLAINROOT_TOOLKIT_LUA_MANIFEST_RESOURCE_VIEW,
                 "reads a declared Lua todo view"))
      return false;
    const std::string resource_id(resource.id_utf8, resource.id_length);
    const std::filesystem::path relative(
        std::string(resource.path_utf8, resource.path_length));
    std::error_code filesystem_error;
    const auto resolved = std::filesystem::canonical(
        bundle_root / relative, filesystem_error);
    if (!require(!filesystem_error && std::filesystem::is_regular_file(resolved),
                 "resolves a Lua todo view inside its application bundle"))
      return false;
    resolved_paths.push_back(resolved.string());
    plainroot_toolkit_lua_manifest_view_source_v1 source{};
    source.struct_size = sizeof(source);
    source.resource_id_utf8 = resource.id_utf8;
    source.resource_id_length = resource.id_length;
    source.resolved_path_utf8 = resolved_paths.back().c_str();
    source.view_options = resource_id == "home" ? &home_options
                           : resource_id == "editor" ? &editor_options
                                                      : nullptr;
    if (!require(source.view_options != nullptr,
                 "uses a view supported by the Lua todo host"))
      return false;
    sources.push_back(source);
  }
  if (!require(resource_count == 2,
               "declares the todo list and editor views"))
    return false;
  const auto result =
      plainroot_toolkit_lua_application_manifest_validate_views_v1(
          manifest.manifest, fixture.context, sources.data(),
          static_cast<uint32_t>(sources.size()), error.data(), error.size());
  if (!require(result == PLAINROOT_TOOLKIT_LUA_RESULT_OK,
               "validates the actual Lua todo views against its manifest")) {
    std::cerr << "todo view validation error: " << error.data() << '\n';
    return false;
  }
  return true;
}

} // namespace

int main() {
  if (!test_external_state_and_reload() ||
      !test_form_validation_and_reload() || !test_multiline_form_field() ||
      !test_app_owned_form_controller_binding() ||
      !test_dropdown_numeric_binding() ||
      !test_lua_todos_view_document() ||
      !test_old_options_prefix() ||
      !test_typed_host_actions_and_reload() ||
      !test_host_model_repeat_and_refresh() ||
      !test_search_focus_after_collection_update() ||
      !test_writable_repeat() || !test_numeric_row_edits() ||
      !test_repeat_expansion_byte_limit() ||
      !test_adaptive_grid_document() ||
      !test_host_slot_document() ||
      !test_date_time_picker_document() ||
      !test_invalid_rich_text_documents() ||
      !test_responsive_view_document() ||
      !test_scoped_form_validation() ||
      !test_bound_paragraph() ||
      !test_manifest_view_validation() ||
      !test_directory_manifest_view_reloads() ||
      !test_application_manifest_rejections_and_translation() ||
      !test_lua_todos_application_manifest())
    return 1;
  std::cout << "Toolkit Lua state tests passed\n";
  return 0;
}

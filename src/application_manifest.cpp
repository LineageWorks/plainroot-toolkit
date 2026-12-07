#include "application_manifest_internal.hpp"
#include "model_collection_internal.hpp"

#include <plainroot/config/config.hpp>
#include <plainroot/core/filesystem.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace plainroot_toolkit_lua_manifest_internal {

using Value = plainroot::config::ValueView;

constexpr size_t kMaxIdentityIdBytes = 255;
constexpr size_t kMaxTextBytes = 4096;
constexpr size_t kMaxIdentifierBytes = 64;
constexpr size_t kMaxResourcePathBytes = 1024;
constexpr size_t kMaxManifestPathBytes = 4096;
constexpr uint32_t kMaxResources = 64;
constexpr uint32_t kMaxWindows = 8;
constexpr uint32_t kMaxRoutes = 64;
constexpr uint32_t kMaxModels = 16;
constexpr uint32_t kMaxModelFields = 32;
constexpr uint32_t kMaxModelItems = 256;
constexpr uint32_t kMaxForms = 32;
constexpr uint32_t kMaxFormFields = 32;
constexpr uint32_t kMaxCapabilities = 64;

struct Resource {
  std::string id;
  std::string path;
};

struct Window {
  std::string id;
  std::string title;
  std::string initial_route;
};

struct Route {
  std::string id;
  std::string window_id;
  std::string view_id;
};

struct ModelField {
  std::string id;
  uint32_t value_type = 0;
};

struct Model {
  std::string id;
  uint32_t key_type = 0;
  uint32_t maximum_items = 0;
  std::vector<ModelField> fields;
};

struct Form {
  std::string id;
  std::string view_id;
  std::vector<std::string> fields;
};

}  // namespace plainroot_toolkit_lua_manifest_internal

struct plainroot_toolkit_lua_application_manifest {
  mutable std::atomic<size_t> references{1};
  plainroot::core::filesystem::DirectoryRoot directory;
  std::string id;
  std::string name;
  std::string version;
  std::vector<plainroot_toolkit_lua_manifest_internal::Resource> resources;
  std::vector<plainroot_toolkit_lua_manifest_internal::Window> windows;
  std::vector<plainroot_toolkit_lua_manifest_internal::Route> routes;
  std::vector<plainroot_toolkit_lua_manifest_internal::Model> models;
  std::vector<plainroot_toolkit_lua_manifest_internal::Form> forms;
  std::vector<std::string> capabilities;
};

namespace {

using namespace plainroot_toolkit_lua_manifest_internal;

bool valid_utf8(std::string_view value) noexcept {
  size_t index = 0;
  while (index < value.size()) {
    const auto first = static_cast<uint8_t>(value[index]);
    if (first <= 0x7f) {
      ++index;
      continue;
    }
    size_t continuation_count = 0;
    uint32_t codepoint = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      continuation_count = 1;
      codepoint = first & 0x1f;
    } else if (first >= 0xe0 && first <= 0xef) {
      continuation_count = 2;
      codepoint = first & 0x0f;
    } else if (first >= 0xf0 && first <= 0xf4) {
      continuation_count = 3;
      codepoint = first & 0x07;
    } else {
      return false;
    }
    if (index + continuation_count >= value.size()) return false;
    for (size_t offset = 1; offset <= continuation_count; ++offset) {
      const auto next = static_cast<uint8_t>(value[index + offset]);
      if ((next & 0xc0) != 0x80) return false;
      codepoint = (codepoint << 6) | (next & 0x3f);
    }
    if ((continuation_count == 1 && codepoint < 0x80) ||
        (continuation_count == 2 && codepoint < 0x800) ||
        (continuation_count == 3 && codepoint < 0x10000) ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff) ||
        codepoint > 0x10ffff)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool identifier_start(char value) noexcept {
  return value == '_' || (value >= 'A' && value <= 'Z') ||
         (value >= 'a' && value <= 'z');
}

bool identifier_char(char value) noexcept {
  return identifier_start(value) || (value >= '0' && value <= '9');
}

bool valid_identifier(std::string_view value) noexcept {
  if (value.empty() || value.size() > kMaxIdentifierBytes ||
      !identifier_start(value.front()))
    return false;
  return std::all_of(value.begin() + 1, value.end(), identifier_char);
}

bool valid_domain_id(std::string_view value) noexcept {
  if (value.empty() || value.size() > kMaxIdentityIdBytes ||
      value.front() == '.' || value.back() == '.')
    return false;
  size_t segment_start = 0;
  size_t segment_count = 0;
  while (segment_start < value.size()) {
    const size_t dot = value.find('.', segment_start);
    const size_t segment_end = dot == std::string_view::npos
        ? value.size() : dot;
    if (segment_end == segment_start) return false;
    const auto segment = value.substr(segment_start,
                                      segment_end - segment_start);
    if (segment.front() == '-' || segment.back() == '-') return false;
    for (const char character : segment) {
      if (!((character >= 'a' && character <= 'z') ||
            (character >= '0' && character <= '9') || character == '-'))
        return false;
    }
    ++segment_count;
    if (dot == std::string_view::npos) break;
    segment_start = dot + 1;
  }
  return segment_count >= 2;
}

bool valid_capability_id(std::string_view value) noexcept {
  if (value.empty() || value.size() > kMaxIdentifierBytes ||
      value.front() == '.' || value.back() == '.')
    return false;
  size_t segment_start = 0;
  while (segment_start < value.size()) {
    const size_t dot = value.find('.', segment_start);
    const size_t segment_end = dot == std::string_view::npos
        ? value.size() : dot;
    const auto segment = value.substr(segment_start,
                                      segment_end - segment_start);
    if (segment.empty() || segment.front() < 'a' || segment.front() > 'z')
      return false;
    for (const char character : segment) {
      if (!((character >= 'a' && character <= 'z') ||
            (character >= '0' && character <= '9') || character == '_' ||
            character == '-'))
        return false;
    }
    if (dot == std::string_view::npos) break;
    segment_start = dot + 1;
  }
  return true;
}

void set_error(char *buffer, size_t size, std::string_view message) noexcept {
  if (buffer == nullptr || size == 0) return;
  const size_t count = std::min(size - 1, message.size());
  if (count != 0) std::memcpy(buffer, message.data(), count);
  buffer[count] = '\0';
}

bool object(Value value) noexcept {
  return value.type() == PLAINROOT_CONFIG_VALUE_OBJECT ||
         value.type() == PLAINROOT_CONFIG_VALUE_EMPTY_TABLE;
}

bool array(Value value) noexcept {
  return value.type() == PLAINROOT_CONFIG_VALUE_ARRAY ||
         value.type() == PLAINROOT_CONFIG_VALUE_EMPTY_TABLE;
}

bool object_keys_are(Value value, std::initializer_list<std::string_view> keys,
                     std::string_view path, std::string *error) {
  if (!object(value)) {
    *error = std::string(path) + " must be a table";
    return false;
  }
  for (size_t index = 0; index < value.size(); ++index) {
    const std::string_view key = value.key_at(index);
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
      *error = std::string(path) + " contains an unknown field";
      return false;
    }
  }
  return true;
}

bool required_fields(Value value,
                     std::initializer_list<std::string_view> keys,
                     std::string_view path, std::string *error) {
  for (const std::string_view key : keys) {
    if (!value.get(key).valid()) {
      *error = std::string(path) + " is missing a required field";
      return false;
    }
  }
  return true;
}

bool read_string(Value value, std::string *output, std::string_view path,
                 size_t maximum_bytes, std::string *error) {
  if (value.type() != PLAINROOT_CONFIG_VALUE_STRING) {
    *error = std::string(path) + " must be a string";
    return false;
  }
  const std::string_view source = value.string();
  if (source.empty() || source.size() > maximum_bytes || !valid_utf8(source)) {
    *error = std::string(path) + " must be nonempty valid UTF-8 within its limit";
    return false;
  }
  output->assign(source);
  return true;
}

bool read_identifier(Value value, std::string *output, std::string_view path,
                     std::string *error) {
  return read_string(value, output, path, kMaxIdentifierBytes, error) &&
      (valid_identifier(*output) ||
       (*error = std::string(path) + " must be a toolkit identifier", false));
}

bool read_localized_text(
    Value value, std::string *output, std::string_view path,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    std::string *error) {
  if (!object_keys_are(value, {"message", "context"}, path, error) ||
      !required_fields(value, {"message", "context"}, path, error))
    return false;
  std::string message;
  std::string context;
  if (!read_string(value.get("message"), &message,
                   std::string(path) + ".message", kMaxTextBytes, error) ||
      !read_string(value.get("context"), &context,
                   std::string(path) + ".context", kMaxTextBytes, error))
    return false;
  if (options == nullptr || options->translate == nullptr) {
    *output = std::move(message);
    return true;
  }
  uint32_t translated_length = 0;
  const char *translated = options->translate(
      options->user_data, message.data(), static_cast<uint32_t>(message.size()),
      context.data(), static_cast<uint32_t>(context.size()),
      &translated_length);
  if (translated == nullptr || translated_length == 0) {
    *output = std::move(message);
    return true;
  }
  if (translated_length > kMaxTextBytes) {
    *error = std::string(path) + " translated text exceeds its size limit";
    return false;
  }
  const std::string_view result(translated, translated_length);
  if (!valid_utf8(result)) {
    *error = std::string(path) + " translated to invalid UTF-8 text";
    return false;
  }
  output->assign(result);
  return true;
}

bool valid_relative_path(std::string_view path) noexcept {
  if (path.empty() || path.size() > kMaxResourcePathBytes ||
      path.front() == '/' || path.back() == '/' ||
      path.find('\\') != std::string_view::npos ||
      path.find(':') != std::string_view::npos ||
      path.find('\0') != std::string_view::npos || !valid_utf8(path))
    return false;
  size_t start = 0;
  while (start < path.size()) {
    const size_t slash = path.find('/', start);
    const size_t end = slash == std::string_view::npos ? path.size() : slash;
    const auto component = path.substr(start, end - start);
    if (component.empty() || component == "." || component == "..")
      return false;
    if (slash == std::string_view::npos) break;
    start = slash + 1;
  }
  return true;
}

bool parse_identity(
    Value value, plainroot_toolkit_lua_application_manifest *manifest,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    std::string *error) {
  constexpr std::string_view path = "identity";
  if (!object_keys_are(value, {"id", "name", "version"}, path, error) ||
      !required_fields(value, {"id", "name", "version"}, path, error) ||
      !read_string(value.get("id"), &manifest->id, "identity.id",
                   kMaxIdentityIdBytes, error))
    return false;
  if (!valid_domain_id(manifest->id)) {
    *error = "identity.id must be a reverse-domain identifier";
    return false;
  }
  if (!read_localized_text(value.get("name"), &manifest->name,
                           "identity.name", options, error) ||
      !read_string(value.get("version"), &manifest->version,
                   "identity.version", 64, error))
    return false;
  return true;
}

bool parse_resources(Value value,
                     plainroot_toolkit_lua_application_manifest *manifest,
                     std::string *error) {
  if (!object_keys_are(value, {"views"}, "resources", error) ||
      !required_fields(value, {"views"}, "resources", error))
    return false;
  const Value views = value.get("views");
  if (!object(views) || views.size() == 0 || views.size() > kMaxResources) {
    *error = "resources.views must be a nonempty bounded object";
    return false;
  }
  std::unordered_set<std::string> ids;
  manifest->resources.reserve(views.size());
  for (size_t index = 0; index < views.size(); ++index) {
    Resource resource;
    const std::string_view id = views.key_at(index);
    const std::string_view path = "resources.views";
    if (!valid_identifier(id) || !ids.emplace(id).second) {
      *error = "resources.views contains an invalid resource ID";
      return false;
    }
    resource.id.assign(id);
    if (!read_string(views.member_at(index), &resource.path,
                     std::string(path) + "." + resource.id,
                     kMaxResourcePathBytes, error))
      return false;
    if (!valid_relative_path(resource.path)) {
      *error = std::string(path) + " paths must remain relative to the bundle";
      return false;
    }
    manifest->resources.push_back(std::move(resource));
  }
  return true;
}

bool parse_windows(
    Value value, plainroot_toolkit_lua_application_manifest *manifest,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    std::string *error) {
  if (!array(value) || value.size() == 0 || value.size() > kMaxWindows) {
    *error = "windows must be a nonempty bounded array";
    return false;
  }
  std::unordered_set<std::string> ids;
  manifest->windows.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    const std::string path = "windows[" + std::to_string(index + 1) + "]";
    const Value source = value.at(index);
    if (!object_keys_are(source, {"id", "title", "initial_route"}, path,
                         error) ||
        !required_fields(source, {"id", "title", "initial_route"}, path,
                         error))
      return false;
    Window window;
    if (!read_identifier(source.get("id"), &window.id, path + ".id", error) ||
        !ids.insert(window.id).second ||
        !read_localized_text(source.get("title"), &window.title,
                             path + ".title", options, error) ||
        !read_identifier(source.get("initial_route"), &window.initial_route,
                         path + ".initial_route", error)) {
      if (error->empty()) *error = path + " has a duplicate window ID";
      return false;
    }
    manifest->windows.push_back(std::move(window));
  }
  return true;
}

bool parse_routes(Value value,
                  plainroot_toolkit_lua_application_manifest *manifest,
                  std::string *error) {
  if (!array(value) || value.size() == 0 || value.size() > kMaxRoutes) {
    *error = "routes must be a nonempty bounded array";
    return false;
  }
  std::unordered_set<std::string> ids;
  manifest->routes.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    const std::string path = "routes[" + std::to_string(index + 1) + "]";
    const Value source = value.at(index);
    if (!object_keys_are(source, {"id", "window", "view"}, path, error) ||
        !required_fields(source, {"id", "window", "view"}, path, error))
      return false;
    Route route;
    if (!read_identifier(source.get("id"), &route.id, path + ".id", error) ||
        !ids.insert(route.id).second ||
        !read_identifier(source.get("window"), &route.window_id,
                         path + ".window", error) ||
        !read_identifier(source.get("view"), &route.view_id,
                         path + ".view", error)) {
      if (error->empty()) *error = path + " has a duplicate route ID";
      return false;
    }
    manifest->routes.push_back(std::move(route));
  }
  return true;
}

bool parse_model_type(Value value, uint32_t *type, std::string_view path,
                      bool key, std::string *error) {
  std::string text;
  if (!read_string(value, &text, path, 16, error)) return false;
  if (text == "text") {
    *type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT;
  } else if (text == "bool" && !key) {
    *type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL;
  } else if (text == "i64") {
    *type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_I64;
  } else if (text == "u64") {
    *type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64;
  } else if (text == "f64" && !key) {
    *type = PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_F64;
  } else {
    *error = std::string(path) + " has an unsupported model value type";
    return false;
  }
  return true;
}

bool parse_models(Value value,
                  plainroot_toolkit_lua_application_manifest *manifest,
                  std::string *error) {
  if (!array(value) || value.size() > kMaxModels) {
    *error = "models must be a bounded array";
    return false;
  }
  std::unordered_set<std::string> model_ids;
  manifest->models.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    const std::string path = "models[" + std::to_string(index + 1) + "]";
    const Value source = value.at(index);
    if (!object_keys_are(source,
                         {"id", "key_type", "maximum_items", "fields"},
                         path, error) ||
        !required_fields(source,
                         {"id", "key_type", "maximum_items", "fields"},
                         path, error))
      return false;
    Model model;
    if (!read_identifier(source.get("id"), &model.id, path + ".id", error) ||
        !model_ids.insert(model.id).second ||
        !parse_model_type(source.get("key_type"), &model.key_type,
                          path + ".key_type", true, error)) {
      if (error->empty()) *error = path + " has a duplicate model ID";
      return false;
    }
    int64_t maximum_items = 0;
    if (!source.get("maximum_items").integer(&maximum_items) ||
        maximum_items < 1 || maximum_items > kMaxModelItems) {
      *error = path + ".maximum_items must be from 1 to 256";
      return false;
    }
    model.maximum_items = static_cast<uint32_t>(maximum_items);
    const Value fields = source.get("fields");
    if (!array(fields) || fields.size() > kMaxModelFields) {
      *error = path + ".fields must be a bounded array";
      return false;
    }
    std::unordered_set<std::string> field_ids;
    model.fields.reserve(fields.size());
    for (size_t field_index = 0; field_index < fields.size(); ++field_index) {
      const std::string field_path = path + ".fields[" +
          std::to_string(field_index + 1) + "]";
      const Value field_value = fields.at(field_index);
      if (!object_keys_are(field_value, {"id", "type"}, field_path, error) ||
          !required_fields(field_value, {"id", "type"}, field_path, error))
        return false;
      ModelField field;
      if (!read_identifier(field_value.get("id"), &field.id,
                           field_path + ".id", error) ||
          !field_ids.insert(field.id).second ||
          !parse_model_type(field_value.get("type"), &field.value_type,
                            field_path + ".type", false, error)) {
        if (error->empty()) *error = field_path + " has a duplicate field ID";
        return false;
      }
      model.fields.push_back(std::move(field));
    }
    manifest->models.push_back(std::move(model));
  }
  return true;
}

bool parse_forms(Value value,
                 plainroot_toolkit_lua_application_manifest *manifest,
                 std::string *error) {
  if (!array(value) || value.size() > kMaxForms) {
    *error = "forms must be a bounded array";
    return false;
  }
  std::unordered_set<std::string> form_ids;
  manifest->forms.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    const std::string path = "forms[" + std::to_string(index + 1) + "]";
    const Value source = value.at(index);
    if (!object_keys_are(source, {"id", "view", "fields"}, path, error) ||
        !required_fields(source, {"id", "view", "fields"}, path, error))
      return false;
    Form form;
    if (!read_identifier(source.get("id"), &form.id, path + ".id", error) ||
        !form_ids.insert(form.id).second ||
        !read_identifier(source.get("view"), &form.view_id,
                         path + ".view", error)) {
      if (error->empty()) *error = path + " has a duplicate form ID";
      return false;
    }
    const Value fields = source.get("fields");
    if (!array(fields) || fields.size() == 0 ||
        fields.size() > kMaxFormFields) {
      *error = path + ".fields must be a nonempty bounded array";
      return false;
    }
    std::unordered_set<std::string> field_ids;
    form.fields.reserve(fields.size());
    for (size_t field_index = 0; field_index < fields.size(); ++field_index) {
      std::string field;
      const auto field_path = path + ".fields[" +
          std::to_string(field_index + 1) + "]";
      if (!read_identifier(fields.at(field_index), &field, field_path, error) ||
          !field_ids.insert(field).second) {
        if (error->empty()) *error = field_path + " is duplicated";
        return false;
      }
      form.fields.push_back(std::move(field));
    }
    manifest->forms.push_back(std::move(form));
  }
  return true;
}

bool parse_capabilities(
    Value value, plainroot_toolkit_lua_application_manifest *manifest,
    const std::unordered_set<std::string> &supported, std::string *error) {
  if (!array(value) || value.size() > kMaxCapabilities) {
    *error = "required_capabilities must be a bounded array";
    return false;
  }
  std::unordered_set<std::string> ids;
  manifest->capabilities.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    std::string capability;
    const auto path = "required_capabilities[" + std::to_string(index + 1) + "]";
    if (!read_string(value.at(index), &capability, path,
                     kMaxIdentifierBytes, error) ||
        !valid_capability_id(capability)) {
      if (error->empty()) *error = path + " is not a valid capability ID";
      return false;
    }
    if (!ids.insert(capability).second) {
      *error = path + " duplicates a capability ID";
      return false;
    }
    if (!supported.contains(capability)) {
      *error = path + " names a capability unsupported by the host";
      return false;
    }
    manifest->capabilities.push_back(std::move(capability));
  }
  return true;
}

bool contains_id(const std::vector<Resource> &values,
                 std::string_view id) noexcept {
  return std::any_of(values.begin(), values.end(),
                     [id](const Resource &value) { return value.id == id; });
}

bool contains_id(const std::vector<Window> &values,
                 std::string_view id) noexcept {
  return std::any_of(values.begin(), values.end(),
                     [id](const Window &value) { return value.id == id; });
}

bool contains_route(const std::vector<Route> &routes, std::string_view id,
                    std::string_view window_id) noexcept {
  return std::any_of(routes.begin(), routes.end(),
                     [id, window_id](const Route &route) {
                       return route.id == id && route.window_id == window_id;
                     });
}

bool validate_references(
    const plainroot_toolkit_lua_application_manifest &manifest,
    std::string *error) {
  for (const auto &route : manifest.routes) {
    if (!contains_id(manifest.windows, route.window_id)) {
      *error = "route refers to an unknown window";
      return false;
    }
    if (!contains_id(manifest.resources, route.view_id)) {
      *error = "route refers to an unknown view resource";
      return false;
    }
  }
  for (const auto &window : manifest.windows) {
    if (!contains_route(manifest.routes, window.initial_route, window.id)) {
      *error = "window initial_route does not name a route in that window";
      return false;
    }
  }
  for (const auto &form : manifest.forms) {
    if (!contains_id(manifest.resources, form.view_id)) {
      *error = "form refers to an unknown view resource";
      return false;
    }
  }
  return true;
}

bool parse_manifest(
    Value root, plainroot_toolkit_lua_application_manifest *manifest,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    const std::unordered_set<std::string> &supported_capabilities,
    std::string *error) {
  constexpr std::string_view root_path = "application manifest";
  if (!object_keys_are(root,
                       {"manifest_version", "identity", "resources",
                        "windows", "routes", "models", "forms",
                        "required_capabilities"},
                       root_path, error) ||
      !required_fields(root,
                       {"manifest_version", "identity", "resources",
                        "windows", "routes", "models", "forms",
                        "required_capabilities"},
                       root_path, error))
    return false;
  int64_t version = 0;
  if (!root.get("manifest_version").integer(&version) || version != 1) {
    *error = "manifest_version must be the integer 1";
    return false;
  }
  return parse_identity(root.get("identity"), manifest, options, error) &&
      parse_resources(root.get("resources"), manifest, error) &&
      parse_windows(root.get("windows"), manifest, options, error) &&
      parse_routes(root.get("routes"), manifest, error) &&
      parse_models(root.get("models"), manifest, error) &&
      parse_forms(root.get("forms"), manifest, error) &&
      parse_capabilities(root.get("required_capabilities"), manifest,
                         supported_capabilities, error) &&
      validate_references(*manifest, error);
}

template <typename T>
bool valid_output(const T *output) noexcept {
  return output != nullptr && output->struct_size >= sizeof(T);
}

plainroot_toolkit_lua_result_v1 load_manifest(
    const char *directory, const char *path_utf8,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    plainroot_toolkit_lua_application_manifest **manifest,
    char *error_buffer, size_t error_buffer_size) {
  set_error(error_buffer, error_buffer_size, "");
  if (manifest != nullptr) *manifest = nullptr;
  constexpr size_t kOptionsMinimum =
      offsetof(plainroot_toolkit_lua_application_manifest_options_v1,
               capability_count) + sizeof(uint32_t);
  const std::string_view path = path_utf8 == nullptr
      ? std::string_view{} : std::string_view(path_utf8);
  if (path.empty() || path.size() > kMaxManifestPathBytes ||
      !valid_utf8(path) || manifest == nullptr ||
      (options != nullptr && options->struct_size < kOptionsMinimum) ||
      (options != nullptr && options->capability_count != 0 &&
       options->capabilities == nullptr)) {
    set_error(error_buffer, error_buffer_size,
              "invalid application manifest load arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::unordered_set<std::string> supported_capabilities;
    if (options != nullptr) {
      if (options->capability_count > kMaxCapabilities) {
        set_error(error_buffer, error_buffer_size,
                  "host capability list exceeds its limit");
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
      }
      for (uint32_t index = 0; index < options->capability_count; ++index) {
        const auto &definition = options->capabilities[index];
        if (definition.struct_size < sizeof(definition) ||
            definition.id_utf8 == nullptr || definition.id_length == 0) {
          set_error(error_buffer, error_buffer_size,
                    "host capability definition is invalid");
          return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
        }
        const std::string_view id(definition.id_utf8, definition.id_length);
        if (!valid_capability_id(id) ||
            !supported_capabilities.emplace(id).second) {
          set_error(error_buffer, error_buffer_size,
                    "host capability IDs must be valid and unique");
          return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
        }
      }
    }

    auto candidate = std::make_unique<plainroot_toolkit_lua_application_manifest>();
    if (directory != nullptr && candidate->directory.open(directory) !=
                                    PLAINROOT_CORE_FS_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to open the application bundle directory");
      return PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR;
    }

    plainroot_config_load_options_v1 load_options{};
    load_options.struct_size = sizeof(load_options);
    load_options.max_memory_bytes = 4U * 1024U * 1024U;
    load_options.max_instructions = 250000;
    load_options.max_source_bytes = 512U * 1024U;
    load_options.max_include_depth = 8;
    plainroot::config::Document document;
    std::string error;
    const auto *root = candidate->directory.c_handle();
    const bool loaded = root == nullptr
        ? plainroot::config::Document::load_lua(path, &document, &error, &load_options)
        : plainroot::config::Document::load_lua_at(root, path, &document, &error, &load_options);
    if (!loaded) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR;
    }

    if (!parse_manifest(document.root(), candidate.get(), options,
                        supported_capabilities, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    *manifest = candidate.release();
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while loading application manifest");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected failure while loading application manifest");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
}

}  // namespace

void plainroot::toolkit::lua::retain_manifest(
    const plainroot_toolkit_lua_application_manifest *manifest) noexcept {
  manifest->references.fetch_add(1, std::memory_order_relaxed);
}

void plainroot::toolkit::lua::release_manifest(
    const plainroot_toolkit_lua_application_manifest *manifest) noexcept {
  if (manifest != nullptr &&
      manifest->references.fetch_sub(1, std::memory_order_acq_rel) == 1)
    delete manifest;
}

bool plainroot::toolkit::lua::manifest_models_match(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::span<const model::ModelCollection> models, std::string *error) {
  for (const auto &collection : models) {
    const auto declared = std::ranges::find(manifest->models, collection.name, &Model::id);
    if (declared == manifest->models.end() || declared->key_type != collection.key_type ||
        declared->maximum_items < collection.items.size() ||
        declared->fields.size() != collection.fields.size() ||
        !std::ranges::all_of(declared->fields, [&](const auto &field) {
          const auto *supplied = model::find_model_field(&collection, field.id);
          return supplied != nullptr && supplied->value_type == field.value_type;
        })) {
      *error = "model collection '" + collection.name + "' does not match its manifest declaration";
      return false;
    }
  }
  return true;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_load_v1(
    const char *path_utf8,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    plainroot_toolkit_lua_application_manifest **manifest,
    char *error_buffer, size_t error_buffer_size) {
  return load_manifest(nullptr, path_utf8, options, manifest,
                       error_buffer, error_buffer_size);
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_load_from_directory_v1(
    const char *directory, const char *relative_path_utf8,
    const plainroot_toolkit_lua_application_manifest_options_v1 *options,
    plainroot_toolkit_lua_application_manifest **manifest,
    char *error_buffer, size_t error_buffer_size) {
  if (directory == nullptr || directory[0] == '\0') {
    if (manifest != nullptr) *manifest = nullptr;
    set_error(error_buffer, error_buffer_size, "an application bundle directory is required");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  return load_manifest(directory, relative_path_utf8, options, manifest,
                       error_buffer, error_buffer_size);
}

extern "C" const plainroot_core_fs_root *
plainroot_toolkit_lua_application_manifest_get_directory_root_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? nullptr : manifest->directory.c_handle();
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_create_view_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *resource_id_utf8, uint32_t resource_id_length,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size) {
  if (output != nullptr) *output = nullptr;
  if (plainroot_toolkit_lua_application_manifest_get_directory_root_v1(manifest) == nullptr ||
      resource_id_utf8 == nullptr || resource_id_length == 0 ||
      resource_id_length > kMaxIdentifierBytes) {
    set_error(error_buffer, error_buffer_size, "a directory-backed manifest and view resource ID are required");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  const std::string_view resource_id(resource_id_utf8, resource_id_length);
  const auto resource = std::ranges::find(manifest->resources, resource_id, &Resource::id);
  if (resource == manifest->resources.end()) {
    set_error(error_buffer, error_buffer_size, "unknown manifest view resource");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  return plainroot::toolkit::lua::create_manifest_view(manifest, resource_id,
      resource->path.c_str(), context, parent, options, output, error_buffer,
      error_buffer_size);
}

extern "C" void plainroot_toolkit_lua_application_manifest_release_v1(
    plainroot_toolkit_lua_application_manifest *manifest) {
  plainroot::toolkit::lua::release_manifest(manifest);
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_identity_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_toolkit_lua_manifest_identity_v1 *identity) {
  if (manifest == nullptr || !valid_output(identity))
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  identity->id_utf8 = manifest->id.data();
  identity->id_length = static_cast<uint32_t>(manifest->id.size());
  identity->name_utf8 = manifest->name.data();
  identity->name_length = static_cast<uint32_t>(manifest->name.size());
  identity->version_utf8 = manifest->version.data();
  identity->version_length = static_cast<uint32_t>(manifest->version.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_resource_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->resources.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_resource_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_resource_v1 *resource) {
  if (manifest == nullptr || !valid_output(resource) ||
      index >= manifest->resources.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->resources[index];
  resource->resource_type = PLAINROOT_TOOLKIT_LUA_MANIFEST_RESOURCE_VIEW;
  resource->id_utf8 = source.id.data();
  resource->id_length = static_cast<uint32_t>(source.id.size());
  resource->path_utf8 = source.path.data();
  resource->path_length = static_cast<uint32_t>(source.path.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_window_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->windows.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_window_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_window_v1 *window) {
  if (manifest == nullptr || !valid_output(window) ||
      index >= manifest->windows.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->windows[index];
  window->id_utf8 = source.id.data();
  window->id_length = static_cast<uint32_t>(source.id.size());
  window->title_utf8 = source.title.data();
  window->title_length = static_cast<uint32_t>(source.title.size());
  window->initial_route_utf8 = source.initial_route.data();
  window->initial_route_length =
      static_cast<uint32_t>(source.initial_route.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_route_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->routes.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_route_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_route_v1 *route) {
  if (manifest == nullptr || !valid_output(route) ||
      index >= manifest->routes.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->routes[index];
  route->id_utf8 = source.id.data();
  route->id_length = static_cast<uint32_t>(source.id.size());
  route->window_id_utf8 = source.window_id.data();
  route->window_id_length = static_cast<uint32_t>(source.window_id.size());
  route->view_resource_id_utf8 = source.view_id.data();
  route->view_resource_id_length =
      static_cast<uint32_t>(source.view_id.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_model_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->models.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_model_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_model_v1 *model) {
  if (manifest == nullptr || !valid_output(model) ||
      index >= manifest->models.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->models[index];
  model->id_utf8 = source.id.data();
  model->id_length = static_cast<uint32_t>(source.id.size());
  model->key_type = source.key_type;
  model->maximum_items = source.maximum_items;
  model->field_count = static_cast<uint32_t>(source.fields.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_model_field_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t model_index, uint32_t field_index,
    plainroot_toolkit_lua_manifest_model_field_v1 *field) {
  if (manifest == nullptr || !valid_output(field) ||
      model_index >= manifest->models.size() ||
      field_index >= manifest->models[model_index].fields.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->models[model_index].fields[field_index];
  field->id_utf8 = source.id.data();
  field->id_length = static_cast<uint32_t>(source.id.size());
  field->value_type = source.value_type;
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_form_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->forms.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_form_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, plainroot_toolkit_lua_manifest_form_v1 *form) {
  if (manifest == nullptr || !valid_output(form) ||
      index >= manifest->forms.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->forms[index];
  form->id_utf8 = source.id.data();
  form->id_length = static_cast<uint32_t>(source.id.size());
  form->view_resource_id_utf8 = source.view_id.data();
  form->view_resource_id_length =
      static_cast<uint32_t>(source.view_id.size());
  form->field_count = static_cast<uint32_t>(source.fields.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_form_field_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t form_index, uint32_t field_index,
    plainroot_toolkit_lua_manifest_form_field_v1 *field) {
  if (manifest == nullptr || !valid_output(field) ||
      form_index >= manifest->forms.size() ||
      field_index >= manifest->forms[form_index].fields.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->forms[form_index].fields[field_index];
  field->binding_id_utf8 = source.data();
  field->binding_id_length = static_cast<uint32_t>(source.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_application_manifest_capability_count_v1(
    const plainroot_toolkit_lua_application_manifest *manifest) {
  return manifest == nullptr ? 0U
      : static_cast<uint32_t>(manifest->capabilities.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_get_capability_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    uint32_t index, const char **id_utf8, uint32_t *id_length) {
  if (manifest == nullptr || id_utf8 == nullptr || id_length == nullptr ||
      index >= manifest->capabilities.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = manifest->capabilities[index];
  *id_utf8 = source.data();
  *id_length = static_cast<uint32_t>(source.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

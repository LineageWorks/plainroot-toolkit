#include <plainroot/toolkit_lua/toolkit_lua.h>

#include <plainroot/config/config.hpp>
#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <exception>
#include <initializer_list>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

struct plainroot_toolkit_lua_view;

struct plainroot_toolkit_lua_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  std::string value;
  std::string initial_value;
  bool value_from_field = false;
  bool dirty = false;
  std::vector<plainroot_ui_widget *> widgets;
};

struct plainroot_toolkit_lua_boolean_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  bool value = false;
  bool initial_value = false;
  bool dirty = false;
  bool updating_widgets = false;
  std::vector<plainroot_ui_widget *> widgets;
};

struct plainroot_toolkit_lua_number_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  double value = 0.0;
  double initial_value = 0.0;
  double minimum = 0.0;
  double maximum = 0.0;
  double step = 0.0;
  bool dirty = false;
  bool updating_widgets = false;
  std::vector<std::pair<plainroot_ui_widget *, bool>> widgets;
};

struct plainroot_toolkit_lua_action_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string action_id;
};

struct plainroot_toolkit_lua_view {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *parent = nullptr;
  plainroot_ui_widget *root = nullptr;
  std::string source_path;
  uint32_t maximum_nodes = 0;
  uint32_t maximum_depth = 0;
  plainroot_toolkit_lua_translate_fn translate = nullptr;
  plainroot_toolkit_lua_action_fn action = nullptr;
  void *user_data = nullptr;
  plainroot_toolkit_lua_string_changed_fn string_changed = nullptr;
  void *string_changed_user_data = nullptr;
  plainroot_toolkit_lua_boolean_changed_fn boolean_changed = nullptr;
  void *boolean_changed_user_data = nullptr;
  plainroot_toolkit_lua_number_changed_fn number_changed = nullptr;
  void *number_changed_user_data = nullptr;
  std::vector<std::unique_ptr<plainroot_toolkit_lua_action_binding>> actions;
  std::unordered_map<std::string,
                     std::unique_ptr<plainroot_toolkit_lua_binding>> bindings;
  std::unordered_map<
      std::string, std::unique_ptr<plainroot_toolkit_lua_boolean_binding>>
      boolean_bindings;
  std::unordered_map<
      std::string, std::unique_ptr<plainroot_toolkit_lua_number_binding>>
      number_bindings;
};

namespace {

constexpr uint32_t kDefaultMaximumNodes = 1024;
constexpr uint32_t kHardMaximumNodes = 4096;
constexpr uint32_t kDefaultMaximumDepth = 24;
constexpr uint32_t kHardMaximumDepth = 32;
constexpr uint32_t kMaximumComponentDefinitions = 64;
constexpr uint32_t kMaximumComponentParameters = 32;
constexpr size_t kMaximumTextBytes = 4096;
constexpr size_t kMaximumClassBytes = 256;
constexpr size_t kMaximumActionBytes = 128;
constexpr size_t kMaximumBindingBytes = 128;
constexpr size_t kMaximumComponentNameBytes = 64;
constexpr size_t kMaximumParameterNameBytes = 64;

using Value = plainroot::config::ValueView;

enum class NodeType {
  column,
  row,
  padding,
  label,
  paragraph,
  text_field,
  switch_control,
  slider_control,
  number_stepper,
  button
};

struct Node {
  NodeType type = NodeType::column;
  std::string text;
  std::string placeholder;
  std::string accessible_name;
  std::string action;
  std::string binding;
  std::string classes;
  float flex = 0.0F;
  float spacing = 0.0F;
  bool has_text = false;
  bool checked = false;
  double minimum = 0.0;
  double maximum = 0.0;
  double step = 0.0;
  double number_value = 0.0;
  uint32_t style = PLAINROOT_UI_BUTTON_STYLE_FILLED;
  uint32_t typography = PLAINROOT_UI_LABEL_BODY;
  std::vector<Node> children;
};

using ComponentParameters = std::unordered_map<std::string, Value>;

struct ComponentDefinition {
  Value root;
  ComponentParameters parameters;
};

using ComponentDefinitions =
    std::unordered_map<std::string, ComponentDefinition>;

void set_error(char *buffer, size_t capacity, std::string_view message) noexcept {
  if (buffer == nullptr || capacity == 0) return;
  const size_t count = std::min(capacity - 1, message.size());
  if (count != 0) std::memcpy(buffer, message.data(), count);
  buffer[count] = '\0';
}

bool valid_utf8(std::string_view text) noexcept {
  size_t index = 0;
  while (index < text.size()) {
    const auto first = static_cast<unsigned char>(text[index]);
    if (first <= 0x7f) {
      if (first == 0) return false;
      ++index;
      continue;
    }
    uint32_t codepoint = 0;
    size_t continuation_count = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      codepoint = first & 0x1fU;
      continuation_count = 1;
    } else if (first >= 0xe0 && first <= 0xef) {
      codepoint = first & 0x0fU;
      continuation_count = 2;
    } else if (first >= 0xf0 && first <= 0xf4) {
      codepoint = first & 0x07U;
      continuation_count = 3;
    } else {
      return false;
    }
    if (continuation_count > text.size() - index - 1) return false;
    for (size_t offset = 1; offset <= continuation_count; ++offset) {
      const auto next = static_cast<unsigned char>(text[index + offset]);
      if ((next & 0xc0U) != 0x80U) return false;
      codepoint = (codepoint << 6U) | (next & 0x3fU);
    }
    if ((continuation_count == 1 && codepoint < 0x80U) ||
        (continuation_count == 2 && codepoint < 0x800U) ||
        (continuation_count == 3 && codepoint < 0x10000U) ||
        (codepoint >= 0xd800U && codepoint <= 0xdfffU) ||
        codepoint > 0x10ffffU)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool object_has(Value object, std::string_view key) noexcept {
  if (object.type() != PLAINROOT_CONFIG_VALUE_OBJECT) return false;
  for (size_t index = 0; index < object.size(); ++index)
    if (object.key_at(index) == key) return true;
  return false;
}

bool object_keys_are(Value object, std::initializer_list<std::string_view> allowed,
                     std::string_view path, std::string *error) {
  if (object.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
      object.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
    *error = std::string(path) + " must be an object";
    return false;
  }
  for (size_t index = 0; index < object.size(); ++index) {
    const auto key = object.key_at(index);
    if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
      *error = std::string(path) + " has unknown property '" +
               std::string(key) + "'";
      return false;
    }
  }
  return true;
}

bool read_string(Value value, std::string *output, std::string_view path,
                 size_t maximum_bytes, std::string *error,
                 bool allow_empty = true) {
  if (value.type() != PLAINROOT_CONFIG_VALUE_STRING) {
    *error = std::string(path) + " must be a string";
    return false;
  }
  const auto source = value.string();
  if ((!allow_empty && source.empty()) || source.size() > maximum_bytes ||
      !valid_utf8(source)) {
    *error = std::string(path) + " must be valid UTF-8 within its size limit";
    return false;
  }
  output->assign(source);
  return true;
}

bool valid_identifier(std::string_view value) noexcept {
  if (value.empty() ||
      !(value.front() == '_' ||
        (value.front() >= 'A' && value.front() <= 'Z') ||
        (value.front() >= 'a' && value.front() <= 'z')))
    return false;
  for (const char character : value) {
    if (!(character == '_' || (character >= 'A' && character <= 'Z') ||
          (character >= 'a' && character <= 'z') ||
          (character >= '0' && character <= '9')))
      return false;
  }
  return true;
}

Value resolve_parameter(Value value, const ComponentParameters *parameters,
                        std::string_view path, std::string *error) {
  if (!object_has(value, "param")) return value;
  if (!object_keys_are(value, {"param"}, path, error)) return {};

  std::string name;
  if (!read_string(value.get("param"), &name,
                   std::string(path) + ".param",
                   kMaximumParameterNameBytes, error, false) ||
      !valid_identifier(name)) {
    if (error->empty())
      *error = std::string(path) + ".param must be a component parameter name";
    return {};
  }
  if (parameters == nullptr) {
    *error = std::string(path) + " refers to a parameter outside a component";
    return {};
  }
  const auto found = parameters->find(name);
  if (found == parameters->end()) {
    *error = std::string(path) + " refers to unknown parameter '" + name + "'";
    return {};
  }
  return found->second;
}

bool read_number(Value value, float *output, std::string_view path,
                 float minimum, float maximum, std::string *error) {
  double number = 0.0;
  if (!value.number(&number)) {
    int64_t integer = 0;
    if (!value.integer(&integer)) {
      *error = std::string(path) + " must be a number";
      return false;
    }
    number = static_cast<double>(integer);
  }
  if (!std::isfinite(number) || number < minimum || number > maximum) {
    *error = std::string(path) + " is outside its allowed range";
    return false;
  }
  *output = static_cast<float>(number);
  return true;
}

bool read_finite_number(Value value, double *output, std::string_view path,
                        std::string *error) {
  double number = 0.0;
  if (!value.number(&number)) {
    int64_t integer = 0;
    if (!value.integer(&integer)) {
      *error = std::string(path) + " must be a number";
      return false;
    }
    number = static_cast<double>(integer);
  }
  if (!std::isfinite(number)) {
    *error = std::string(path) + " must be finite";
    return false;
  }
  *output = number;
  return true;
}

bool resolve_text(Value value, const plainroot_toolkit_lua_view_options_v1 *options,
                  std::string *output, std::string_view path,
                  std::string *error) {
  if (value.type() == PLAINROOT_CONFIG_VALUE_STRING)
    return read_string(value, output, path, kMaximumTextBytes, error);

  if (!object_keys_are(value, {"message", "context"}, path, error))
    return false;
  if (!object_has(value, "message") || !object_has(value, "context")) {
    *error = std::string(path) + " requires message and context";
    return false;
  }
  std::string message;
  std::string context;
  if (!read_string(value.get("message"), &message,
                   std::string(path) + ".message", kMaximumTextBytes, error,
                   false) ||
      !read_string(value.get("context"), &context,
                   std::string(path) + ".context", kMaximumTextBytes, error))
    return false;

  if (options != nullptr && options->translate != nullptr) {
    uint32_t translated_length = 0;
    const char *translated = options->translate(
        options->user_data, message.data(),
        static_cast<uint32_t>(message.size()), context.data(),
        static_cast<uint32_t>(context.size()), &translated_length);
    if (translated != nullptr && translated_length != 0) {
      const std::string_view result(translated, translated_length);
      if (result.size() > kMaximumTextBytes || !valid_utf8(result)) {
        *error = std::string(path) + " translated to invalid UTF-8 text";
        return false;
      }
      output->assign(result);
      return true;
    }
  }
  *output = std::move(message);
  return true;
}

bool valid_component_parameter_default(Value value, std::string_view path,
                                       std::string *error) {
  if (value.type() == PLAINROOT_CONFIG_VALUE_STRING) {
    std::string ignored;
    return read_string(value, &ignored, path, kMaximumTextBytes, error);
  }
  bool boolean_value = false;
  if (value.boolean(&boolean_value)) return true;
  double number_value = 0.0;
  if (value.number(&number_value)) {
    if (std::isfinite(number_value)) return true;
    *error = std::string(path) + " must be finite";
    return false;
  }
  int64_t integer_value = 0;
  if (value.integer(&integer_value)) return true;
  if (value.type() == PLAINROOT_CONFIG_VALUE_OBJECT) {
    std::string ignored;
    return resolve_text(value, nullptr, &ignored, path, error);
  }
  *error = std::string(path) +
           " must be a string, number, boolean, or localized text record";
  return false;
}

bool parse_component_definitions(Value value, ComponentDefinitions *output,
                                 std::string *error) {
  if (value.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
      value.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
    *error = "document.components must be an object";
    return false;
  }
  if (value.size() > kMaximumComponentDefinitions) {
    *error = "document.components exceeds the component limit";
    return false;
  }

  for (size_t index = 0; index < value.size(); ++index) {
    const std::string_view name = value.key_at(index);
    const std::string path = "document.components." + std::string(name);
    if (name.size() > kMaximumComponentNameBytes ||
        !valid_identifier(name)) {
      *error = path + " must use a short ASCII identifier";
      return false;
    }
    const Value definition_value = value.member_at(index);
    if (!object_keys_are(definition_value, {"parameters", "root"}, path,
                         error) ||
        !object_has(definition_value, "parameters") ||
        !object_has(definition_value, "root")) {
      if (error->empty()) *error = path + " requires parameters and root";
      return false;
    }

    const Value parameter_values = definition_value.get("parameters");
    if (parameter_values.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
        parameter_values.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
      *error = path + ".parameters must be an object of default values";
      return false;
    }
    if (parameter_values.size() > kMaximumComponentParameters) {
      *error = path + ".parameters exceeds the parameter limit";
      return false;
    }

    ComponentDefinition definition;
    definition.root = definition_value.get("root");
    for (size_t parameter_index = 0;
         parameter_index < parameter_values.size(); ++parameter_index) {
      const std::string_view parameter_name =
          parameter_values.key_at(parameter_index);
      const std::string parameter_path =
          path + ".parameters." + std::string(parameter_name);
      if (parameter_name.size() > kMaximumParameterNameBytes ||
          !valid_identifier(parameter_name)) {
        *error = parameter_path + " must use a short ASCII identifier";
        return false;
      }
      const Value default_value = parameter_values.member_at(parameter_index);
      if (!valid_component_parameter_default(default_value, parameter_path,
                                             error))
        return false;
      definition.parameters.emplace(std::string(parameter_name), default_value);
    }
    output->emplace(std::string(name), std::move(definition));
  }
  return true;
}

bool parse_typography(std::string_view name, uint32_t *typography) {
  constexpr std::array values{
      std::pair{"body", PLAINROOT_UI_LABEL_BODY},
      std::pair{"display_large", PLAINROOT_UI_LABEL_DISPLAY_LARGE},
      std::pair{"display_medium", PLAINROOT_UI_LABEL_DISPLAY_MEDIUM},
      std::pair{"display_small", PLAINROOT_UI_LABEL_DISPLAY_SMALL},
      std::pair{"headline_large", PLAINROOT_UI_LABEL_HEADLINE_LARGE},
      std::pair{"headline_medium", PLAINROOT_UI_LABEL_HEADLINE_MEDIUM},
      std::pair{"headline_small", PLAINROOT_UI_LABEL_HEADLINE_SMALL},
      std::pair{"title_large", PLAINROOT_UI_LABEL_TITLE_LARGE},
      std::pair{"title_medium", PLAINROOT_UI_LABEL_TITLE_MEDIUM},
      std::pair{"title_small", PLAINROOT_UI_LABEL_TITLE_SMALL},
      std::pair{"body_medium", PLAINROOT_UI_LABEL_BODY_MEDIUM},
      std::pair{"body_small", PLAINROOT_UI_LABEL_BODY_SMALL},
      std::pair{"label_large", PLAINROOT_UI_LABEL_LABEL_LARGE},
      std::pair{"label_medium", PLAINROOT_UI_LABEL_LABEL_MEDIUM},
      std::pair{"label_small", PLAINROOT_UI_LABEL_LABEL_SMALL},
  };
  for (const auto &[candidate, value] : values) {
    if (name == candidate) {
      *typography = value;
      return true;
    }
  }
  return false;
}

bool parse_button_style(std::string_view name, uint32_t *style) {
  constexpr std::array values{
      std::pair{"filled", PLAINROOT_UI_BUTTON_STYLE_FILLED},
      std::pair{"text", PLAINROOT_UI_BUTTON_STYLE_TEXT},
      std::pair{"outlined", PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
      std::pair{"elevated", PLAINROOT_UI_BUTTON_STYLE_ELEVATED},
      std::pair{"tonal", PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
  };
  for (const auto &[candidate, value] : values) {
    if (name == candidate) {
      *style = value;
      return true;
    }
  }
  return false;
}

bool parse_node(Value value, std::string_view path, uint32_t depth,
                uint32_t maximum_depth, uint32_t maximum_nodes,
                uint32_t *node_count,
                const plainroot_toolkit_lua_view_options_v1 *options,
                const ComponentDefinitions &components,
                const ComponentParameters *parameters,
                std::vector<std::string> *component_stack,
                Node *output, std::string *error) {
  if (depth > maximum_depth) {
    *error = std::string(path) + " exceeds the maximum widget depth";
    return false;
  }
  if (value.type() != PLAINROOT_CONFIG_VALUE_OBJECT) {
    *error = std::string(path) + " must be an object";
    return false;
  }
  if (!object_has(value, "type")) {
    *error = std::string(path) + ".type is required";
    return false;
  }

  std::string type;
  if (!read_string(value.get("type"), &type, std::string(path) + ".type",
                   32, error, false))
    return false;
  const auto field = [&](std::string_view key) {
    return resolve_parameter(value.get(key), parameters,
                             std::string(path) + "." + std::string(key),
                             error);
  };
  if (type == "component") {
    if (!object_keys_are(value, {"type", "name", "parameters"}, path,
                         error) ||
        !object_has(value, "name")) {
      if (error->empty()) *error = std::string(path) + " requires a name";
      return false;
    }
    std::string name;
    if (!read_string(field("name"), &name,
                     std::string(path) + ".name",
                     kMaximumComponentNameBytes, error, false) ||
        !valid_identifier(name)) {
      if (error->empty())
        *error = std::string(path) + ".name must be a component identifier";
      return false;
    }
    const auto definition = components.find(name);
    if (definition == components.end()) {
      *error = std::string(path) + " refers to unknown component '" + name +
               "'";
      return false;
    }

    Value supplied_parameters;
    if (object_has(value, "parameters")) {
      supplied_parameters = value.get("parameters");
      if (supplied_parameters.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
          supplied_parameters.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
        *error = std::string(path) + ".parameters must be an object";
        return false;
      }
    }
    for (size_t index = 0; index < supplied_parameters.size(); ++index) {
      const std::string_view parameter_name =
          supplied_parameters.key_at(index);
      if (definition->second.parameters.find(std::string(parameter_name)) ==
          definition->second.parameters.end()) {
        *error = std::string(path) + ".parameters has unknown parameter '" +
                 std::string(parameter_name) + "'";
        return false;
      }
    }

    ComponentParameters resolved_parameters;
    resolved_parameters.reserve(definition->second.parameters.size());
    for (const auto &[parameter_name, default_value] :
         definition->second.parameters) {
      const Value supplied =
          object_has(supplied_parameters, parameter_name)
              ? supplied_parameters.get(parameter_name) : default_value;
      const std::string parameter_path =
          std::string(path) + ".parameters." + parameter_name;
      const Value resolved =
          resolve_parameter(supplied, parameters, parameter_path, error);
      if (!resolved.valid()) return false;
      resolved_parameters.emplace(parameter_name, resolved);
    }

    if (std::find(component_stack->begin(), component_stack->end(), name) !=
        component_stack->end()) {
      *error = std::string(path) + " creates recursive component '" + name +
               "'";
      return false;
    }
    component_stack->push_back(name);
    const std::string expanded_path = std::string(path) + "." + name + ".root";
    const bool parsed = parse_node(
        definition->second.root, expanded_path, depth + 1, maximum_depth,
        maximum_nodes, node_count, options, components, &resolved_parameters,
        component_stack, output, error);
    component_stack->pop_back();
    return parsed;
  }
  if (++*node_count > maximum_nodes) {
    *error = std::string(path) + " exceeds the maximum widget count";
    return false;
  }
  if (type == "column") output->type = NodeType::column;
  else if (type == "row") output->type = NodeType::row;
  else if (type == "padding") output->type = NodeType::padding;
  else if (type == "label") output->type = NodeType::label;
  else if (type == "paragraph") output->type = NodeType::paragraph;
  else if (type == "text_field") output->type = NodeType::text_field;
  else if (type == "switch") output->type = NodeType::switch_control;
  else if (type == "slider") output->type = NodeType::slider_control;
  else if (type == "number_stepper") output->type = NodeType::number_stepper;
  else if (type == "button") output->type = NodeType::button;
  else {
    *error = std::string(path) + ".type has unsupported value '" + type + "'";
    return false;
  }

  switch (output->type) {
    case NodeType::column:
    case NodeType::row:
      if (!object_keys_are(value,
                           {"type", "children", "spacing", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::padding:
      if (!object_keys_are(value,
                           {"type", "children", "padding", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::label:
      if (!object_keys_are(value,
                           {"type", "text", "typography", "flex", "classes",
                            "binding"},
                           path, error))
        return false;
      break;
    case NodeType::paragraph:
      if (!object_keys_are(value, {"type", "text", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::text_field:
      if (!object_keys_are(value,
                           {"type", "value", "placeholder", "binding",
                            "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::switch_control:
      if (!object_keys_are(value,
                           {"type", "text", "checked", "binding",
                            "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::slider_control:
    case NodeType::number_stepper:
      if (!object_keys_are(value,
                           {"type", "text", "min", "max", "step", "value",
                            "binding", "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::button:
      if (!object_keys_are(value,
                           {"type", "text", "action", "style",
                            "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
  }

  if (object_has(value, "flex") &&
      !read_number(field("flex"), &output->flex,
                   std::string(path) + ".flex", 0.0F, 100.0F, error))
    return false;
  if (object_has(value, "classes") &&
      !read_string(field("classes"), &output->classes,
                   std::string(path) + ".classes", kMaximumClassBytes, error))
    return false;

  if (output->type == NodeType::column || output->type == NodeType::row) {
    if (object_has(value, "spacing") &&
        !read_number(field("spacing"), &output->spacing,
                     std::string(path) + ".spacing", 0.0F, 256.0F, error))
      return false;
    if (object_has(value, "children")) {
      const Value children = value.get("children");
      if (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
          children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
        *error = std::string(path) + ".children must be an array";
        return false;
      }
      output->children.reserve(children.size());
      for (size_t index = 0; index < children.size(); ++index) {
        output->children.emplace_back();
        const std::string child_path = std::string(path) + ".children[" +
                                       std::to_string(index + 1) + "]";
        if (!parse_node(children.at(index), child_path, depth + 1,
                        maximum_depth, maximum_nodes, node_count, options,
                        components, parameters, component_stack,
                        &output->children.back(), error))
          return false;
      }
    }
  } else if (output->type == NodeType::padding) {
    if (!object_has(value, "padding") || !object_has(value, "children")) {
      *error = std::string(path) + " padding requires padding and one child";
      return false;
    }
    if (!read_number(field("padding"), &output->spacing,
                     std::string(path) + ".padding", 0.0F, 256.0F, error))
      return false;
    const Value children = value.get("children");
    if ((children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        children.size() != 1) {
      *error = std::string(path) + ".children must contain exactly one child";
      return false;
    }
    output->children.emplace_back();
    if (!parse_node(children.at(0), std::string(path) + ".children[1]",
                    depth + 1, maximum_depth, maximum_nodes, node_count,
                    options, components, parameters, component_stack,
                    &output->children.back(), error))
      return false;
  } else if (output->type == NodeType::label) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding")) {
      *error = std::string(path) + " does not accept children or spacing";
      return false;
    }
    output->has_text = object_has(value, "text");
    if ((!output->has_text && !object_has(value, "binding")) ||
        (output->has_text &&
         !resolve_text(field("text"), options, &output->text,
                       std::string(path) + ".text", error))) {
      if (error->empty())
        *error = std::string(path) + " label requires text or a binding";
      return false;
    }
    if (object_has(value, "action") || object_has(value, "style") ||
        object_has(value, "accessible_name")) {
      *error = std::string(path) + " label has a button-only property";
      return false;
    }
    if (object_has(value, "typography")) {
      std::string name;
      if (!read_string(field("typography"), &name,
                       std::string(path) + ".typography", 32, error, false) ||
          !parse_typography(name, &output->typography)) {
        if (error->empty())
          *error = std::string(path) + ".typography is unsupported";
        return false;
      }
    }
    if (object_has(value, "binding") &&
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false))
      return false;
  } else if (output->type == NodeType::paragraph) {
    if (!object_has(value, "text") || object_has(value, "children") ||
        object_has(value, "spacing") || object_has(value, "padding")) {
      *error = std::string(path) + " paragraph requires text";
      return false;
    }
    output->has_text = true;
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error))
      return false;
  } else if (output->type == NodeType::text_field) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || !object_has(value, "value") ||
        !object_has(value, "binding") || !object_has(value, "accessible_name")) {
      *error = std::string(path) +
               " text_field requires value, binding, and accessible_name";
      return false;
    }
    if (!read_string(field("value"), &output->text,
                     std::string(path) + ".value", kMaximumTextBytes, error) ||
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false) ||
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (object_has(value, "placeholder") &&
        !resolve_text(field("placeholder"), options,
                      &output->placeholder,
                      std::string(path) + ".placeholder", error))
      return false;
  } else if (output->type == NodeType::switch_control) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || !object_has(value, "text") ||
        !object_has(value, "checked") || !object_has(value, "binding")) {
      *error = std::string(path) +
               " switch requires text, checked, and binding";
      return false;
    }
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error) ||
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false) ||
        !field("checked").boolean(&output->checked)) {
      if (error->empty())
        *error = std::string(path) + ".checked must be a boolean";
      return false;
    }
    if (output->text.empty()) {
      *error = std::string(path) + ".text must not be empty";
      return false;
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty())
      output->accessible_name = output->text;
  } else if (output->type == NodeType::slider_control ||
             output->type == NodeType::number_stepper) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || !object_has(value, "text") ||
        !object_has(value, "min") || !object_has(value, "max") ||
        !object_has(value, "value") || !object_has(value, "binding") ||
        (output->type == NodeType::number_stepper &&
         !object_has(value, "step"))) {
      *error = std::string(path) +
               " requires text, min, max, value, and binding";
      return false;
    }
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error) ||
        !read_finite_number(field("min"), &output->minimum,
                            std::string(path) + ".min", error) ||
        !read_finite_number(field("max"), &output->maximum,
                            std::string(path) + ".max", error) ||
        !read_finite_number(field("value"), &output->number_value,
                            std::string(path) + ".value", error) ||
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false))
      return false;
    if (object_has(value, "step") &&
        !read_finite_number(field("step"), &output->step,
                            std::string(path) + ".step", error))
      return false;
    if (output->minimum >= output->maximum ||
        !std::isfinite(output->maximum - output->minimum) ||
        output->step < 0.0 ||
        (output->type == NodeType::number_stepper && output->step <= 0.0) ||
        output->number_value < output->minimum ||
        output->number_value > output->maximum) {
      *error = std::string(path) + " has an invalid numeric range or value";
      return false;
    }
    if (output->text.empty()) {
      *error = std::string(path) + ".text must not be empty";
      return false;
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty())
      output->accessible_name = output->text;
  } else if (output->type == NodeType::button) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || object_has(value, "typography") ||
        !object_has(value, "action")) {
      *error = std::string(path) +
               " button requires action and has no typography";
      return false;
    }
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error) ||
        !read_string(field("action"), &output->action,
                     std::string(path) + ".action", kMaximumActionBytes,
                     error, false))
      return false;
    if (object_has(value, "style")) {
      std::string style;
      if (!read_string(field("style"), &style,
                       std::string(path) + ".style", 32, error, false) ||
          !parse_button_style(style, &output->style)) {
        if (error->empty())
          *error = std::string(path) + ".style is unsupported";
        return false;
      }
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty())
      output->accessible_name = output->text;
  }
  return true;
}

struct WidgetGuard {
  plainroot_ui_widget *widget = nullptr;
  ~WidgetGuard() {
    if (widget != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(widget);
  }
  plainroot_ui_widget *release() noexcept {
    return std::exchange(widget, nullptr);
  }
};

void dispatch_action(void *user_data, plainroot_ui_widget *) {
  auto *binding = static_cast<plainroot_toolkit_lua_action_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr ||
      binding->view->action == nullptr)
    return;
  try {
    binding->view->action(binding->view->user_data,
                          binding->action_id.data(),
                          static_cast<uint32_t>(binding->action_id.size()));
  } catch (...) {
    // Never propagate exceptions across the public callback boundary.
  }
}

plainroot_toolkit_lua_binding *find_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->bindings.find(std::string(id));
  return found == view->bindings.end() ? nullptr : found->second.get();
}

plainroot_toolkit_lua_boolean_binding *find_boolean_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->boolean_bindings.find(std::string(id));
  return found == view->boolean_bindings.end() ? nullptr : found->second.get();
}

plainroot_toolkit_lua_number_binding *find_number_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->number_bindings.find(std::string(id));
  return found == view->number_bindings.end() ? nullptr : found->second.get();
}

plainroot_ui_result_v1 set_number_widget(plainroot_ui_widget *widget,
                                         bool stepper, double value) {
  if (widget == nullptr) return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  return stepper ? plainroot_ui_number_stepper_set_value_v1(widget, value)
                 : plainroot_ui_slider_set_value_v1(widget, value);
}

plainroot_ui_result_v1 get_number_widget(const plainroot_ui_widget *widget,
                                         bool stepper, double *value) {
  if (widget == nullptr) return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  return stepper ? plainroot_ui_number_stepper_get_value_v1(widget, value)
                 : plainroot_ui_slider_get_value_v1(widget, value);
}

void rollback_number_widgets(
    plainroot_toolkit_lua_number_binding *binding, double value) noexcept {
  if (binding == nullptr) return;
  for (const auto &[widget, stepper] : binding->widgets) {
    try {
      (void)set_number_widget(widget, stepper, value);
    } catch (...) {
    }
  }
  binding->updating_widgets = false;
}

bool collect_field_bindings(plainroot_toolkit_lua_view *view, const Node &node,
                            std::string_view path, std::string *error) {
  if (node.type == NodeType::text_field) {
    auto found = view->bindings.find(node.binding);
    if (found == view->bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->value = node.text;
      binding->initial_value = node.text;
      binding->value_from_field = true;
      const std::string binding_id = binding->id;
      view->bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->value != node.text) {
      *error = std::string(path) +
               " has a text field whose initial value conflicts with its binding";
      return false;
    }
  }
  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_field_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

bool collect_label_bindings(plainroot_toolkit_lua_view *view, const Node &node,
                            std::string_view path, std::string *error) {
  if (node.type == NodeType::label && !node.binding.empty()) {
    auto found = view->bindings.find(node.binding);
    if (found == view->bindings.end()) {
      if (!node.has_text) {
        *error = std::string(path) +
                 " label binding has no initial text or text field";
        return false;
      }
      auto binding = std::make_unique<plainroot_toolkit_lua_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->value = node.text;
      binding->initial_value = node.text;
      const std::string binding_id = binding->id;
      view->bindings.emplace(binding_id, std::move(binding));
    } else if (!found->second->value_from_field && node.has_text &&
               found->second->value != node.text) {
      *error = std::string(path) +
               " has a binding whose initial label text does not match";
      return false;
    }
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_label_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

bool collect_boolean_bindings(plainroot_toolkit_lua_view *view,
                              const Node &node, std::string_view path,
                              std::string *error) {
  if (node.type == NodeType::switch_control) {
    if (view->bindings.contains(node.binding)) {
      *error = std::string(path) +
               " uses a binding ID that already has string type";
      return false;
    }
    auto found = view->boolean_bindings.find(node.binding);
    if (found == view->boolean_bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_boolean_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->value = node.checked;
      binding->initial_value = node.checked;
      const std::string binding_id = binding->id;
      view->boolean_bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->value != node.checked) {
      *error = std::string(path) +
               " has a switch whose initial value conflicts with its binding";
      return false;
    }
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_boolean_bindings(view, node.children[index], child_path,
                                  error))
      return false;
  }
  return true;
}

bool collect_number_bindings(plainroot_toolkit_lua_view *view,
                             const Node &node, std::string_view path,
                             std::string *error) {
  if (node.type == NodeType::slider_control ||
      node.type == NodeType::number_stepper) {
    if (view->bindings.contains(node.binding) ||
        view->boolean_bindings.contains(node.binding)) {
      *error = std::string(path) +
               " uses a binding ID that already has another value type";
      return false;
    }
    auto found = view->number_bindings.find(node.binding);
    if (found == view->number_bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_number_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->value = node.number_value;
      binding->initial_value = node.number_value;
      binding->minimum = node.minimum;
      binding->maximum = node.maximum;
      binding->step = node.step;
      const std::string binding_id = binding->id;
      view->number_bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->value != node.number_value ||
               found->second->minimum != node.minimum ||
               found->second->maximum != node.maximum ||
               found->second->step != node.step) {
      *error = std::string(path) +
               " has numeric settings that conflict with its binding";
      return false;
    }
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_number_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

void dispatch_string_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding = static_cast<plainroot_toolkit_lua_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr)
    return;
  const char *value_utf8 = nullptr;
  uint32_t value_length = 0;
  if (plainroot_ui_text_field_get_text_v1(source, &value_utf8, &value_length) !=
          PLAINROOT_UI_RESULT_OK ||
      (value_length != 0 && value_utf8 == nullptr))
    return;

  try {
    std::string value(value_utf8 == nullptr ? "" : value_utf8, value_length);
    binding->value.swap(value);
    binding->dirty = binding->value != binding->initial_value;
    for (auto *widget : binding->widgets) {
      if (widget != source)
        (void)plainroot_ui_widget_set_text_v1(
            widget, binding->value.data(),
            static_cast<uint32_t>(binding->value.size()));
    }
    auto *view = binding->view;
    if (view->string_changed != nullptr) {
      view->string_changed(
          view->string_changed_user_data, binding->id.data(),
          static_cast<uint32_t>(binding->id.size()), binding->value.data(),
          static_cast<uint32_t>(binding->value.size()));
    }
  } catch (...) {
    // Never propagate exceptions across this C callback boundary.
  }
}

void dispatch_boolean_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding =
      static_cast<plainroot_toolkit_lua_boolean_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr ||
      binding->updating_widgets)
    return;

  uint32_t checked = 0;
  if (plainroot_ui_switch_get_checked_v1(source, &checked) !=
      PLAINROOT_UI_RESULT_OK)
    return;
  binding->value = checked != 0;
  binding->dirty = binding->value != binding->initial_value;
  binding->updating_widgets = true;
  for (auto *widget : binding->widgets) {
    if (widget != source)
      (void)plainroot_ui_switch_set_checked_v1(widget, checked);
  }
  binding->updating_widgets = false;

  auto *view = binding->view;
  if (view->boolean_changed != nullptr) {
    try {
      view->boolean_changed(
          view->boolean_changed_user_data, binding->id.data(),
          static_cast<uint32_t>(binding->id.size()), checked);
    } catch (...) {
      // Never propagate exceptions across this C callback boundary.
    }
  }
}

void dispatch_number_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding = static_cast<plainroot_toolkit_lua_number_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr ||
      binding->updating_widgets)
    return;

  double value = 0.0;
  const auto source_widget = std::find_if(
      binding->widgets.begin(), binding->widgets.end(),
      [source](const auto &entry) { return entry.first == source; });
  if (source_widget == binding->widgets.end() ||
      get_number_widget(source, source_widget->second, &value) !=
          PLAINROOT_UI_RESULT_OK ||
      !std::isfinite(value))
    return;
  binding->value = value;
  binding->dirty = binding->value != binding->initial_value;
  binding->updating_widgets = true;
  for (const auto &[widget, stepper] : binding->widgets)
    if (widget != source) (void)set_number_widget(widget, stepper, value);
  binding->updating_widgets = false;

  auto *view = binding->view;
  if (view->number_changed != nullptr) {
    try {
      view->number_changed(
          view->number_changed_user_data, binding->id.data(),
          static_cast<uint32_t>(binding->id.size()), value);
    } catch (...) {
      // Never propagate exceptions across this C callback boundary.
    }
  }
}

plainroot_ui_widget *build_node(
    plainroot_toolkit_lua_view *view, const Node &node, std::string_view path,
    std::string *error) {
  WidgetGuard guard;
  switch (node.type) {
    case NodeType::column:
    case NodeType::row:
      guard.widget = plainroot_ui_box_create_v1(
          view->context,
          node.type == NodeType::column ? PLAINROOT_UI_AXIS_VERTICAL
                                        : PLAINROOT_UI_AXIS_HORIZONTAL,
          node.spacing, node.flex);
      break;
    case NodeType::padding:
      guard.widget = plainroot_ui_padding_create_v1(
          view->context, node.spacing, node.spacing, node.spacing,
          node.spacing, node.flex);
      break;
    case NodeType::label: {
      auto *binding = node.binding.empty()
          ? nullptr : find_binding(view, node.binding);
      if (!node.binding.empty() && binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      const std::string &text = binding == nullptr ? node.text : binding->value;
      guard.widget = plainroot_ui_label_create_v1(
          view->context, text.data(), static_cast<uint32_t>(text.size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_V3, node.flex);
      if (guard.widget != nullptr &&
          plainroot_ui_label_set_typography_v1(guard.widget,
                                               node.typography) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set label typography";
        return nullptr;
      }
      if (guard.widget != nullptr && binding != nullptr)
        binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::paragraph:
      guard.widget = plainroot_ui_rich_text_create_v1(
          view->context, 0.0F, node.flex);
      if (guard.widget != nullptr &&
          plainroot_ui_rich_text_append_v1(
              guard.widget, node.text.data(),
              static_cast<uint32_t>(node.text.size()),
              PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr,
              nullptr) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not create wrapped text";
        return nullptr;
      }
      break;
    case NodeType::text_field: {
      auto *binding = find_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      guard.widget = plainroot_ui_text_field_create_v1(
          view->context, binding->value.data(),
          static_cast<uint32_t>(binding->value.size()),
          node.placeholder.data(),
          static_cast<uint32_t>(node.placeholder.size()),
          static_cast<uint32_t>(kMaximumTextBytes), node.flex,
          dispatch_string_changed, binding);
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set text field accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr) binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::switch_control: {
      auto *binding = find_boolean_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing boolean binding";
        return nullptr;
      }
      guard.widget = plainroot_ui_switch_create_v1(
          view->context, node.text.data(),
          static_cast<uint32_t>(node.text.size()),
          binding->value ? 1U : 0U, node.flex, dispatch_boolean_changed,
          binding);
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set switch accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr) binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::slider_control:
    case NodeType::number_stepper: {
      auto *binding = find_number_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing numeric binding";
        return nullptr;
      }
      const bool stepper = node.type == NodeType::number_stepper;
      guard.widget = stepper
          ? plainroot_ui_number_stepper_create_v1(
                view->context, node.text.data(),
                static_cast<uint32_t>(node.text.size()), node.minimum,
                node.maximum, node.step, binding->value, node.flex,
                dispatch_number_changed, binding)
          : plainroot_ui_slider_create_v1(
                view->context, node.text.data(),
                static_cast<uint32_t>(node.text.size()), node.minimum,
                node.maximum, node.step, binding->value, node.flex,
                dispatch_number_changed, binding);
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set numeric control accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr)
        binding->widgets.emplace_back(guard.widget, stepper);
      break;
    }
    case NodeType::button: {
      auto binding = std::make_unique<plainroot_toolkit_lua_action_binding>();
      binding->view = view;
      binding->action_id = node.action;
      auto *binding_pointer = binding.get();
      view->actions.push_back(std::move(binding));
      guard.widget = plainroot_ui_button_create_v1(
          view->context, node.text.data(),
          static_cast<uint32_t>(node.text.size()), node.flex,
          dispatch_action, binding_pointer);
      if (guard.widget != nullptr &&
          plainroot_ui_button_set_style_v1(guard.widget, node.style) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set button style";
        return nullptr;
      }
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set button accessible name";
        return nullptr;
      }
      break;
    }
  }

  if (guard.widget == nullptr) {
    *error = std::string(path) + " could not create its UI widget";
    return nullptr;
  }
  if (!node.classes.empty() &&
      plainroot_ui_widget_set_style_classes_v1(
          guard.widget, node.classes.data(),
          static_cast<uint32_t>(node.classes.size())) != PLAINROOT_UI_RESULT_OK) {
    *error = std::string(path) + " has invalid CSS classes";
    return nullptr;
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    WidgetGuard child{build_node(view, node.children[index], child_path, error)};
    if (child.widget == nullptr) return nullptr;
    if (plainroot_ui_widget_add_child_v1(guard.widget, child.widget) !=
        PLAINROOT_UI_RESULT_OK) {
      *error = child_path + " cannot be attached to its parent";
      return nullptr;
    }
    (void)child.release();
  }
  return guard.release();
}

plainroot_toolkit_lua_result_v1 copy_compatible_binding_state(
    const plainroot_toolkit_lua_view *source,
    plainroot_toolkit_lua_view *destination, char *error_buffer,
    size_t error_buffer_size) {
  for (const auto &[id, binding] : source->bindings) {
    if (!binding->dirty || !destination->bindings.contains(id)) continue;
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value.data(), static_cast<uint32_t>(binding->value.size()),
        error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return result;
  }

  for (const auto &[id, binding] : source->boolean_bindings) {
    if (!binding->dirty || !destination->boolean_bindings.contains(id)) continue;
    const auto result = plainroot_toolkit_lua_view_set_boolean_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value ? 1U : 0U, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return result;
  }

  for (const auto &[id, binding] : source->number_bindings) {
    const auto found = destination->number_bindings.find(id);
    if (!binding->dirty || found == destination->number_bindings.end() ||
        found->second->minimum != binding->minimum ||
        found->second->maximum != binding->maximum ||
        found->second->step != binding->step)
      continue;
    const auto result = plainroot_toolkit_lua_view_set_number_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return result;
  }

  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

void rebind_view_callbacks(plainroot_toolkit_lua_view *view) noexcept {
  for (auto &action : view->actions) action->view = view;
  for (auto &entry : view->bindings) entry.second->view = view;
  for (auto &entry : view->boolean_bindings) entry.second->view = view;
  for (auto &entry : view->number_bindings) entry.second->view = view;
}

void discard_replacement(
    std::unique_ptr<plainroot_toolkit_lua_view> &replacement,
    plainroot_ui_widget *parent) noexcept {
  if (replacement == nullptr || replacement->root == nullptr) return;
  (void)plainroot_ui_widget_remove_child_v1(parent, replacement->root);
  if (plainroot_ui_widget_destroy_subtree_v1(replacement->root) ==
      PLAINROOT_UI_RESULT_OK) {
    replacement->root = nullptr;
  } else {
    // Keep callback records alive if the UI refuses destruction. The view is
    // not published, but leaking it is safer than leaving widget callbacks
    // pointing at freed records.
    (void)replacement.release();
  }
}

}  // namespace

extern "C" uint32_t plainroot_toolkit_lua_abi_version(void) {
  return PLAINROOT_TOOLKIT_LUA_ABI_VERSION;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size) {
  if (output != nullptr) *output = nullptr;
  if (context == nullptr || parent == nullptr || path_utf8 == nullptr ||
      path_utf8[0] == '\0' || output == nullptr ||
      (options != nullptr && options->struct_size < sizeof(*options))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua view arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    uint32_t maximum_nodes = options == nullptr || options->maximum_nodes == 0
        ? kDefaultMaximumNodes : options->maximum_nodes;
    uint32_t maximum_depth = options == nullptr || options->maximum_depth == 0
        ? kDefaultMaximumDepth : options->maximum_depth;
    if (maximum_nodes > kHardMaximumNodes || maximum_nodes == 0 ||
        maximum_depth > kHardMaximumDepth || maximum_depth == 0) {
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua view limits exceed their hard maximum");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }

    plainroot::config::Document document;
    std::string load_error;
    if (!plainroot::config::Document::load_lua(path_utf8, &document,
                                                &load_error)) {
      set_error(error_buffer, error_buffer_size, load_error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR;
    }

    const Value root = document.root();
    std::string error;
    if (!object_keys_are(root, {"api_version", "root", "components"},
                         "document", &error) ||
        !object_has(root, "api_version") || !object_has(root, "root")) {
      if (error.empty()) error = "document requires api_version and root";
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    int64_t api_version = 0;
    if (!root.get("api_version").integer(&api_version) || api_version != 1) {
      set_error(error_buffer, error_buffer_size,
                "document.api_version must be the integer 1");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    ComponentDefinitions components;
    if (object_has(root, "components") &&
        !parse_component_definitions(root.get("components"), &components,
                                     &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    plainroot_toolkit_lua_view_options_v1 validation_options{};
    const plainroot_toolkit_lua_view_options_v1 *validation_options_pointer =
        nullptr;
    if (options != nullptr) {
      validation_options = *options;
      validation_options.translate = nullptr;
      validation_options_pointer = &validation_options;
    }
    uint32_t validated_component_nodes = 0;
    for (const auto &[name, definition] : components) {
      Node validated_component;
      std::vector<std::string> component_stack{name};
      const std::string component_path = "components." + name + ".root";
      if (!parse_node(definition.root, component_path, 1, maximum_depth,
                      kHardMaximumNodes, &validated_component_nodes,
                      validation_options_pointer, components,
                      &definition.parameters, &component_stack,
                      &validated_component, &error)) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
    }

    Node descriptor;
    uint32_t node_count = 0;
    std::vector<std::string> component_stack;
    if (!parse_node(root.get("root"), "root", 1, maximum_depth,
                    maximum_nodes, &node_count, options, components, nullptr,
                    &component_stack, &descriptor, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    bool has_action = false;
    const auto inspect_actions = [&](const auto &self, const Node &node) -> void {
      if (node.type == NodeType::button) has_action = true;
      for (const auto &child : node.children) self(self, child);
    };
    inspect_actions(inspect_actions, descriptor);
    if (has_action && (options == nullptr || options->action == nullptr)) {
      set_error(error_buffer, error_buffer_size,
                "view contains buttons but no host action callback was provided");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }

    auto view = std::make_unique<plainroot_toolkit_lua_view>();
    view->context = context;
    view->parent = parent;
    view->source_path = path_utf8;
    view->maximum_nodes = maximum_nodes;
    view->maximum_depth = maximum_depth;
    view->translate = options == nullptr ? nullptr : options->translate;
    view->action = options == nullptr ? nullptr : options->action;
    view->user_data = options == nullptr ? nullptr : options->user_data;
    if (!collect_field_bindings(view.get(), descriptor, "root", &error) ||
        !collect_label_bindings(view.get(), descriptor, "root", &error) ||
        !collect_boolean_bindings(view.get(), descriptor, "root", &error) ||
        !collect_number_bindings(view.get(), descriptor, "root", &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    WidgetGuard built_root{build_node(view.get(), descriptor, "root", &error)};
    if (built_root.widget == nullptr) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    if (plainroot_ui_widget_add_child_v1(parent, built_root.widget) !=
        PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "view root cannot be attached to the supplied parent");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    view->root = built_root.release();
    *output = view.release();
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while creating toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (const std::exception &exception) {
    set_error(error_buffer, error_buffer_size, exception.what());
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while creating toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_root_v1(
    const plainroot_toolkit_lua_view *view) {
  return view == nullptr ? nullptr : view->root;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reload_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || view->context == nullptr || view->parent == nullptr ||
      view->root == nullptr || view->source_path.empty()) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view is not reloadable");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  std::unique_ptr<plainroot_toolkit_lua_view> replacement;
  try {
    plainroot_toolkit_lua_view_options_v1 options{};
    options.struct_size = sizeof(options);
    options.maximum_nodes = view->maximum_nodes;
    options.maximum_depth = view->maximum_depth;
    options.translate = view->translate;
    options.action = view->action;
    options.user_data = view->user_data;

    plainroot_toolkit_lua_view *replacement_raw = nullptr;
    const auto create_result = plainroot_toolkit_lua_view_create_v1(
        view->context, view->parent, view->source_path.c_str(), &options,
        &replacement_raw, error_buffer, error_buffer_size);
    if (create_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return create_result;
    replacement.reset(replacement_raw);

    const auto state_result = copy_compatible_binding_state(
        view, replacement.get(), error_buffer, error_buffer_size);
    if (state_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      discard_replacement(replacement, view->parent);
      return state_result;
    }

    replacement->string_changed = view->string_changed;
    replacement->string_changed_user_data = view->string_changed_user_data;
    replacement->boolean_changed = view->boolean_changed;
    replacement->boolean_changed_user_data = view->boolean_changed_user_data;
    replacement->number_changed = view->number_changed;
    replacement->number_changed_user_data = view->number_changed_user_data;

    if (plainroot_ui_widget_destroy_subtree_v1(view->root) !=
        PLAINROOT_UI_RESULT_OK) {
      discard_replacement(replacement, view->parent);
      set_error(error_buffer, error_buffer_size,
                "unable to replace toolkit Lua view while its subtree is active");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }

    static_assert(std::is_nothrow_move_assignable_v<
                  plainroot_toolkit_lua_view>);
    *view = std::move(*replacement);
    replacement->root = nullptr;
    rebind_view_callbacks(view);
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    discard_replacement(replacement, view->parent);
    set_error(error_buffer, error_buffer_size,
              "out of memory while reloading toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    discard_replacement(replacement, view->parent);
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reloading toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_string_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->string_changed = changed;
  view->string_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_boolean_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->boolean_changed = changed;
  view->boolean_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_number_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->number_changed = changed;
  view->number_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char **value_utf8,
    uint32_t *value_length, char *error_buffer, size_t error_buffer_size) {
  if (value_utf8 != nullptr) *value_utf8 = nullptr;
  if (value_length != nullptr) *value_length = 0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || value_utf8 == nullptr ||
      value_length == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua string binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    const auto *binding = find_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_boolean_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not string type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua string binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *value_utf8 = binding->value.data();
    *value_length = static_cast<uint32_t>(binding->value.size());
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char *value_utf8, uint32_t value_length,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr ||
      binding_id_length == 0 || binding_id_length > kMaximumBindingBytes ||
      value_length > kMaximumTextBytes ||
      (value_length != 0 && value_utf8 == nullptr) ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length)) ||
      !valid_utf8(std::string_view(value_utf8 == nullptr ? "" : value_utf8,
                                   value_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua string binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_boolean_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not string type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua string binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    std::string new_value(value_utf8 == nullptr ? "" : value_utf8, value_length);
    for (auto *widget : binding->widgets) {
      if (plainroot_ui_widget_set_text_v1(
              widget, new_value.data(),
              static_cast<uint32_t>(new_value.size())) !=
          PLAINROOT_UI_RESULT_OK) {
        for (auto *rollback_widget : binding->widgets)
          (void)plainroot_ui_widget_set_text_v1(
              rollback_widget, binding->value.data(),
              static_cast<uint32_t>(binding->value.size()));
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua string binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    binding->value.swap(new_value);
    binding->dirty = binding->value != binding->initial_value;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t *checked, char *error_buffer,
    size_t error_buffer_size) {
  if (checked != nullptr) *checked = 0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || checked == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua boolean binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_boolean_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not boolean type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua boolean binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *checked = binding->value ? 1U : 0U;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t checked, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || checked > 1 ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua boolean binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_boolean_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not boolean type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua boolean binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    const bool new_value = checked != 0;
    const bool old_value = binding->value;
    binding->updating_widgets = true;
    for (auto *widget : binding->widgets) {
      if (plainroot_ui_switch_set_checked_v1(widget, checked) !=
          PLAINROOT_UI_RESULT_OK) {
        const uint32_t rollback = old_value ? 1U : 0U;
        for (auto *rollback_widget : binding->widgets)
          (void)plainroot_ui_switch_set_checked_v1(rollback_widget, rollback);
        binding->updating_widgets = false;
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua boolean binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    binding->value = new_value;
    binding->dirty = binding->value != binding->initial_value;
    binding->updating_widgets = false;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double *value, char *error_buffer,
    size_t error_buffer_size) {
  if (value != nullptr) *value = 0.0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || value == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua numeric binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    const auto *binding = find_number_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_boolean_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not numeric type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua numeric binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *value = binding->value;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double value, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || !std::isfinite(value) ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua numeric binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  plainroot_toolkit_lua_number_binding *binding = nullptr;
  double old_value = 0.0;
  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    binding = find_number_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_boolean_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not numeric type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua numeric binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    old_value = binding->value;
    binding->updating_widgets = true;
    for (const auto &[widget, stepper] : binding->widgets) {
      if (set_number_widget(widget, stepper, value) != PLAINROOT_UI_RESULT_OK) {
        rollback_number_widgets(binding, old_value);
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua numeric binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    double normalized_value = value;
    if (!binding->widgets.empty() &&
        get_number_widget(binding->widgets.front().first,
                          binding->widgets.front().second,
                          &normalized_value) != PLAINROOT_UI_RESULT_OK) {
      rollback_number_widgets(binding, old_value);
      set_error(error_buffer, error_buffer_size,
                "unable to read updated toolkit Lua numeric binding");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    binding->value = normalized_value;
    binding->dirty = binding->value != binding->initial_value;
    binding->updating_widgets = false;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    if (binding != nullptr && binding->updating_widgets)
      rollback_number_widgets(binding, old_value);
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    if (binding != nullptr && binding->updating_widgets)
      rollback_number_widgets(binding, old_value);
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reset_binding_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua binding reset arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string_view binding_id(binding_id_utf8, binding_id_length);
    if (auto *binding = find_binding(view, binding_id); binding != nullptr) {
      return plainroot_toolkit_lua_view_set_string_v1(
          view, binding_id_utf8, binding_id_length,
          binding->initial_value.data(),
          static_cast<uint32_t>(binding->initial_value.size()), error_buffer,
          error_buffer_size);
    }
    if (auto *binding = find_boolean_binding(view, binding_id);
        binding != nullptr) {
      return plainroot_toolkit_lua_view_set_boolean_v1(
          view, binding_id_utf8, binding_id_length,
          binding->initial_value ? 1U : 0U, error_buffer, error_buffer_size);
    }
    if (auto *binding = find_number_binding(view, binding_id);
        binding != nullptr) {
      return plainroot_toolkit_lua_view_set_number_v1(
          view, binding_id_utf8, binding_id_length, binding->initial_value,
          error_buffer, error_buffer_size);
    }
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua binding was not found");
    return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while resetting toolkit Lua binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while resetting toolkit Lua binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_destroy_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  // The UI API detaches an attached subtree as part of destruction. Keeping
  // this as one operation avoids leaving a live view detached if destruction
  // is refused (for example, while a modal intersects the subtree).
  if (plainroot_ui_widget_destroy_subtree_v1(view->root) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error_buffer, error_buffer_size,
              "unable to destroy toolkit Lua view widgets");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  delete view;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

#include "application_manifest_internal.hpp"

#include <plainroot/state/form.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr size_t kMaximumResolvedPathBytes = 4096;

void set_error(char *buffer, size_t size, std::string_view message) noexcept {
  if (buffer == nullptr || size == 0) return;
  const size_t count = std::min(size - 1, message.size());
  if (count != 0) std::memcpy(buffer, message.data(), count);
  buffer[count] = '\0';
}

size_t bounded_string_length(const char *value, size_t maximum) noexcept {
  if (value == nullptr) return 0;
  size_t length = 0;
  while (length < maximum && value[length] != '\0') ++length;
  return length;
}

void validation_action(void *, const char *, uint32_t) {}

void validation_route(void *, const char *, uint32_t) {}

struct WidgetLease {
  plainroot_ui_widget *widget = nullptr;

  ~WidgetLease() {
    if (widget != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(widget);
  }

  plainroot_ui_result_v1 reset() noexcept {
    if (widget == nullptr) return PLAINROOT_UI_RESULT_OK;
    const auto result = plainroot_ui_widget_destroy_subtree_v1(widget);
    if (result == PLAINROOT_UI_RESULT_OK) widget = nullptr;
    return result;
  }
};

struct ViewLease {
  plainroot_toolkit_lua_view *view = nullptr;

  ~ViewLease() {
    if (view != nullptr)
      (void)plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0);
  }

  plainroot_toolkit_lua_result_v1 reset(char *error_buffer,
                                        size_t error_buffer_size) noexcept {
    if (view == nullptr) return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
    const auto result = plainroot_toolkit_lua_view_destroy_v1(
        view, error_buffer, error_buffer_size);
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK) view = nullptr;
    return result;
  }
};

bool route_exists(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view route_id) {
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_route_count_v1(manifest);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_route_v1 route{};
    route.struct_size = sizeof(route);
    if (plainroot_toolkit_lua_application_manifest_get_route_v1(
            manifest, index, &route) != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;
    if (route.id_length == route_id.size() &&
        std::string_view(route.id_utf8, route.id_length) == route_id)
      return true;
  }
  return false;
}

bool resource_exists(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id) {
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_resource_count_v1(manifest);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_resource_v1 resource{};
    resource.struct_size = sizeof(resource);
    if (plainroot_toolkit_lua_application_manifest_get_resource_v1(
            manifest, index, &resource) != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;
    if (resource.id_length == resource_id.size() &&
        std::string_view(resource.id_utf8, resource.id_length) == resource_id)
      return true;
  }
  return false;
}

bool model_schema(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::vector<std::vector<plainroot_toolkit_lua_model_field_definition_v1>>
        *fields,
    std::vector<plainroot_toolkit_lua_model_collection_v1> *collections) {
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_model_count_v1(manifest);
  fields->reserve(count);
  collections->reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_model_v1 model{};
    model.struct_size = sizeof(model);
    if (plainroot_toolkit_lua_application_manifest_get_model_v1(
            manifest, index, &model) != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;

    fields->emplace_back();
    auto &model_fields = fields->back();
    model_fields.reserve(model.field_count);
    for (uint32_t field_index = 0; field_index < model.field_count;
         ++field_index) {
      plainroot_toolkit_lua_manifest_model_field_v1 source{};
      source.struct_size = sizeof(source);
      if (plainroot_toolkit_lua_application_manifest_get_model_field_v1(
              manifest, index, field_index, &source) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK)
        return false;
      plainroot_toolkit_lua_model_field_definition_v1 field{};
      field.struct_size = sizeof(field);
      field.name_utf8 = source.id_utf8;
      field.name_length = source.id_length;
      field.value_type = source.value_type;
      model_fields.push_back(field);
    }

    plainroot_toolkit_lua_model_collection_v1 collection{};
    collection.struct_size = sizeof(collection);
    collection.name_utf8 = model.id_utf8;
    collection.name_length = model.id_length;
    collection.key_type = model.key_type;
    collection.fields = model_fields.empty() ? nullptr : model_fields.data();
    collection.field_count = static_cast<uint32_t>(model_fields.size());
    collection.items = nullptr;
    collection.item_count = 0;
    collections->push_back(collection);
  }
  return true;
}

bool route_schema(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::vector<plainroot_toolkit_lua_route_definition_v1> *routes) {
  const uint32_t count =
      plainroot_toolkit_lua_application_manifest_route_count_v1(manifest);
  routes->reserve(count);
  for (uint32_t index = 0; index < count; ++index) {
    plainroot_toolkit_lua_manifest_route_v1 source{};
    source.struct_size = sizeof(source);
    if (plainroot_toolkit_lua_application_manifest_get_route_v1(
            manifest, index, &source) != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return false;
    plainroot_toolkit_lua_route_definition_v1 route{};
    route.struct_size = sizeof(route);
    route.route_id_utf8 = source.id_utf8;
    route.route_id_length = source.id_length;
    routes->push_back(route);
  }
  return true;
}

plainroot_toolkit_lua_result_v1 validate_forms(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const plainroot_toolkit_lua_view *view,
    std::string *error) {
  std::vector<std::string> expected;
  const uint32_t form_count =
      plainroot_toolkit_lua_application_manifest_form_count_v1(manifest);
  for (uint32_t form_index = 0; form_index < form_count; ++form_index) {
    plainroot_toolkit_lua_manifest_form_v1 form{};
    form.struct_size = sizeof(form);
    if (plainroot_toolkit_lua_application_manifest_get_form_v1(
            manifest, form_index, &form) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      *error = "unable to read manifest form metadata";
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    if (form.view_resource_id_length != resource_id.size() ||
        std::string_view(form.view_resource_id_utf8,
                         form.view_resource_id_length) != resource_id)
      continue;
    for (uint32_t field_index = 0; field_index < form.field_count;
         ++field_index) {
      plainroot_toolkit_lua_manifest_form_field_v1 field{};
      field.struct_size = sizeof(field);
      if (plainroot_toolkit_lua_application_manifest_get_form_field_v1(
              manifest, form_index, field_index, &field) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        *error = "unable to read manifest form field metadata";
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
      expected.emplace_back(field.binding_id_utf8, field.binding_id_length);
    }
  }
  std::sort(expected.begin(), expected.end());
  expected.erase(std::unique(expected.begin(), expected.end()),
                 expected.end());

  plainroot_state_form_snapshot *snapshot = nullptr;
  std::array<char, 512> snapshot_error{};
  const auto snapshot_result = plainroot_toolkit_lua_view_form_snapshot_v1(
      view, &snapshot, snapshot_error.data(), snapshot_error.size());
  if (snapshot_result == PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR &&
      expected.empty()) {
    if (snapshot != nullptr)
      plainroot_state_form_snapshot_release_v1(snapshot);
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  }
  if (snapshot_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    *error = expected.empty()
        ? "view resource '" + std::string(resource_id) +
              "' declares form fields missing from the manifest"
        : "view resource '" + std::string(resource_id) +
              "' does not match its declared manifest forms";
    if (snapshot_error[0] != '\0') {
      *error += ": ";
      *error += snapshot_error.data();
    }
    if (snapshot != nullptr)
      plainroot_state_form_snapshot_release_v1(snapshot);
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }

  size_t actual_count = 0;
  if (plainroot_state_form_snapshot_field_count_v1(snapshot, &actual_count) !=
      PLAINROOT_STATE_OK) {
    plainroot_state_form_snapshot_release_v1(snapshot);
    *error = "unable to inspect view form fields";
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  std::vector<std::string> actual;
  actual.reserve(actual_count);
  for (size_t index = 0; index < actual_count; ++index) {
    plainroot_state_form_field_v1 field{};
    field.struct_size = sizeof(field);
    if (plainroot_state_form_snapshot_field_v1(snapshot, index, &field) !=
        PLAINROOT_STATE_OK) {
      plainroot_state_form_snapshot_release_v1(snapshot);
      *error = "unable to inspect a view form field";
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    actual.emplace_back(field.name, field.name_size);
  }
  plainroot_state_form_snapshot_release_v1(snapshot);
  std::sort(actual.begin(), actual.end());
  if (actual != expected) {
    *error = "view resource '" + std::string(resource_id) +
        "' form fields do not match the manifest";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

plainroot_toolkit_lua_result_v1 validate_navigation(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const plainroot_toolkit_lua_view *view,
    std::string *error) {
  plainroot_toolkit_lua_navigation_manifest_v1 navigation{};
  navigation.struct_size = sizeof(navigation);
  if (plainroot_toolkit_lua_view_get_navigation_v1(view, &navigation) !=
      PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    *error = "unable to inspect view navigation metadata";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
  if (navigation.start_destination_length != 0 &&
      !route_exists(manifest,
                    {navigation.start_destination_utf8,
                     navigation.start_destination_length})) {
    *error = "view resource '" + std::string(resource_id) +
        "' has a start destination absent from the manifest";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
  for (uint32_t index = 0; index < navigation.destination_count; ++index) {
    plainroot_toolkit_lua_navigation_destination_v1 destination{};
    destination.struct_size = sizeof(destination);
    if (plainroot_toolkit_lua_view_get_navigation_destination_v1(
            view, index, &destination) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      *error = "unable to inspect a view navigation destination";
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    if (!route_exists(manifest,
                      {destination.route_id_utf8,
                       destination.route_id_length})) {
      *error = "view resource '" + std::string(resource_id) +
          "' has a navigation destination absent from the manifest";
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
  }
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

plainroot_toolkit_lua_result_v1 validate_one_view(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_ui_context *context, plainroot_ui_widget *staging_parent,
    const plainroot_toolkit_lua_manifest_view_source_v1 &source,
    const std::vector<plainroot_toolkit_lua_model_collection_v1>
        &model_collections,
    const std::vector<plainroot_toolkit_lua_route_definition_v1> &routes,
    std::string *error) {
  if (source.struct_size < sizeof(source) ||
      source.resource_id_utf8 == nullptr ||
      source.resource_id_length > 64 || source.resource_id_length == 0 ||
      source.resolved_path_utf8 == nullptr) {
    *error = "manifest view source is invalid or names an unknown resource";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  const std::string_view resource_id(source.resource_id_utf8,
                                    source.resource_id_length);
  if (!resource_exists(manifest, resource_id)) {
    *error = "manifest view source is invalid or names an unknown resource";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  const size_t path_length =
      bounded_string_length(source.resolved_path_utf8,
                            kMaximumResolvedPathBytes + 1);
  if (path_length == 0 || path_length > kMaximumResolvedPathBytes) {
    *error = "resolved manifest view path is empty or exceeds its limit";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  if (source.view_options != nullptr) {
    const uint32_t size = source.view_options->struct_size;
    if (size < offsetof(plainroot_toolkit_lua_view_options_v1, application)) {
      *error = "manifest view options have an invalid size";
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    std::memcpy(&options, source.view_options,
                std::min<size_t>(size, sizeof(options)));
    if (size < offsetof(plainroot_toolkit_lua_view_options_v1, row_edit) + sizeof(options.row_edit))
      options.row_edit = nullptr;
    options.struct_size = sizeof(options);
  }
  options.model_collections = model_collections.empty()
      ? nullptr : model_collections.data();
  options.model_collection_count =
      static_cast<uint32_t>(model_collections.size());
  options.route_definitions = routes.empty() ? nullptr : routes.data();
  options.route_definition_count = static_cast<uint32_t>(routes.size());
  if (options.action == nullptr && options.action_event == nullptr &&
      options.action_event_v2 == nullptr)
    options.action = validation_action;
  if (options.route == nullptr) options.route = validation_route;

  ViewLease candidate;
  std::array<char, 1024> view_error{};
  const auto create_result = plainroot_toolkit_lua_view_create_v1(
      context, staging_parent, source.resolved_path_utf8, &options,
      &candidate.view, view_error.data(), view_error.size());
  if (create_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
    *error = "view resource '" + std::string(resource_id) +
        "' failed validation";
    if (view_error[0] != '\0') {
      *error += ": ";
      *error += view_error.data();
    }
    return create_result;
  }

  const auto result = plainroot::toolkit::lua::validate_manifest_view(
      manifest, resource_id, candidate.view, error);
  if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return result;
  return candidate.reset(view_error.data(), view_error.size());
}

}  // namespace

bool plainroot::toolkit::lua::manifest_route_schema(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::vector<plainroot_toolkit_lua_route_definition_v1> *routes) {
  return route_schema(manifest, routes);
}

plainroot_toolkit_lua_result_v1 plainroot::toolkit::lua::validate_manifest_view(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const plainroot_toolkit_lua_view *view,
    std::string *error) {
  const auto result = validate_navigation(manifest, resource_id, view, error);
  if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return result;
  return validate_forms(manifest, resource_id, view, error);
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_application_manifest_validate_views_v1(
    const plainroot_toolkit_lua_application_manifest *manifest,
    plainroot_ui_context *context,
    const plainroot_toolkit_lua_manifest_view_source_v1 *sources,
    uint32_t source_count, char *error_buffer, size_t error_buffer_size) {
  set_error(error_buffer, error_buffer_size, "");
  if (manifest == nullptr || context == nullptr || sources == nullptr ||
      plainroot_toolkit_lua_application_manifest_get_directory_root_v1(manifest) != nullptr) {
    set_error(error_buffer, error_buffer_size,
              "view validation requires a path-based manifest and resolved sources");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  const uint32_t resource_count =
      plainroot_toolkit_lua_application_manifest_resource_count_v1(manifest);
  if (source_count != resource_count) {
    set_error(error_buffer, error_buffer_size,
              "view sources must cover every manifest resource exactly once");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  uint8_t modal_open = 0;
  if (plainroot_ui_context_has_modal_v1(context, &modal_open) !=
          PLAINROOT_UI_RESULT_OK ||
      modal_open != 0) {
    set_error(error_buffer, error_buffer_size,
              "manifest view validation requires a context without an open modal");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }

  WidgetLease staging_parent{
      plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0.0f,
                                 0.0f)};
  if (staging_parent.widget == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "unable to create the manifest validation container");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }

  try {
    std::vector<std::vector<plainroot_toolkit_lua_model_field_definition_v1>>
        model_fields;
    std::vector<plainroot_toolkit_lua_model_collection_v1> model_collections;
    std::vector<plainroot_toolkit_lua_route_definition_v1> routes;
    if (!model_schema(manifest, &model_fields, &model_collections) ||
        !route_schema(manifest, &routes)) {
      set_error(error_buffer, error_buffer_size,
                "unable to inspect manifest model or route declarations");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    std::unordered_set<std::string> validated_resources;
    validated_resources.reserve(source_count);
    std::string error;
    for (uint32_t index = 0; index < source_count; ++index) {
      const auto &source = sources[index];
      if (source.struct_size < sizeof(source) ||
          source.resource_id_utf8 == nullptr ||
          source.resource_id_length == 0 ||
          source.resource_id_length > 64) {
        set_error(error_buffer, error_buffer_size,
                  "manifest view source has an invalid resource ID");
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
      }
      const std::string_view resource_id(source.resource_id_utf8,
                                         source.resource_id_length);
      if (!validated_resources.emplace(resource_id).second) {
        set_error(error_buffer, error_buffer_size,
                  "manifest view sources duplicate a resource ID");
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
      }
      const auto result = validate_one_view(
          manifest, context, staging_parent.widget, source, model_collections,
          routes, &error);
      if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        set_error(error_buffer, error_buffer_size, error);
        return result;
      }
    }
    if (validated_resources.size() != resource_count) {
      set_error(error_buffer, error_buffer_size,
                "manifest view sources do not cover every resource");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }

    if (staging_parent.reset() != PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to destroy the manifest validation container");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory validating manifest views");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected failure validating manifest views");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
}

#pragma once

#include <plainroot/toolkit_lua/toolkit_lua.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::toolkit::model {
struct ModelCollection;
}

namespace plainroot::toolkit::lua {

void retain_manifest(const plainroot_toolkit_lua_application_manifest *manifest) noexcept;
void release_manifest(const plainroot_toolkit_lua_application_manifest *manifest) noexcept;
bool manifest_route_schema(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::vector<plainroot_toolkit_lua_route_definition_v1> *routes);
bool manifest_models_match(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::span<const model::ModelCollection> models, std::string *error);

plainroot_toolkit_lua_result_v1 create_manifest_view(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const char *path,
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size);

plainroot_toolkit_lua_result_v1 validate_manifest_view(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const plainroot_toolkit_lua_view *view,
    std::string *error);

}  // namespace plainroot::toolkit::lua

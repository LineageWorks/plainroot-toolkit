#include <plainroot/toolkit/shortcut_config.h>

#include <plainroot/config/config.hpp>
#include <plainroot/core/filesystem.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr size_t kMaxBindings = 128;
constexpr size_t kMaxChordBytes = 64;

void describe(char *buffer, size_t size, std::string_view message) {
  if (buffer == nullptr || size == 0) return;
  const auto length = std::min(size - 1, message.size());
  if (length) std::memcpy(buffer, message.data(), length);
  buffer[length] = '\0';
}

} // namespace

plainroot_toolkit_shortcut_config_result_v1
plainroot_toolkit_shortcut_config_reload_v1(
    const char *path, const plainroot_toolkit_shortcut_config_default_v1 *defaults,
    size_t count, plainroot_toolkit_shortcut_config_apply_fn_v1 apply,
    void *user_data, char *diagnostic, size_t diagnostic_size) {
  describe(diagnostic, diagnostic_size, {});
  if (defaults == nullptr || apply == nullptr || count == 0 || count > kMaxBindings)
    return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_ARGUMENT;

  try {
    std::set<std::string_view> keys;
    std::vector<std::string> chords;
    std::vector<plainroot_config_schema_node_v1> members;
    chords.reserve(count);
    members.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      const auto &entry = defaults[i];
      if (entry.struct_size < sizeof(entry) || !entry.config_key || !*entry.config_key ||
          !entry.chord || !*entry.chord || std::strlen(entry.chord) > kMaxChordBytes ||
          !keys.insert(entry.config_key).second)
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_ARGUMENT;
      chords.emplace_back(entry.chord);
      members.push_back({
          sizeof(plainroot_config_schema_node_v1), entry.config_key,
          PLAINROOT_CONFIG_VALUE_STRING,
          PLAINROOT_CONFIG_SCHEMA_HAS_MIN_COUNT | PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT,
          0.0, 0.0, 1, kMaxChordBytes, nullptr, 0, nullptr});
    }

    bool loaded = false;
    if (path != nullptr && *path) {
      plainroot::core::filesystem::Metadata metadata;
      const auto result = plainroot::core::filesystem::stat(path, metadata, true);
      if (result != PLAINROOT_CORE_FS_OK && result != PLAINROOT_CORE_FS_NOT_FOUND)
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_STAT_FAILED;
      loaded = result == PLAINROOT_CORE_FS_OK;
      if (loaded && metadata.kind != PLAINROOT_CORE_FS_ENTRY_REGULAR_FILE)
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_NOT_REGULAR;
    }

    if (loaded) {
      plainroot_config_load_options_v1 options{};
      options.struct_size = sizeof(options);
      options.max_memory_bytes = 2U * 1024U * 1024U;
      options.max_instructions = 100000;
      options.max_source_bytes = 64U * 1024U;
      options.max_include_depth = 4;
      plainroot::config::Document document;
      std::string message;
      if (!plainroot::config::Document::load_lua(path, &document, &message, &options)) {
        describe(diagnostic, diagnostic_size, message);
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_LOAD_FAILED;
      }
      const plainroot_config_schema_node_v1 schema{
          sizeof(schema), nullptr, PLAINROOT_CONFIG_VALUE_OBJECT,
          PLAINROOT_CONFIG_SCHEMA_HAS_MAX_COUNT, 0.0, 0.0, 0, count,
          members.data(), members.size(), nullptr};
      plainroot::config::Diagnostics diagnostics;
      if (!document.validate(schema, &diagnostics)) {
        for (size_t i = 0; i < diagnostics.size(); ++i) {
          const auto [key, reason] = diagnostics.at(i);
          if (!message.empty()) message.push_back('\n');
          message.append(key).append(": ").append(reason);
        }
        describe(diagnostic, diagnostic_size, message);
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_SCHEMA_FAILED;
      }
      const auto root = document.root();
      for (size_t i = 0; i < count; ++i) {
        const auto value = root.get(defaults[i].config_key);
        if (value.valid()) chords[i].assign(value.string());
      }
    }

    std::vector<plainroot_toolkit_shortcut_config_binding_v1> bindings;
    bindings.reserve(count);
    std::set<std::pair<uint32_t, uint32_t>> unique;
    for (const auto &chord : chords) {
      plainroot_toolkit_shortcut_config_binding_v1 binding{
          sizeof(binding), chord.c_str(), 0, 0};
      if (chord.find('\0') != std::string::npos ||
          plainroot_toolkit_shortcut_parse_v1(binding.chord, &binding.key, &binding.modifiers) !=
              PLAINROOT_TOOLKIT_RESULT_OK) {
        describe(diagnostic, diagnostic_size, chord);
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_CHORD;
      }
      if (!unique.emplace(binding.key, binding.modifiers).second) {
        describe(diagnostic, diagnostic_size, chord);
        return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_CONFLICT;
      }
      bindings.push_back(binding);
    }
    return apply(user_data, bindings.data(), bindings.size(), loaded)
        ? PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK : PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_APPLY_FAILED;
  } catch (...) {
    return PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INTERNAL_ERROR;
  }
}

size_t plainroot_toolkit_shortcut_config_default_path_v1(
    const char *app_directory, char *buffer, size_t size) {
  describe(buffer, size, {});
  if (app_directory == nullptr) return 0;
  const std::string_view app(app_directory);
  if (app.empty() || app == "." || app == ".." || app.find('/') != app.npos) return 0;
  try {
    std::string path;
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && xdg[0] == '/')
      path = xdg;
    else if (const char *home = std::getenv("HOME"); home && home[0] == '/')
      path = std::string(home) + "/.config";
    else
      return 0;
    path.append("/plainroot/").append(app).append("/shortcuts.lua");
    const auto required = path.size() + 1;
    if (size >= required) describe(buffer, size, path);
    return required;
  } catch (...) {
    return 0;
  }
}

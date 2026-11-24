#include <plainroot/toolkit_lua/toolkit_lua.h>
#include <plainroot/ui/theme.h>

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

bool check(bool passed, std::string_view message) {
  if (!passed) std::cerr << message << '\n';
  return passed;
}

std::vector<char> font_bytes() {
  const char* configured = std::getenv("PLAINROOT_UI_TEST_FONT");
  const std::array paths{configured ? configured : "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf"};
  for (const auto* path : paths) {
    std::ifstream stream(path, std::ios::binary);
    if (stream) return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
  }
  return {};
}

plainroot_ui_widget* named(const plainroot_ui_widget* root, std::string_view name) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) == PLAINROOT_UI_RESULT_OK &&
      info.name_utf8 && std::string_view(info.name_utf8, info.name_length) == name)
    return const_cast<plainroot_ui_widget*>(root);
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(root, &count) != PLAINROOT_UI_RESULT_OK) return nullptr;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(root, index, &child) == PLAINROOT_UI_RESULT_OK)
      if (auto* found = named(child, name)) return found;
  }
  return nullptr;
}

bool state(const plainroot_ui_widget* widget, uint32_t flag) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK && (info.state & flag) != 0;
}

bool key(plainroot_ui_context* context, uint32_t value) {
  for (const auto type : {PLAINROOT_UI_EVENT_KEY_DOWN, PLAINROOT_UI_EVENT_KEY_UP}) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.key = value;
    if (plainroot_ui_context_handle_event_v1(context, &event) != PLAINROOT_UI_RESULT_OK) return false;
  }
  return true;
}

bool focus(plainroot_ui_widget* widget) {
  return plainroot_ui_widget_accessibility_perform_action_v1(widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
      PLAINROOT_UI_RESULT_OK;
}

bool exercise(const char* view_path, bool rtl) {
  const auto font = font_bytes();
  if (font.empty()) return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.language = rtl ? "ar" : "en";
  context_options.text_direction = rtl ? PLAINROOT_UI_TEXT_RTL : PLAINROOT_UI_TEXT_LTR;
  auto context = std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>(
      plainroot_ui_context_create_v1(&context_options), plainroot_ui_context_destroy);
  if (!context) return false;
  auto* parent = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!parent || plainroot_ui_context_set_root_v1(context.get(), parent) != PLAINROOT_UI_RESULT_OK) return false;

  using Events = std::vector<std::string>;
  Events events;
  const auto definition = [](std::string_view name) {
    return plainroot_toolkit_lua_action_definition_v1{sizeof(plainroot_toolkit_lua_action_definition_v1),
        name.data(), static_cast<uint32_t>(name.size()), nullptr, 0};
  };
  const std::array definitions{definition("route.back"), definition("project.save"), definition("unused"),
      definition("export.cpp"), definition("export.lua"), definition("project.open")};
  plainroot_toolkit_lua_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.user_data = &events;
  options.action_event = [](void* data, const plainroot_toolkit_lua_action_event_v1* event) {
    static_cast<Events*>(data)->emplace_back(event->action_id_utf8, event->action_id_length);
  };
  options.action_definitions = definitions.data();
  options.action_definition_count = definitions.size() - 1;
  plainroot_toolkit_lua_view* view = nullptr;
  std::array<char, 512> error{};
  const auto create = [&] {
    return plainroot_toolkit_lua_view_create_v1(context.get(), parent, view_path, &options, &view, error.data(), error.size());
  };
  if (!check(create() != PLAINROOT_TOOLKIT_LUA_RESULT_OK && view == nullptr &&
        std::string_view(error.data()).contains("project.open"), "reject an unregistered nested command")) return false;
  options.action_definition_count = definitions.size();
  if (!check(create() == PLAINROOT_TOOLKIT_LUA_RESULT_OK, error.data())) return false;

  constexpr auto expanded = PLAINROOT_UI_WIDGET_STATE_EXPANDED;
  constexpr auto focused = PLAINROOT_UI_WIDGET_STATE_FOCUSED;
  const auto find = [&](std::string_view name) { return named(plainroot_toolkit_lua_view_get_root_v1(view), name); };
  const auto send = [&](uint32_t value) { return key(context.get(), value); };
  const auto layout = [&](float w, float h) {
    const plainroot_ui_rect_v1 rect{sizeof(rect), 0, 0, w, h};
    return plainroot_ui_context_layout_v1(context.get(), &rect) == PLAINROOT_UI_RESULT_OK;
  };
  auto* more = find("More actions");
  if (!check(more && find("Workspace") && events.empty(), "mount the app bar without dispatch")) return false;
  for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK, PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(preset, &theme) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_theme_v1(context.get(), &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& [width, height] : {std::pair{390.f, 844.f}, {768.f, 1024.f}, {1366.f, 768.f}}) {
      events.clear();
      if (!check(layout(width, height) && focus(find("Back")) && send(PLAINROOT_UI_KEY_ENTER) &&
            focus(find("Save")) && send(PLAINROOT_UI_KEY_ENTER) &&
            events == Events{"route.back", "project.save"}, "dispatch leading and trailing app bar commands")) return false;
      if (!check(focus(more) && send(PLAINROOT_UI_KEY_ENTER) && state(more, expanded) &&
            send(rtl ? PLAINROOT_UI_KEY_LEFT : PLAINROOT_UI_KEY_RIGHT) && send(PLAINROOT_UI_KEY_ESCAPE) &&
            state(more, expanded) && send(PLAINROOT_UI_KEY_ENTER) && send(PLAINROOT_UI_KEY_DOWN) &&
            send(PLAINROOT_UI_KEY_ENTER) && state(more, focused) && !state(more, expanded) &&
            events == Events{"route.back", "project.save", "export.lua"},
            "activate a submenu and return focus after keyboard dismissal and command dispatch")) return false;
    }
  }
  if (!check(focus(more) && send(PLAINROOT_UI_KEY_ENTER) && state(more, expanded) &&
        plainroot_toolkit_lua_view_reload_v1(view, error.data(), error.size()) == PLAINROOT_TOOLKIT_LUA_RESULT_OK &&
        layout(390, 844) && find("More actions") && !state(find("More actions"), expanded),
        "reload with an open menu and retire the old popup tree")) return false;
  auto* file = find("File");
  const bool passed = check(focus(file) && send(PLAINROOT_UI_KEY_ENTER) && state(file, expanded) &&
      send(PLAINROOT_UI_KEY_ESCAPE) && state(file, focused) &&
      send(PLAINROOT_UI_KEY_ENTER) && send(PLAINROOT_UI_KEY_ENTER) &&
      state(file, focused) && events.back() == "project.open", "use a standalone menu after reload");
  return plainroot_toolkit_lua_view_destroy_v1(view, nullptr, 0) == PLAINROOT_TOOLKIT_LUA_RESULT_OK && passed;
}

}  // namespace

int main(int argc, char** argv) {
  return argc == 2 && exercise(argv[1], false) && exercise(argv[1], true) ? 0 : 1;
}

#include <plainroot/toolkit/toolkit.h>

#include <plainroot/ui/widgets.h>
#include <plainroot/render/render.h>
#include <plainroot/render/text.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

bool require(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

std::vector<char> load_font() {
  std::vector<std::string> paths;
  if (const char* configured = std::getenv("PLAINROOT_UI_TEST_FONT"))
    paths.emplace_back(configured);
  paths.insert(paths.end(), {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  });
  for (const auto& path : paths) {
    std::ifstream input(path, std::ios::binary);
    if (!input) continue;
    std::vector<char> bytes{std::istreambuf_iterator<char>(input),
                            std::istreambuf_iterator<char>()};
    if (!bytes.empty()) return bytes;
  }
  return {};
}

plainroot_ui_widget* child(const plainroot_ui_widget* parent, size_t index) {
  const plainroot_ui_widget* result = nullptr;
  if (plainroot_ui_widget_accessibility_child_at_v1(parent, index, &result) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return const_cast<plainroot_ui_widget*>(result);
}

size_t child_count(const plainroot_ui_widget* parent) {
  size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(parent, &count) !=
      PLAINROOT_UI_RESULT_OK)
    return 0;
  return count;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  if (plainroot_ui_widget_bounds_v1(widget, &result) != PLAINROOT_UI_RESULT_OK)
    result.width = -1.0F;
  return result;
}

bool is_focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) ==
             PLAINROOT_UI_RESULT_OK &&
         (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool title_rendered_as(plainroot_ui_context* context,
                       const std::string& expected) {
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool valid = plainroot_ui_context_emit_v1(context, commands) ==
               PLAINROOT_UI_RESULT_OK;
  bool found = false;
  for (size_t index = 0; valid &&
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
        command.layout == nullptr)
      continue;
    uint32_t length = 0;
    const char* text = plainroot_render_text_layout_utf8(command.layout, &length);
    if (text != nullptr && std::string(text, length) == expected) {
      found = true;
      break;
    }
  }
  plainroot_render_command_list_v2_destroy(commands);
  return valid && found;
}

bool title_is_ellipsized(plainroot_ui_context* context,
                         const std::string& complete_title) {
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool valid = plainroot_ui_context_emit_v1(context, commands) ==
               PLAINROOT_UI_RESULT_OK;
  bool found = false;
  for (size_t index = 0; valid &&
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
        command.layout == nullptr)
      continue;
    uint32_t length = 0;
    const char* text = plainroot_render_text_layout_utf8(command.layout, &length);
    if (text == nullptr) continue;
    const std::string rendered(text, length);
    if (rendered != complete_title && rendered.ends_with("…")) {
      found = true;
      break;
    }
  }
  plainroot_render_command_list_v2_destroy(commands);
  return valid && found;
}

bool app_bar_uses_surface_color(plainroot_ui_context* context,
                               plainroot_ui_widget* app_bar,
                               const plainroot_ui_theme_v3& theme) {
  plainroot_ui_rect_v1 rect{};
  rect.struct_size = sizeof(rect);
  if (plainroot_ui_widget_bounds_v1(app_bar, &rect) != PLAINROOT_UI_RESULT_OK)
    return false;
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool valid = plainroot_ui_context_emit_v1(context, commands) ==
               PLAINROOT_UI_RESULT_OK;
  bool found = false;
  for (size_t index = 0; valid &&
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_RECTANGLE ||
        std::abs(command.base.x - rect.x) > 0.01F ||
        std::abs(command.base.y - rect.y) > 0.01F ||
        std::abs(command.base.width - rect.width) > 0.01F ||
        std::abs(command.base.height - rect.height) > 0.01F)
      continue;
    found = true;
    for (size_t channel = 0; channel < 4; ++channel)
      found = found && std::abs(command.base.color[channel] -
          theme.colors[PLAINROOT_UI_COLOR_SURFACE_V3][channel]) < 0.01F;
    break;
  }
  plainroot_render_command_list_v2_destroy(commands);
  return valid && found;
}

bool has_state(const plainroot_ui_widget* widget, uint32_t state) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) ==
             PLAINROOT_UI_RESULT_OK &&
         (info.state & state) != 0;
}

plainroot_ui_event_v1 event(uint32_t type, float x = 0.0F,
                            float y = 0.0F, uint32_t key = 0) {
  plainroot_ui_event_v1 result{};
  result.struct_size = sizeof(result);
  result.type = type;
  result.x = x;
  result.y = y;
  result.key = key;
  return result;
}

void record_activation(void* user_data, plainroot_ui_widget*) {
  ++*static_cast<uint32_t*>(user_data);
}

struct CallbackState {
  plainroot_toolkit_app_bar* app_bar = nullptr;
  plainroot_toolkit_result_v1 update_result = PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  uint32_t calls = 0;
};

void replace_from_callback(void* user_data, plainroot_ui_widget*) {
  auto& state = *static_cast<CallbackState*>(user_data);
  ++state.calls;
  const char label[] = "Replacement action";
  plainroot_toolkit_app_bar_action_v2 replacement{
      sizeof(plainroot_toolkit_app_bar_action_v2), 20,
      PLAINROOT_UI_ICON_SETTINGS, label, sizeof(label) - 1, 1,
      replace_from_callback, &state};
  state.update_result = plainroot_toolkit_app_bar_set_actions_v2(
      state.app_bar, nullptr, &replacement, 1);
}

struct Fixture {
  std::vector<char> font = load_font();
  plainroot_ui_context* context = nullptr;
  plainroot_toolkit_app_bar* app_bar = nullptr;
  uint32_t activations = 0;

  explicit Fixture(uint32_t direction) {
    if (font.empty()) return;
    plainroot_ui_context_options_v1 ui_options{};
    ui_options.struct_size = sizeof(ui_options);
    ui_options.font_data = font.data();
    ui_options.font_data_size = font.size();
    ui_options.text_direction = direction;
    ui_options.language = direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en";
    context = plainroot_ui_context_create_v1(&ui_options);
    if (context == nullptr) return;

    static const char info_name[] = "Information";
    static const char settings_name[] = "Settings";
    std::array actions{
        plainroot_toolkit_app_bar_action_v1{
            sizeof(plainroot_toolkit_app_bar_action_v1), PLAINROOT_UI_ICON_INFO,
            info_name, sizeof(info_name) - 1, record_activation, &activations},
        plainroot_toolkit_app_bar_action_v1{
            sizeof(plainroot_toolkit_app_bar_action_v1), PLAINROOT_UI_ICON_SETTINGS,
            settings_name, sizeof(settings_name) - 1, record_activation, &activations},
    };
    static const char title[] = "A long application title for truncation";
    plainroot_toolkit_app_bar_options_v1 options{};
    options.struct_size = sizeof(options);
    options.title_utf8 = title;
    options.title_length = sizeof(title) - 1;
    options.actions = actions.data();
    options.action_count = actions.size();
    if (plainroot_toolkit_app_bar_create_v1(context, &options, &app_bar) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      return;
    static const char back_name[] = "Back";
    std::array runtime_actions{
        plainroot_toolkit_app_bar_action_v2{
            sizeof(plainroot_toolkit_app_bar_action_v2), 11,
            PLAINROOT_UI_ICON_INFO, info_name, sizeof(info_name) - 1, 1,
            record_activation, &activations},
        plainroot_toolkit_app_bar_action_v2{
            sizeof(plainroot_toolkit_app_bar_action_v2), 12,
            PLAINROOT_UI_ICON_FOLDER, settings_name, sizeof(settings_name) - 1,
            1, record_activation, &activations},
    };
    plainroot_toolkit_app_bar_action_v2 leading{
        sizeof(plainroot_toolkit_app_bar_action_v2), 10,
        PLAINROOT_UI_ICON_ARROW_BACK, back_name, sizeof(back_name) - 1, 1,
        record_activation, &activations};
    if (plainroot_toolkit_app_bar_set_actions_v2(
            app_bar, &leading, runtime_actions.data(), runtime_actions.size()) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      return;
    app_bar_widget = plainroot_toolkit_app_bar_get_widget_v1(app_bar);
    layout_root = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
    if (layout_root == nullptr ||
        plainroot_ui_widget_add_child_v1(layout_root, app_bar_widget) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_context_set_root_v1(context, layout_root) !=
            PLAINROOT_UI_RESULT_OK)
      return;
  }

  ~Fixture() {
    plainroot_toolkit_app_bar_destroy(app_bar);
    plainroot_ui_context_destroy(context);
  }

  bool valid() const {
    return context != nullptr && app_bar != nullptr && layout_root != nullptr;
  }

  plainroot_ui_widget* app_bar_widget = nullptr;
  plainroot_ui_widget* layout_root = nullptr;
};

bool layout_direction(uint32_t direction) {
  Fixture fixture(direction);
  if (!require(fixture.valid(), "creates app bar fixture")) return false;
  auto* root = plainroot_toolkit_app_bar_get_widget_v1(fixture.app_bar);
  const bool rtl = direction == PLAINROOT_UI_TEXT_RTL;

  for (const float width :
       {1366.0F, 1024.0F, 844.0F, 768.0F, 390.0F, 320.0F}) {
    plainroot_ui_rect_v1 viewport{};
    viewport.struct_size = sizeof(viewport);
    viewport.x = 10.0F;
    viewport.y = 20.0F;
    viewport.width = width;
    viewport.height = 100.0F;
    if (!require(plainroot_ui_context_layout_v1(fixture.context, &viewport) ==
                     PLAINROOT_UI_RESULT_OK,
                 "lays out the app bar at wide and constrained widths"))
      return false;
    auto* row = child(root, 0);
    if (!require(row != nullptr && child_count(row) == 4,
                 "bar row contains leading action, title, and two trailing actions"))
      return false;
    if (!require(plainroot_toolkit_app_bar_get_action_v1(fixture.app_bar, 10) == child(row, 0) &&
                 plainroot_toolkit_app_bar_get_action_v1(fixture.app_bar, 11) == child(row, 2) &&
                 plainroot_toolkit_app_bar_get_action_v1(fixture.app_bar, 12) == child(row, 3) &&
                 plainroot_toolkit_app_bar_get_action_v1(fixture.app_bar, 0) == nullptr &&
                 plainroot_toolkit_app_bar_get_action_v1(fixture.app_bar, 42) == nullptr,
                 "finds the borrowed action widgets by stable ID"))
      return false;
    const auto bar_bounds = bounds(root);
    const auto row_bounds = bounds(row);
    const auto leading = bounds(child(row, 0));
    const auto title = bounds(child(row, 1));
    const auto trailing_first = bounds(child(row, 2));
    const auto trailing_last = bounds(child(row, 3));
    auto* leading_widget = child(row, 0);
    const auto within_viewport = [&](const plainroot_ui_rect_v1& rectangle) {
      return rectangle.x >= viewport.x - 0.5F &&
             rectangle.x + rectangle.width <=
                 viewport.x + viewport.width + 0.5F &&
             rectangle.y >= viewport.y - 0.5F &&
             rectangle.y + rectangle.height <=
                 viewport.y + viewport.height + 0.5F;
    };
    if (!require(bar_bounds.height >= 64.0F && bar_bounds.height <= 64.1F,
                 "small app bar measures to its 64-unit minimum height") ||
        !require(row_bounds.width > 0.0F && title.width > 0.0F,
                 "bar row fills available width and title keeps a visible allocation") ||
        !require(within_viewport(row_bounds) && within_viewport(leading) &&
                     within_viewport(title) &&
                     within_viewport(trailing_first) &&
                     within_viewport(trailing_last),
                 "keeps the title and action slots inside the viewport"))
      return false;
    static const std::string full_title =
        "A long application title for truncation";
    const bool title_ok = width > 400.0F
        ? title_rendered_as(fixture.context, full_title)
        : title_is_ellipsized(fixture.context, full_title);
    if (!require(title_ok, width > 300.0F
                               ? "wide app bar renders the complete title"
                               : "constrained app bar renders an ellipsized title"))
      return false;
    plainroot_ui_accessibility_info_v1 action_info{};
    action_info.struct_size = sizeof(action_info);
    if (!require(plainroot_ui_widget_accessibility_v1(leading_widget,
                                                       &action_info) ==
                     PLAINROOT_UI_RESULT_OK &&
                     action_info.role == PLAINROOT_UI_WIDGET_BUTTON &&
                     std::string(action_info.name_utf8,
                                 action_info.name_length) == "Back",
                 "icon action exposes its localized accessible name and button role"))
      return false;
    if (!rtl) {
      if (!require(leading.x < title.x && title.x < trailing_first.x &&
                       trailing_first.x < trailing_last.x,
                   "LTR places leading action, title, and trailing actions in order"))
        return false;
    } else if (!require(leading.x > title.x && title.x > trailing_first.x &&
                            trailing_first.x > trailing_last.x,
                        "RTL mirrors logical leading and trailing actions")) {
      return false;
    }
  }
  auto* row = child(root, 0);
  auto* leading_widget = child(row, 0);
  auto* trailing_widget = child(row, 2);
  plainroot_ui_event_v1 tab{};
  tab.struct_size = sizeof(tab);
  tab.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  tab.key = PLAINROOT_UI_KEY_TAB;
  if (plainroot_ui_context_handle_event_v1(fixture.context, &tab) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  tab.type = PLAINROOT_UI_EVENT_KEY_UP;
  if (!require(plainroot_ui_context_handle_event_v1(fixture.context, &tab) ==
                   PLAINROOT_UI_RESULT_OK && is_focused(leading_widget),
               rtl ? "Tab focuses logical-leading action in RTL" :
                     "Tab focuses logical-leading action in LTR"))
    return false;
  tab.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  if (plainroot_ui_context_handle_event_v1(fixture.context, &tab) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  tab.type = PLAINROOT_UI_EVENT_KEY_UP;
  if (!require(plainroot_ui_context_handle_event_v1(fixture.context, &tab) ==
                   PLAINROOT_UI_RESULT_OK && is_focused(trailing_widget),
               "next Tab focuses the first logical-trailing action"))
    return false;
  return true;
}

bool update_and_focus() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates focus test fixture")) return false;
  auto* root = plainroot_toolkit_app_bar_get_widget_v1(fixture.app_bar);
  plainroot_ui_rect_v1 viewport{};
  viewport.struct_size = sizeof(viewport);
  viewport.width = 500.0F;
  viewport.height = 100.0F;
  if (plainroot_ui_context_layout_v1(fixture.context, &viewport) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  auto* row = child(root, 0);
  auto* focused = child(row, 2);
  if (!require(plainroot_ui_widget_accessibility_perform_action_v1(
                   focused, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                   PLAINROOT_UI_RESULT_OK,
               "focuses a trailing action"))
    return false;

  static const char leading_name[] = "Go back";
  static const char first_name[] = "Information updated";
  static const char second_name[] = "Settings updated";
  std::array actions{
      plainroot_toolkit_app_bar_action_v2{
          sizeof(plainroot_toolkit_app_bar_action_v2), 11,
          PLAINROOT_UI_ICON_INFO, first_name, sizeof(first_name) - 1, 1,
          replace_from_callback, nullptr},
      plainroot_toolkit_app_bar_action_v2{
          sizeof(plainroot_toolkit_app_bar_action_v2), 12,
          PLAINROOT_UI_ICON_SETTINGS, second_name, sizeof(second_name) - 1, 1,
          replace_from_callback, nullptr},
  };
  plainroot_toolkit_app_bar_action_v2 leading{
      sizeof(plainroot_toolkit_app_bar_action_v2), 10,
      PLAINROOT_UI_ICON_ARROW_BACK, leading_name, sizeof(leading_name) - 1, 1,
      replace_from_callback, nullptr};
  if (!require(plainroot_toolkit_app_bar_set_actions_v2(
                   fixture.app_bar, &leading, actions.data(), actions.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "replaces the action row atomically"))
    return false;
  row = child(root, 0);
  focused = child(row, 2);
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (!require(plainroot_ui_widget_accessibility_v1(focused, &info) ==
                   PLAINROOT_UI_RESULT_OK &&
                   (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0,
               "preserves focus for an enabled action with a matching ID"))
    return false;

  static const char updated_title[] = "Updated destination";
  if (!require(plainroot_toolkit_app_bar_set_title_v1(
                   fixture.app_bar, updated_title,
                   sizeof(updated_title) - 1) == PLAINROOT_TOOLKIT_RESULT_OK,
               "updates the title without rebuilding the action API"))
    return false;
  row = child(root, 0);
  plainroot_ui_accessibility_info_v1 title_info{};
  title_info.struct_size = sizeof(title_info);
  if (!require(plainroot_ui_widget_accessibility_v1(child(row, 1), &title_info) ==
                   PLAINROOT_UI_RESULT_OK &&
                   std::string(title_info.name_utf8, title_info.name_length) ==
                       updated_title,
               "updated title is reflected in the accessible tree"))
    return false;

  actions[0].enabled = 0;
  if (!require(plainroot_toolkit_app_bar_set_actions_v2(
                   fixture.app_bar, &leading, actions.data(), actions.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "disables a focused action by stable ID"))
    return false;
  row = child(root, 0);
  focused = child(row, 2);
  info = {};
  info.struct_size = sizeof(info);
  return require(plainroot_ui_widget_accessibility_v1(focused, &info) ==
                     PLAINROOT_UI_RESULT_OK &&
                     (info.state & PLAINROOT_UI_WIDGET_STATE_DISABLED) != 0 &&
                     (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) == 0,
                 "disabled replacement action is not focused");
}

bool action_interaction_states() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates app-bar interaction fixture"))
    return false;
  plainroot_ui_rect_v1 viewport{};
  viewport.struct_size = sizeof(viewport);
  viewport.width = 500.0F;
  viewport.height = 100.0F;
  if (!require(plainroot_ui_context_layout_v1(fixture.context, &viewport) ==
                   PLAINROOT_UI_RESULT_OK,
               "lays out app-bar interaction fixture"))
    return false;

  auto* row = child(plainroot_toolkit_app_bar_get_widget_v1(fixture.app_bar), 0);
  auto* action = child(row, 2);
  const auto rect = bounds(action);
  const float x = rect.x + rect.width * 0.5F;
  const float y = rect.y + rect.height * 0.5F;
  auto pointer_move = event(PLAINROOT_UI_EVENT_POINTER_MOVE, x, y);
  auto pointer_down = event(PLAINROOT_UI_EVENT_POINTER_DOWN, x, y);
  auto pointer_up = event(PLAINROOT_UI_EVENT_POINTER_UP, x, y);
  if (!require(plainroot_ui_context_handle_event_v1(fixture.context,
                                                   &pointer_move) ==
                   PLAINROOT_UI_RESULT_OK &&
                   has_state(action, PLAINROOT_UI_WIDGET_STATE_HOVERED),
               "app-bar action exposes pointer hover state") ||
      !require(plainroot_ui_context_handle_event_v1(fixture.context,
                                                   &pointer_down) ==
                   PLAINROOT_UI_RESULT_OK &&
                   has_state(action, PLAINROOT_UI_WIDGET_STATE_PRESSED) &&
                   is_focused(action),
               "pointer press focuses and presses the app-bar action") ||
      !require(plainroot_ui_context_handle_event_v1(fixture.context,
                                                   &pointer_up) ==
                   PLAINROOT_UI_RESULT_OK && fixture.activations == 1 &&
                   !has_state(action, PLAINROOT_UI_WIDGET_STATE_PRESSED),
               "pointer release activates once and clears pressed state"))
    return false;

  auto key_down = event(PLAINROOT_UI_EVENT_KEY_DOWN, 0.0F, 0.0F,
                        PLAINROOT_UI_KEY_SPACE);
  auto key_up = event(PLAINROOT_UI_EVENT_KEY_UP, 0.0F, 0.0F,
                      PLAINROOT_UI_KEY_SPACE);
  return require(plainroot_ui_context_handle_event_v1(fixture.context,
                                                       &key_down) ==
                     PLAINROOT_UI_RESULT_OK &&
                     has_state(action, PLAINROOT_UI_WIDGET_STATE_PRESSED),
                 "Space press shows the app-bar action pressed state") &&
         require(plainroot_ui_context_handle_event_v1(fixture.context,
                                                       &key_up) ==
                     PLAINROOT_UI_RESULT_OK && fixture.activations == 2 &&
                     !has_state(action, PLAINROOT_UI_WIDGET_STATE_PRESSED),
                 "Space release activates once and clears pressed state");
}

bool theme_adaptation() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates app-bar theme fixture")) return false;
  auto* app_bar = plainroot_toolkit_app_bar_get_widget_v1(fixture.app_bar);
  plainroot_ui_rect_v1 viewport{};
  viewport.struct_size = sizeof(viewport);
  viewport.width = 800.0F;
  viewport.height = 100.0F;
  for (const auto mode : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK,
                          PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v3 theme{};
    theme.struct_size = sizeof(theme);
    if (!require(plainroot_ui_theme_default_v3(mode, &theme) ==
                     PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_context_set_theme_v3(fixture.context,
                                                       &theme) ==
                     PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_context_layout_v1(fixture.context,
                                                    &viewport) ==
                     PLAINROOT_UI_RESULT_OK &&
                     app_bar_uses_surface_color(fixture.context, app_bar,
                                                theme),
                 "app-bar surface follows each active semantic theme"))
      return false;
  }
  return true;
}

bool reentrant_update() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates reentrancy test fixture")) return false;
  CallbackState state{fixture.app_bar};
  static const char leading_name[] = "Back";
  plainroot_toolkit_app_bar_action_v2 leading{
      sizeof(plainroot_toolkit_app_bar_action_v2), 10,
      PLAINROOT_UI_ICON_ARROW_BACK, leading_name, sizeof(leading_name) - 1, 1,
      replace_from_callback, &state};
  if (!require(plainroot_toolkit_app_bar_set_actions_v2(
                   fixture.app_bar, &leading, nullptr, 0) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "sets callback action"))
    return false;
  auto* root = plainroot_toolkit_app_bar_get_widget_v1(fixture.app_bar);
  auto* row = child(root, 0);
  auto* button = child(row, 0);
  plainroot_ui_rect_v1 viewport{};
  viewport.struct_size = sizeof(viewport);
  viewport.width = 500.0F;
  viewport.height = 100.0F;
  if (plainroot_ui_context_layout_v1(fixture.context, &viewport) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  if (!require(plainroot_ui_widget_accessibility_perform_action_v1(
                   button, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
                   PLAINROOT_UI_RESULT_OK && state.calls == 1 &&
                   state.update_result == PLAINROOT_TOOLKIT_RESULT_OK,
               "callback can replace app-bar actions synchronously"))
    return false;
  row = child(root, 0);
  return require(child_count(row) == 2,
                 "reentrant replacement leaves a valid single-action row");
}

bool desktop_header(uint32_t direction) {
  Fixture fixture(direction);
  if (!require(fixture.valid(), "creates a desktop test context")) return false;
  auto* ui = fixture.context;
  const auto add = [](auto* parent, auto* widget) {
    return plainroot_ui_widget_add_child_v1(parent, widget) == PLAINROOT_UI_RESULT_OK;
  };
  const auto focus = [](auto* widget) {
    return plainroot_ui_widget_accessibility_perform_action_v1(
        widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
  };
  const auto name = [](auto* widget) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(widget, &info) != PLAINROOT_UI_RESULT_OK ||
        info.name_utf8 == nullptr) return std::string{};
    return std::string(info.name_utf8, info.name_length);
  };
  const auto layout = [&](float width, float height) {
    const plainroot_ui_rect_v1 rect{sizeof(rect), 0, 0, width, height};
    return plainroot_ui_context_layout_v1(ui, &rect) == PLAINROOT_UI_RESULT_OK;
  };
  auto* primary = plainroot_ui_box_create_v1(ui, PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  auto* save = plainroot_ui_button_create_v1(ui, "Save", 4, 0, record_activation, &fixture.activations);
  auto* toolbar = plainroot_ui_toolbar_create_v1(ui, "Commands", 8, 0);
  auto* more = plainroot_ui_icon_button_create_v1(ui, PLAINROOT_UI_ICON_MORE, "More", 4, 0,
                                               record_activation, &fixture.activations);
  auto* menu = plainroot_ui_menu_create_v1(ui, more, 0);
  auto* item = plainroot_ui_menu_item_create_v1(ui, "Export", 6, 0, record_activation, &fixture.activations);
  if (!add(primary, save) || !add(toolbar, more) || !add(menu, item) ||
      plainroot_ui_menu_set_owner_v1(menu, toolbar) != PLAINROOT_UI_RESULT_OK)
    return false;
  const std::string title = "A mixed-script workspace אב عربي " + std::string(80, 'W');
  std::string subtitle = "Draft";
  const plainroot_toolkit_app_bar_options_v2 options{
      sizeof(options), {sizeof(options.base), title.data(), static_cast<uint32_t>(title.size()), nullptr, 0},
      "Workbench", 9, subtitle.data(), static_cast<uint32_t>(subtitle.size()), primary, toolbar};
  auto invalid = options;
  invalid.toolbar = fixture.app_bar_widget;
  plainroot_toolkit_app_bar* handle = nullptr;
  if (!require(plainroot_toolkit_app_bar_create_v2(ui, &invalid, &handle) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT && handle == nullptr &&
               plainroot_toolkit_app_bar_create_v2(ui, &options, &handle) == PLAINROOT_TOOLKIT_RESULT_OK,
               "an invalid toolbar leaves the supplied primary controls detached"))
    return false;
  std::unique_ptr<plainroot_toolkit_app_bar, decltype(&plainroot_toolkit_app_bar_destroy)>
      bar(handle, plainroot_toolkit_app_bar_destroy);
  auto* header = plainroot_toolkit_app_bar_get_widget_v1(bar.get());
  auto* title_widget = plainroot_toolkit_app_bar_get_title_widget_v1(bar.get());
  auto* subtitle_widget = plainroot_toolkit_app_bar_get_subtitle_widget_v1(bar.get());
  subtitle.front() = 'X';
  if (!require(add(fixture.layout_root, header) && name(title_widget) == title &&
                   name(subtitle_widget) == "Draft",
               "the title has its full accessible name and secondary text is copied"))
    return false;
  for (const auto mode : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK,
                          PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(mode, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    theme.base.base.base.base.font_size = 24;
    if (plainroot_ui_context_set_theme_v5(ui, &theme) != PLAINROOT_UI_RESULT_OK) return false;
    for (const auto& size : std::array{std::array{390.0F, 844.0F},
                                      std::array{768.0F, 1024.0F},
                                      std::array{1366.0F, 768.0F}}) {
      if (!require(layout(size[0], size[1]), "desktop header lays out at the reference size")) return false;
      const auto title_rect = bounds(title_widget);
      const auto command_rect = bounds(more);
      const auto save_rect = bounds(save);
      const auto header_rect = bounds(header);
      const bool stacked = size[0] < 800;
      const bool rtl = direction == PLAINROOT_UI_TEXT_RTL;
      if (!require(stacked ? command_rect.y >= save_rect.y + save_rect.height
                           : command_rect.y < save_rect.y + save_rect.height &&
                                 (rtl ? command_rect.x < save_rect.x : command_rect.x > save_rect.x),
                   "the toolbar stacks at small widths and mirrors the inline position in RTL") ||
          !require(title_rect.width > 0 && save_rect.width > 0 && command_rect.width > 0 &&
                       command_rect.y + command_rect.height <= header_rect.y + header_rect.height,
                   "the header keeps the title and both command groups inside its surface"))
        return false;
    }
  }
  if (!require(plainroot_ui_widget_set_minimum_size_v1(toolbar, 1050, 0) == PLAINROOT_UI_RESULT_OK &&
                   layout(1100, 768) && bounds(more).y >= bounds(save).y + bounds(save).height &&
                   plainroot_ui_widget_set_minimum_size_v1(toolbar, 0, 0) == PLAINROOT_UI_RESULT_OK &&
                   layout(1100, 768) && focus(more) &&
                   plainroot_ui_menu_set_open_v1(menu, 1) == PLAINROOT_UI_RESULT_OK && layout(390, 844),
               "wide content can stack and a mounted menu survives the layout change"))
    return false;
  const auto popup = bounds(item);
  const auto anchor = bounds(more);
  const auto escape = event(PLAINROOT_UI_EVENT_KEY_DOWN, 0, 0, PLAINROOT_UI_KEY_ESCAPE);
  if (!require(popup.x >= 0 && popup.x + popup.width <= 390 && popup.y >= anchor.y + anchor.height &&
                   plainroot_ui_context_handle_event_v1(ui, &escape) == PLAINROOT_UI_RESULT_OK && is_focused(more),
               "the menu is anchored to the relocated toolbar button and restores focus"))
    return false;
  const plainroot_toolkit_app_bar_action_v2 generated{
      sizeof(generated), 30, PLAINROOT_UI_ICON_INFO, "Information", 11, 1,
      record_activation, &fixture.activations};
  if (!require(plainroot_toolkit_app_bar_set_actions_v2(bar.get(), nullptr, &generated, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_OK && layout(768, 1024) && is_focused(more),
               "generated action updates retain toolbar controls and focus"))
    return false;
  auto* generated_widget = plainroot_toolkit_app_bar_get_action_v1(bar.get(), 30);
  if (!require(plainroot_toolkit_app_bar_set_subtitle_v1(bar.get(), "Saved", 5) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   name(plainroot_toolkit_app_bar_get_subtitle_widget_v1(bar.get())) == "Saved" &&
                   plainroot_toolkit_app_bar_get_action_v1(bar.get(), 30) == generated_widget && is_focused(more),
               "status updates retain action anchors and the current focus"))
    return false;
  return require(plainroot_toolkit_app_bar_set_toolbar_v1(bar.get(), fixture.app_bar_widget) ==
                     PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT && layout(390, 844) && bounds(more).width > 0 &&
                     plainroot_toolkit_app_bar_set_toolbar_v1(bar.get(), nullptr) == PLAINROOT_TOOLKIT_RESULT_OK &&
                     add(fixture.layout_root, toolbar),
                 "a rejected replacement leaves the toolbar mounted and removal returns a live subtree");
}

}  // namespace

int main() {
  if (load_font().empty()) {
    std::cerr << "No test font found. Set PLAINROOT_UI_TEST_FONT to a TTF/OTF file.\n";
    return 77;
  }
  if (!layout_direction(PLAINROOT_UI_TEXT_LTR) ||
      !layout_direction(PLAINROOT_UI_TEXT_RTL) || !update_and_focus() ||
      !action_interaction_states() || !theme_adaptation() ||
      !reentrant_update() || !desktop_header(PLAINROOT_UI_TEXT_LTR) ||
      !desktop_header(PLAINROOT_UI_TEXT_RTL))
    return 1;
  std::cout << "Toolkit app bar tests passed\n";
  return 0;
}

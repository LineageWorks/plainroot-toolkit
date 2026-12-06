#include "navigation_host_internal.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/widgets.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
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
  if (parent == nullptr ||
      plainroot_ui_widget_accessibility_child_at_v1(parent, index, &result) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return const_cast<plainroot_ui_widget*>(result);
}

size_t child_count(const plainroot_ui_widget* parent) {
  size_t count = 0;
  if (parent == nullptr ||
      plainroot_ui_widget_accessibility_child_count_v1(parent, &count) !=
          PLAINROOT_UI_RESULT_OK)
    return 0;
  return count;
}

bool has_accessible_name(const plainroot_ui_widget* root,
                         const std::string& expected) {
  if (root == nullptr) return false;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      info.name_utf8 != nullptr &&
      std::string(info.name_utf8, info.name_length) == expected)
    return true;
  for (size_t index = 0; index < child_count(root); ++index)
    if (has_accessible_name(child(root, index), expected)) return true;
  return false;
}

plainroot_ui_widget* find_accessible_name(plainroot_ui_widget* root,
                                          const std::string& expected) {
  if (root == nullptr) return nullptr;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(root, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      info.name_utf8 != nullptr &&
      std::string(info.name_utf8, info.name_length) == expected)
    return root;
  for (size_t index = 0; index < child_count(root); ++index)
    if (auto* found = find_accessible_name(child(root, index), expected))
      return found;
  return nullptr;
}

bool is_focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return widget != nullptr &&
         plainroot_ui_widget_accessibility_v1(widget, &info) ==
             PLAINROOT_UI_RESULT_OK &&
         (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

plainroot_ui_rect_v1 bounds(const plainroot_ui_widget* widget) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  if (widget == nullptr ||
      plainroot_ui_widget_bounds_v1(widget, &result) != PLAINROOT_UI_RESULT_OK)
    result.width = -1.0F;
  return result;
}

plainroot_ui_event_v1 key_event(uint32_t type, uint32_t key) {
  plainroot_ui_event_v1 result{};
  result.struct_size = sizeof(result);
  result.type = type;
  result.key = key;
  return result;
}

bool dispatch_key(plainroot_ui_context* context, uint32_t key) {
  auto down = key_event(PLAINROOT_UI_EVENT_KEY_DOWN, key);
  auto up = key_event(PLAINROOT_UI_EVENT_KEY_UP, key);
  const auto down_result = plainroot_ui_context_handle_event_v1(context, &down);
  const auto up_result = plainroot_ui_context_handle_event_v1(context, &up);
  if (down_result != PLAINROOT_UI_RESULT_OK || up_result != PLAINROOT_UI_RESULT_OK)
    std::cerr << "key dispatch result down=" << down_result
              << " up=" << up_result << '\n';
  return down_result == PLAINROOT_UI_RESULT_OK &&
         up_result == PLAINROOT_UI_RESULT_OK;
}

bool transition_inline_layers(plainroot_ui_context* context,
                              std::array<float, 2>* offsets,
                              std::array<float, 2>* opacities) {
  if (context == nullptr || offsets == nullptr || opacities == nullptr)
    return false;
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool valid = plainroot_ui_context_emit_v1(context, commands) ==
               PLAINROOT_UI_RESULT_OK;
  size_t found = 0;
  for (size_t index = 0; valid &&
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (plainroot_render_command_list_v2_get(commands, index, &command) != 1) {
      valid = false;
      break;
    }
    if (command.base.type != PLAINROOT_RENDER_COMMAND_PUSH_LAYER ||
        command.base.x == 0.0F || command.base.y != 0.0F)
      continue;
    if (found < offsets->size()) {
      (*offsets)[found] = command.base.x;
      (*opacities)[found] = command.base.color[3];
    }
    ++found;
  }
  plainroot_render_command_list_v2_destroy(commands);
  return valid && found == offsets->size();
}

bool count_translated_transition_layers(plainroot_ui_context* context,
                                        size_t* count) {
  if (context == nullptr || count == nullptr) return false;
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool valid = plainroot_ui_context_emit_v1(context, commands) ==
               PLAINROOT_UI_RESULT_OK;
  *count = 0;
  for (size_t index = 0; valid &&
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (plainroot_render_command_list_v2_get(commands, index, &command) != 1) {
      valid = false;
      break;
    }
    const auto& base = command.base;
    if (base.type == PLAINROOT_RENDER_COMMAND_PUSH_LAYER &&
        (base.x != 0.0F || base.y != 0.0F))
      ++*count;
  }
  plainroot_render_command_list_v2_destroy(commands);
  return valid;
}

bool modal_scrim_alpha(plainroot_ui_context* context, float width, float height,
                       float* opacity) {
  if (context == nullptr || opacity == nullptr) return false;
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  bool found = false;
  if (plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK) {
    for (size_t index = 0;
         index < plainroot_render_command_list_v2_count(commands); ++index) {
      plainroot_render_command_v2 command{};
      command.struct_size = sizeof(command);
      if (plainroot_render_command_list_v2_get(commands, index, &command) != 1)
        break;
      const auto& base = command.base;
      if (base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE &&
          base.x == 0.0F && base.y == 0.0F && base.width == width &&
          base.height == height && base.color[0] == 0.0F &&
          base.color[1] == 0.0F && base.color[2] == 0.0F) {
        *opacity = base.color[3];
        found = true;
        break;
      }
    }
  }
  plainroot_render_command_list_v2_destroy(commands);
  return found;
}

void unused_action(void*, plainroot_ui_widget*) {}

void count_menu_action(void* user_data, plainroot_ui_widget*) {
  if (user_data != nullptr)
    ++*static_cast<uint32_t*>(user_data);
}

struct Fixture {
  std::vector<char> font = load_font();
  plainroot_ui_context* context = nullptr;
  plainroot_toolkit_navigation_host* host = nullptr;
  plainroot_ui_widget* first_page = nullptr;
  plainroot_ui_widget* second_page = nullptr;
  plainroot_ui_widget* first_checkbox = nullptr;
  plainroot_ui_widget* second_checkbox = nullptr;
  plainroot_toolkit_application application;
  plainroot_toolkit_window window;

  explicit Fixture(uint32_t direction, float motion_scale = 0.0F,
                   uint32_t reduced_motion = 0U) {
    if (font.empty()) return;
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(PLAINROOT_UI_THEME_DARK, &theme) !=
        PLAINROOT_UI_RESULT_OK)
      return;
    theme.motion_scale = motion_scale;
    theme.reduced_motion = reduced_motion;

    plainroot_ui_context_options_v1 ui_options{};
    ui_options.struct_size = sizeof(ui_options);
    ui_options.theme = &theme;
    ui_options.font_data = font.data();
    ui_options.font_data_size = font.size();
    ui_options.text_direction = direction;
    ui_options.language = direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en";
    context = plainroot_ui_context_create_v1(&ui_options);
    if (context == nullptr) return;

    static constexpr char application_title[] = "Navigation test";
    plainroot_toolkit_navigation_host_options_v1 host_options{};
    host_options.struct_size = sizeof(host_options);
    host_options.application_title_utf8 = application_title;
    host_options.application_title_length = sizeof(application_title) - 1;
    if (plainroot_toolkit_navigation_host_create_v1(context, &host_options,
                                                    &host) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      return;

    static constexpr char open_label[] = "Open navigation";
    static constexpr char close_label[] = "Close navigation";
    plainroot_toolkit_navigation_adaptive_options_v1 adaptive_options{};
    adaptive_options.struct_size = sizeof(adaptive_options);
    adaptive_options.open_navigation_utf8 = open_label;
    adaptive_options.open_navigation_length = sizeof(open_label) - 1;
    adaptive_options.close_navigation_utf8 = close_label;
    adaptive_options.close_navigation_length = sizeof(close_label) - 1;
    if (plainroot_toolkit_navigation_host_set_adaptive_v1(
            host, &adaptive_options) != PLAINROOT_TOOLKIT_RESULT_OK)
      return;

    static constexpr char home_label[] = "Home";
    static constexpr char settings_label[] = "Settings";
    first_page = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
    second_page = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
    first_checkbox = plainroot_ui_checkbox_create_v1(
        context, "Remember home state", 19, 0, 0.0F, nullptr, nullptr);
    second_checkbox = plainroot_ui_checkbox_create_v1(
        context, "Remember settings state", 23, 0, 0.0F, nullptr, nullptr);
    if (first_page == nullptr || second_page == nullptr ||
        first_checkbox == nullptr || second_checkbox == nullptr ||
        plainroot_ui_widget_add_child_v1(first_page, first_checkbox) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_add_child_v1(second_page, second_checkbox) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_toolkit_navigation_host_add_destination_v2(
            host, 10, home_label, sizeof(home_label) - 1,
            PLAINROOT_UI_ICON_HOME, first_page) != PLAINROOT_TOOLKIT_RESULT_OK ||
        plainroot_toolkit_navigation_host_add_destination_v2(
            host, 20, settings_label, sizeof(settings_label) - 1,
            PLAINROOT_UI_ICON_SETTINGS, second_page) !=
            PLAINROOT_TOOLKIT_RESULT_OK ||
        plainroot_ui_context_set_root_v1(
            context, plainroot_toolkit_navigation_host_get_widget_v1(host)) !=
            PLAINROOT_UI_RESULT_OK)
      return;

    application.owner_thread = std::this_thread::get_id();
    window.application = &application;
    window.ui_context = context;
    window.width = 1000;
    window.height = 800;
    // An unconfigured window exercises host resize and modal state without
    // requiring a Wayland connection or renderer.
    if (plainroot_toolkit_navigation_host_attach_window_v1(host, &window) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      return;
  }

  ~Fixture() {
    plainroot_toolkit_navigation_host_destroy(host);
    plainroot_ui_context_destroy(context);
  }

  bool valid() const {
    return context != nullptr && host != nullptr && first_page != nullptr &&
           second_page != nullptr && first_checkbox != nullptr &&
           second_checkbox != nullptr && window.navigation_host == host;
  }

  bool layout(float width, float height) {
    plainroot_ui_rect_v1 viewport{};
    viewport.struct_size = sizeof(viewport);
    viewport.width = width;
    viewport.height = height;
    return plainroot_ui_context_layout_v1(context, &viewport) ==
           PLAINROOT_UI_RESULT_OK;
  }
};

bool modal_takeover_cancels_gestures() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!fixture.valid()) return false;
  auto *sheet = plainroot_ui_box_create_v1(fixture.context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  if (!sheet) return false;
  struct Observer {
    std::vector<plainroot_toolkit_pointer_gesture_v1> events;
    plainroot_ui_widget *sheet{};
    plainroot_toolkit_result_v1 opened = PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  } seen;
  seen.sheet = sheet;
  const auto observe = [](void *data, plainroot_toolkit_window *window,
                          const plainroot_toolkit_pointer_gesture_v1 *gesture) {
    auto &seen = *static_cast<Observer *>(data);
    seen.events.push_back(*gesture);
    if (gesture->phase == PLAINROOT_TOOLKIT_GESTURE_UPDATE && seen.sheet) {
      plainroot_toolkit_sheet_options_v1 options{};
      options.struct_size = sizeof(options);
      options.height = 140;
      auto *sheet = seen.sheet;
      seen.sheet = nullptr;
      seen.opened = plainroot_toolkit_window_show_bottom_sheet_v1(window, sheet, &options);
    } else if (gesture->phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL) {
      // A cancellation handler can end the same interaction during teardown.
      plainroot::toolkit::cancel_pointer_gesture(window);
    }
  };
  if (plainroot_toolkit_window_set_pointer_gesture_callback_v1(&fixture.window, observe, &seen) !=
      PLAINROOT_TOOLKIT_RESULT_OK) return false;

  plainroot_wayland_event_v1 e{};
  e.type = PLAINROOT_WAYLAND_EVENT_POINTER_PINCH;
  e.gesture_fingers = 3;
  e.scale = 1;
  auto dispatch = [&](uint32_t phase) {
    e.gesture_phase = phase;
    plainroot::toolkit::dispatch_pointer_gesture(&fixture.window, e);
  };
  dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN);
  e.time_milliseconds = 109;
  e.scale = 1.5f;
  e.delta_x = -2.5f;
  e.gesture_rotation_degrees = 8;
  dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE);
  if (!require(seen.opened == PLAINROOT_TOOLKIT_RESULT_OK && seen.events.size() == 3,
               "showing a sheet inside an update immediately cancels the gesture")) return false;
  const auto cancelled = seen.events.back();
  if (!require(cancelled.phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL &&
               cancelled.kind == PLAINROOT_TOOLKIT_GESTURE_PINCH && cancelled.fingers == 3 &&
               cancelled.time_milliseconds == 109 && cancelled.scale == 1.5f &&
               cancelled.delta_x == 0 && cancelled.delta_y == 0 && cancelled.rotation_degrees == 0,
               "cancellation retains pinch identity and progress with zero incremental motion")) return false;
  dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE);
  dispatch(PLAINROOT_WAYLAND_GESTURE_END);
  dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN);
  if (plainroot_toolkit_window_dismiss_sheet_v1(&fixture.window) != PLAINROOT_TOOLKIT_RESULT_OK) return false;
  dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE);
  dispatch(PLAINROOT_WAYLAND_GESTURE_END);
  if (!require(seen.events.size() == 3, "gestures that began under the sheet stay suppressed after dismissal"))
    return false;

  dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN);
  plainroot_ui_modal_options_v1 modal{};
  modal.struct_size = sizeof(modal);
  if (plainroot_ui_context_show_modal_v1(fixture.context, sheet, &modal, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK)
    return false;
  dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE);
  if (!require(seen.events.size() == 5 && seen.events.back().phase == PLAINROOT_TOOLKIT_GESTURE_CANCEL,
               "direct UI modals cancel on the next protocol event")) return false;
  if (plainroot_ui_context_dismiss_modal_immediately_v1(fixture.context) != PLAINROOT_UI_RESULT_OK)
    return false;
  dispatch(PLAINROOT_WAYLAND_GESTURE_END);
  e.type = PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE;
  dispatch(PLAINROOT_WAYLAND_GESTURE_BEGIN);
  dispatch(PLAINROOT_WAYLAND_GESTURE_UPDATE);
  dispatch(PLAINROOT_WAYLAND_GESTURE_END);
  return require(seen.events.size() == 8 && seen.events.back().phase == PLAINROOT_TOOLKIT_GESTURE_END &&
                 seen.events.back().kind == PLAINROOT_TOOLKIT_GESTURE_SWIPE,
                 "the same observer receives a full new sequence after modal dismissal");
}

bool adaptive_breakpoints() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates and attaches an adaptive navigation host"))
    return false;
  for (uint32_t id = 30; id <= 60; id += 10) {
    auto* page = plainroot_ui_box_create_v1(
        fixture.context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
    if (!require(plainroot_toolkit_navigation_host_add_destination_v1(
                     fixture.host, id, "Page", 4, page) ==
                     PLAINROOT_TOOLKIT_RESULT_OK,
                 "adds a destination beyond the default viewport height"))
      return false;
  }
  struct Case {
    uint32_t width;
    uint32_t presentation;
    const char* description;
  };
  const std::array cases{
      Case{599, PLAINROOT_TOOLKIT_NAVIGATION_MODAL,
           "599 units selects modal navigation"},
      Case{600, PLAINROOT_TOOLKIT_NAVIGATION_RAIL,
           "600 units selects the labeled rail"},
      Case{839, PLAINROOT_TOOLKIT_NAVIGATION_RAIL,
           "839 units keeps the labeled rail"},
      Case{840, PLAINROOT_TOOLKIT_NAVIGATION_DRAWER,
           "840 units selects the persistent drawer"},
  };
  for (const auto& test : cases) {
    plainroot::toolkit::navigation_host_on_resize(fixture.host, test.width);
    if (!require(plainroot_toolkit_navigation_host_get_presentation_v1(
                     fixture.host) == test.presentation,
                 test.description))
      return false;
    if (test.presentation == PLAINROOT_TOOLKIT_NAVIGATION_MODAL) continue;
    if (!require(fixture.layout(static_cast<float>(test.width), 640.0F),
                 "lays out persistent navigation"))
      return false;
    const auto viewport = bounds(fixture.host->drawer_viewport);
    const auto last = bounds(fixture.host->destinations.back().widget);
    if (!require(last.height > 0.0F &&
                     last.y + last.height <= viewport.y + viewport.height,
                 "persistent navigation fits six destinations when tall enough"))
      return false;
  }
  return true;
}

bool destination_scroll_positions_are_independent() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(),
               "creates a navigation host for scroll-state tests"))
    return false;

  static constexpr char row[] = "Scrollable destination row";
  for (uint32_t index = 0; index < 80; ++index) {
    auto* first_row = plainroot_ui_label_create_v1(
        fixture.context, row, sizeof(row) - 1,
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
    auto* second_row = plainroot_ui_label_create_v1(
        fixture.context, row, sizeof(row) - 1,
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
    if (!require(first_row != nullptr && second_row != nullptr &&
                     plainroot_ui_widget_add_child_v1(fixture.first_page,
                                                      first_row) ==
                         PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_widget_add_child_v1(fixture.second_page,
                                                      second_row) ==
                         PLAINROOT_UI_RESULT_OK,
                 "adds overflowing content to both destinations"))
      return false;
  }

  auto* first_scroll = fixture.host->destinations[0].page_scroll;
  auto* second_scroll = fixture.host->destinations[1].page_scroll;
  if (!require(first_scroll != nullptr && second_scroll != nullptr,
               "each destination owns a separate scroll viewport") ||
      !require(fixture.layout(390.0F, 844.0F),
               "lays out overflowing destination pages"))
    return false;

  float first_y = 0.0F;
  float second_y = 0.0F;
  float ignored_x = 0.0F;
  if (!require(plainroot_ui_scroll_area_set_offset_v1(first_scroll, 0.0F,
                                                      220.0F) ==
                   PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_scroll_area_get_offset_v1(
                       first_scroll, &ignored_x, &first_y) ==
                       PLAINROOT_UI_RESULT_OK &&
                   first_y > 100.0F,
               "scrolls the first destination independently"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_set_active_v1(
                   fixture.host, 20) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   fixture.layout(390.0F, 844.0F),
               "switches to the second destination"))
    return false;
  if (!require(plainroot_ui_scroll_area_get_offset_v1(
                   second_scroll, &ignored_x, &second_y) ==
                   PLAINROOT_UI_RESULT_OK && second_y == 0.0F,
               "a newly visited destination starts at its own top position"))
    return false;

  if (!require(plainroot_ui_scroll_area_set_offset_v1(second_scroll, 0.0F,
                                                      140.0F) ==
                   PLAINROOT_UI_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_active_v1(
                       fixture.host, 10) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   fixture.layout(390.0F, 844.0F),
               "returns to the first destination after scrolling the second"))
    return false;
  if (!require(plainroot_ui_scroll_area_get_offset_v1(
                   first_scroll, &ignored_x, &first_y) ==
                   PLAINROOT_UI_RESULT_OK && first_y > 100.0F,
               "return navigation preserves the first destination position"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_set_active_v1(
                   fixture.host, 20) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   fixture.layout(390.0F, 844.0F) &&
                   plainroot_ui_scroll_area_get_offset_v1(
                       second_scroll, &ignored_x, &second_y) ==
                       PLAINROOT_UI_RESULT_OK &&
                   second_y > 50.0F,
               "each destination restores its own previous scroll position"))
    return false;
  return true;
}

bool explicit_navigation_intent() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR, 1.0F);
  if (!require(fixture.valid(), "creates a navigation host for motion tests"))
    return false;
  if (!require(plainroot_toolkit_navigation_host_navigate_v2(
                   fixture.host, 20,
                   PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD, nullptr) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 20,
               "forward intent selects its destination"))
    return false;
  uint32_t redraw = 0;
  uint32_t active = 0;
  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.1F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && redraw == 1U && active == 1U,
               "forward intent uses the shared-axis transition when no host preset is configured"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_navigate_v2(
                   fixture.host, 10,
                   PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD, nullptr) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 10,
               "backward intent selects its destination during an active transition"))
    return false;
  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.5F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && redraw == 1U && active == 0U,
               "the latest navigation request settles on the UI timeline"))
    return false;

  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 1.0F / 60.0F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && redraw == 0U && active == 0U,
               "a settled navigation transition does not request idle redraws"))
    return false;

  for (uint32_t index = 0; index < 32U; ++index) {
    const uint32_t destination = index % 2U == 0U ? 20U : 10U;
    const uint32_t intent = destination == 20U
        ? PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD
        : PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD;
    if (!require(plainroot_toolkit_navigation_host_navigate_v2(
                     fixture.host, destination, intent, nullptr) ==
                     PLAINROOT_TOOLKIT_RESULT_OK &&
                     plainroot_toolkit_navigation_host_get_active_v1(
                         fixture.host) == destination,
                 "rapid repeated navigation keeps the latest destination active"))
      return false;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.01F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK && active == 1U,
                 "rapid navigation keeps one transition on the shared timeline"))
      return false;
  }
  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.5F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && active == 0U,
               "the last rapid navigation request settles"))
    return false;
  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 1.0F / 60.0F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && redraw == 0U && active == 0U,
               "rapid navigation also reaches an idle redraw state"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_navigate_v2(
                   fixture.host, 20, 99, nullptr) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 10,
               "invalid navigation intent leaves the active destination unchanged"))
    return false;

  plainroot_ui_transition_options_v1 truncated_transition{};
  truncated_transition.struct_size = sizeof(truncated_transition) - 1U;
  return require(plainroot_toolkit_navigation_host_navigate_v2(
                     fixture.host, 20,
                     PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD,
                     &truncated_transition) ==
                     PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                     plainroot_toolkit_navigation_host_get_active_v1(
                         fixture.host) == 10,
                 "truncated per-request transitions are rejected without changing the active destination");
}

bool navigation_respects_reduced_motion() {
  struct PolicyCase {
    float motion_scale;
    uint32_t reduced_motion;
    const char* description;
  };
  const std::array cases{
      PolicyCase{1.0F, 1U, "reduced motion"},
      PolicyCase{0.0F, 0U, "zero motion scale"},
  };
  const plainroot_ui_transition_options_v1 shared_axis{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_SHARED_AXIS,
      PLAINROOT_UI_TRANSITION_AXIS_INLINE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      0.30F};
  for (const auto& test : cases) {
    Fixture fixture(PLAINROOT_UI_TEXT_LTR, test.motion_scale,
                    test.reduced_motion);
    if (!require(fixture.valid(), "creates a navigation host for motion policy tests") ||
        !require(fixture.layout(1000.0F, 800.0F),
                 "lays out pages before a motion policy navigation") ||
        !require(plainroot_toolkit_navigation_host_navigate_v2(
                     fixture.host, 20,
                     PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD,
                     &shared_axis) == PLAINROOT_TOOLKIT_RESULT_OK &&
                     plainroot_toolkit_navigation_host_get_active_v1(
                         fixture.host) == 20 &&
                     fixture.layout(1000.0F, 800.0F),
                 "motion policy navigation reaches its destination"))
      return false;

    uint32_t redraw = 99U;
    uint32_t active = 99U;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.05F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK && redraw == 0U && active == 0U,
                 test.description))
      return false;
    size_t transition_layers = 99U;
    if (!require(count_translated_transition_layers(fixture.context,
                                                     &transition_layers) &&
                     transition_layers == 0U,
                 "motion policy settles navigation without spatial page layers"))
      return false;
  }
  return true;
}

bool navigation_direction_mirrors_in_rtl() {
  struct Case {
    uint32_t text_direction;
    uint32_t intent;
    bool outgoing_positive;
    const char* description;
  };
  const std::array cases{
      Case{PLAINROOT_UI_TEXT_LTR,
           PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD, false,
           "forward navigation enters from inline end in LTR"},
      Case{PLAINROOT_UI_TEXT_LTR,
           PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD, true,
           "backward navigation enters from inline start in LTR"},
      Case{PLAINROOT_UI_TEXT_RTL,
           PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD, true,
           "forward navigation mirrors to inline end in RTL"},
      Case{PLAINROOT_UI_TEXT_RTL,
           PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD, false,
           "backward navigation mirrors to inline start in RTL"},
  };
  struct Viewport {
    float width;
    float height;
  };
  const std::array viewports{
      Viewport{390.0F, 844.0F},
      Viewport{768.0F, 1024.0F},
      Viewport{1366.0F, 768.0F},
  };
  const plainroot_ui_transition_options_v1 shared_axis{
      sizeof(plainroot_ui_transition_options_v1),
      PLAINROOT_UI_TRANSITION_SHARED_AXIS,
      PLAINROOT_UI_TRANSITION_AXIS_INLINE,
      PLAINROOT_UI_TRANSITION_FORWARD,
      1U,
      PLAINROOT_UI_TRANSITION_EASING_STANDARD,
      0.30F};
  for (const auto& test : cases) {
    for (const auto& viewport : viewports) {
      Fixture fixture(test.text_direction, 1.0F);
      if (!require(fixture.valid(), "creates a directional navigation fixture"))
        return false;
      plainroot::toolkit::navigation_host_on_resize(
          fixture.host, static_cast<uint32_t>(viewport.width));
      if (!require(fixture.layout(viewport.width, viewport.height),
                   "lays out pages before directional navigation") ||
          !require(plainroot_toolkit_navigation_host_navigate_v2(
                       fixture.host, 20, test.intent, &shared_axis) ==
                       PLAINROOT_TOOLKIT_RESULT_OK,
                   "starts an explicit shared-axis destination transition"))
        return false;
      uint32_t redraw = 0;
      uint32_t active = 0;
      if (!require(plainroot_ui_context_advance_animations_v1(
                       fixture.context, 0.05F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && active == 1U &&
                       fixture.layout(viewport.width, viewport.height),
                   "advances a shared-axis destination transition"))
        return false;
      std::array<float, 2> offsets{};
      std::array<float, 2> opacities{};
      if (!require(transition_inline_layers(fixture.context, &offsets,
                                            &opacities),
                   "emits outgoing and incoming inline layer offsets"))
        return false;
      const bool outgoing_positive = offsets[0] > 0.0F;
      const bool incoming_opposite = offsets[1] < 0.0F;
      if (!require(outgoing_positive == test.outgoing_positive &&
                       incoming_opposite == test.outgoing_positive,
                   test.description))
        return false;
      if (!require(opacities[0] > 0.0F && opacities[0] < 1.0F &&
                       opacities[1] > 0.0F && opacities[1] < 1.0F &&
                       std::abs(opacities[0] + opacities[1] - 1.0F) < 0.001F,
                   "shared-axis navigation keeps both pages visible during the transition"))
        return false;
    }
  }
  return true;
}

bool resize_during_page_transition() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR, 1.0F);
  if (!require(fixture.valid(), "creates a host for resize transition coverage") ||
      !require(fixture.layout(1000.0F, 800.0F),
               "lays out the wide destination before navigation") ||
      !require(plainroot_toolkit_navigation_host_navigate_v2(
                   fixture.host, 20,
                   PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD, nullptr) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "starts a page transition before resizing"))
    return false;

  uint32_t redraw = 0;
  uint32_t active = 0;
  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.05F, &redraw, &active) ==
                   PLAINROOT_UI_RESULT_OK && active == 1U,
               "advances the page transition before resizing") ||
      !require(fixture.layout(1000.0F, 800.0F),
               "lays out the in-flight transition"))
    return false;

  plainroot::toolkit::navigation_host_on_resize(fixture.host, 599U);
  if (!require(plainroot_toolkit_navigation_host_get_presentation_v1(
                   fixture.host) == PLAINROOT_TOOLKIT_NAVIGATION_MODAL &&
                   fixture.layout(390.0F, 844.0F),
               "resizes the adaptive host to a phone while the page is moving"))
    return false;

  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.01F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && redraw == 1U && active == 1U &&
                   fixture.layout(390.0F, 844.0F),
               "the in-flight page transition continues after adaptive resize"))
    return false;

  if (!require(plainroot_ui_context_advance_animations_v1(
                   fixture.context, 0.5F, &redraw, &active) ==
                       PLAINROOT_UI_RESULT_OK && active == 0U &&
                   fixture.layout(390.0F, 844.0F) &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 20U,
               "the page transition completes on the resized layout"))
    return false;
  return true;
}

bool destination_menu_survives_resize() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!fixture.valid() || !fixture.layout(1366, 768)) return false;
  auto* menu = plainroot_ui_menu_create_v1(fixture.context, fixture.first_checkbox, 0);
  auto* item = plainroot_ui_menu_item_create_v1(fixture.context, "Action", 6, 0, nullptr, nullptr);
  if (!menu || !item || plainroot_ui_widget_add_child_v1(menu, item) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_open_v1(menu, 1) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (const auto width : {390U, 1366U}) {
    plainroot::toolkit::navigation_host_on_resize(fixture.host, width);
    uint32_t open = 0;
    if (!require(fixture.layout(width, 844) &&
                     plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK && open &&
                     is_focused(item),
                 "the destination menu retains its anchor and focus across drawer reflow"))
      return false;
  }
  return require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_ESCAPE) &&
                     is_focused(fixture.first_checkbox),
                 "closing the destination menu restores focus to its existing anchor");
}

bool modal_drawer_uses_transition_timeline() {
  constexpr float width = 390.0F;
  constexpr float height = 844.0F;
  for (const auto direction : {PLAINROOT_UI_TEXT_LTR,
                               PLAINROOT_UI_TEXT_RTL}) {
    Fixture fixture(direction, 1.0F);
    if (!require(fixture.valid(), "creates a host for modal motion tests"))
      return false;
    plainroot::toolkit::navigation_host_on_resize(fixture.host, 390);
    if (!require(fixture.layout(width, height) &&
                     plainroot_toolkit_navigation_host_set_drawer_open_v1(
                         fixture.host, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
                     fixture.layout(width, height),
                 "opens the compact navigation drawer with motion enabled"))
      return false;

    uint8_t modal = 0;
    uint32_t redraw = 0;
    uint32_t active = 0;
    float scrim_start = -1.0F;
    const float panel_start = bounds(fixture.host->modal_panel).x;
    if (!require(modal_scrim_alpha(fixture.context, width, height,
                                   &scrim_start) &&
                     scrim_start >= 0.0F && scrim_start < 0.001F &&
                     plainroot_ui_context_has_modal_v1(fixture.context,
                                                       &modal) ==
                         PLAINROOT_UI_RESULT_OK && modal == 1,
                 "sheet begins with a transparent scrim and live modal state"))
      return false;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.1F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK && active == 1U &&
                     fixture.layout(width, height),
                 "drawer opening advances on the shared transition timeline"))
      return false;
    float scrim_middle = -1.0F;
    const float panel_middle = bounds(fixture.host->modal_panel).x;
    const bool moves_toward_start = direction == PLAINROOT_UI_TEXT_LTR
        ? panel_middle > panel_start : panel_middle < panel_start;
    if (!require(moves_toward_start &&
                     modal_scrim_alpha(fixture.context, width, height,
                                       &scrim_middle) &&
                     scrim_middle > 0.0F && scrim_middle < 0.58F,
                 "drawer panel travel and scrim fade share progress and mirror in RTL"))
      return false;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.25F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK &&
                     plainroot_ui_context_has_modal_v1(fixture.context,
                                                       &modal) ==
                         PLAINROOT_UI_RESULT_OK && modal == 1U,
                 "drawer opening completes while keeping its modal active"))
      return false;

    if (!require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_ESCAPE) &&
                     plainroot_ui_context_has_modal_v1(fixture.context,
                                                       &modal) ==
                         PLAINROOT_UI_RESULT_OK && modal == 1U,
                 "Escape starts the animated drawer exit while retaining modal state"))
      return false;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.15F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK && active == 1U &&
                     fixture.layout(width, height) &&
                     plainroot_ui_context_has_modal_v1(fixture.context,
                                                       &modal) ==
                         PLAINROOT_UI_RESULT_OK && modal == 1U,
                 "drawer dismissal keeps its modal lifetime during exit"))
      return false;
    float scrim_exit = -1.0F;
    if (!require(modal_scrim_alpha(fixture.context, width, height,
                                  &scrim_exit) &&
                     scrim_exit > 0.0F && scrim_exit < 0.58F,
                 "scrim fades out with the drawer panel"))
      return false;
    if (!require(plainroot_ui_context_advance_animations_v1(
                     fixture.context, 0.2F, &redraw, &active) ==
                     PLAINROOT_UI_RESULT_OK,
                 "advances the drawer exit timeline"))
      return false;
    if (!require(plainroot_ui_context_has_modal_v1(fixture.context, &modal) ==
                     PLAINROOT_UI_RESULT_OK && modal == 0U &&
                     plainroot_toolkit_navigation_host_is_drawer_open_v1(
                         fixture.host) == 0U,
                 "drawer completion releases modal state after the shared timeline ends"))
      return false;
  }
  return true;
}

bool destination_actions_and_state() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates an action and state fixture"))
    return false;

  static constexpr char home_action_name[] = "Home action";
  static constexpr char settings_action_name[] = "Settings action";
  static constexpr char global_action_name[] = "Global action";
  static constexpr char navigation_action_name[] = "Back to parent";
  plainroot_toolkit_app_bar_action_v2 home_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 101,
      PLAINROOT_UI_ICON_INFO, home_action_name,
      sizeof(home_action_name) - 1, 1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 settings_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 201,
      PLAINROOT_UI_ICON_SETTINGS, settings_action_name,
      sizeof(settings_action_name) - 1, 1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 global_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 301,
      PLAINROOT_UI_ICON_INFO, global_action_name,
      sizeof(global_action_name) - 1, 1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 navigation_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 401,
      PLAINROOT_UI_ICON_ARROW_BACK, navigation_action_name,
      sizeof(navigation_action_name) - 1, 1, unused_action, nullptr};
  if (!require(plainroot_toolkit_navigation_host_set_destination_actions_v2(
                   fixture.host, 10, &home_action, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_destination_actions_v2(
                       fixture.host, 20, &settings_action, 1) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_global_action_v2(
                       fixture.host, &global_action) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_navigation_action_v2(
                       fixture.host, &navigation_action) ==
                       PLAINROOT_TOOLKIT_RESULT_OK,
               "registers per-destination, global, and leading actions"))
    return false;

  auto* app_bar = child(plainroot_toolkit_navigation_host_get_widget_v1(
                            fixture.host), 0);
  if (!require(app_bar != nullptr &&
                   has_accessible_name(app_bar, "Home") &&
                   has_accessible_name(app_bar, home_action_name) &&
                   has_accessible_name(app_bar, global_action_name),
               "initial destination exposes its title and both action scopes"))
    return false;

  if (!require(plainroot_ui_checkbox_set_checked_v1(fixture.first_checkbox, 1) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_active_v1(
                       fixture.host, 20) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 20 &&
                   plainroot_toolkit_navigation_host_set_active_v1(
                       fixture.host, 10) == PLAINROOT_TOOLKIT_RESULT_OK,
               "switches between stable destination IDs"))
    return false;
  uint32_t checked = 0;
  if (!require(plainroot_ui_checkbox_get_checked_v1(fixture.first_checkbox,
                                                    &checked) ==
                       PLAINROOT_UI_RESULT_OK && checked == 1,
               "inactive page retains its widget state"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_set_active_v1(
                   fixture.host, 20) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   has_accessible_name(app_bar, "Settings") &&
                   !has_accessible_name(app_bar, "Home") &&
                   has_accessible_name(app_bar, settings_action_name) &&
                   !has_accessible_name(app_bar, home_action_name) &&
                   has_accessible_name(app_bar, global_action_name),
               "active title and destination action update while global action remains"))
    return false;

  bool repeated_switches_consistent = true;
  for (uint32_t index = 0; index < 32U; ++index) {
    const bool settings = index % 2U == 1U;
    const uint32_t destination = settings ? 20U : 10U;
    const char* title = settings ? "Settings" : "Home";
    const char* action = settings ? settings_action_name : home_action_name;
    const char* inactive_action = settings ? home_action_name
                                           : settings_action_name;
    repeated_switches_consistent =
        plainroot_toolkit_navigation_host_set_active_v1(
            fixture.host, destination) == PLAINROOT_TOOLKIT_RESULT_OK &&
        plainroot_toolkit_navigation_host_get_active_v1(fixture.host) ==
            destination &&
        has_accessible_name(app_bar, title) &&
        has_accessible_name(app_bar, action) &&
        !has_accessible_name(app_bar, inactive_action) &&
        has_accessible_name(app_bar, global_action_name);
    if (!repeated_switches_consistent) break;
  }
  if (!require(repeated_switches_consistent,
               "repeated navigation keeps app-bar title, scoped actions, and global actions consistent"))
    return false;

  plainroot::toolkit::navigation_host_on_resize(fixture.host, 599);
  if (!require(plainroot_toolkit_navigation_host_get_presentation_v1(
                   fixture.host) == PLAINROOT_TOOLKIT_NAVIGATION_MODAL &&
                   has_accessible_name(app_bar, "Open navigation"),
               "compact layout reserves the leading action for navigation"))
    return false;
  plainroot::toolkit::navigation_host_on_resize(fixture.host, 840);
  return require(plainroot_toolkit_navigation_host_get_presentation_v1(
                     fixture.host) == PLAINROOT_TOOLKIT_NAVIGATION_DRAWER &&
                     has_accessible_name(app_bar, navigation_action_name),
                 "wide layout restores the app-provided navigation action");
}

bool app_bar_menus_and_focus(uint32_t direction) {
  Fixture fixture(direction);
  if (!require(fixture.valid(), "creates an app-bar menu fixture"))
    return false;

  auto* global_menu = plainroot_ui_menu_create_v1(fixture.context, nullptr, 0.0F);
  auto* home_menu = plainroot_ui_menu_create_v1(fixture.context, nullptr, 0.0F);
  auto* settings_menu = plainroot_ui_menu_create_v1(fixture.context, nullptr, 0.0F);
  if (!require(global_menu != nullptr && home_menu != nullptr &&
                   settings_menu != nullptr,
               "creates standalone app-bar menus"))
    return false;
  uint32_t menu_action_count = 0;
  auto* global_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "Appearance", 10, 0.0F, unused_action, nullptr);
  auto* global_second_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "Help", 4, 0.0F, count_menu_action,
      &menu_action_count);
  auto* home_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "Refresh", 7, 0.0F, unused_action, nullptr);
  auto* home_second_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "About", 5, 0.0F, count_menu_action,
      &menu_action_count);
  auto* settings_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "About", 5, 0.0F, unused_action, nullptr);
  auto* settings_second_item = plainroot_ui_menu_item_create_v1(
      fixture.context, "Help", 4, 0.0F, count_menu_action,
      &menu_action_count);
  if (!require(global_item != nullptr && home_item != nullptr &&
                   settings_item != nullptr && global_second_item != nullptr &&
                   home_second_item != nullptr &&
                   settings_second_item != nullptr &&
                   plainroot_ui_widget_add_child_v1(global_menu, global_item) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_add_child_v1(global_menu,
                                                    global_second_item) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_add_child_v1(home_menu, home_item) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_add_child_v1(home_menu,
                                                    home_second_item) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_add_child_v1(settings_menu,
                                                    settings_item) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_add_child_v1(settings_menu,
                                                    settings_second_item) ==
                       PLAINROOT_UI_RESULT_OK,
               "populates app-wide and page-specific menus"))
    return false;

  static constexpr char global_label[] = "Application options";
  static constexpr char home_label[] = "Home options";
  static constexpr char settings_label[] = "Settings options";
  plainroot_toolkit_navigation_menu_v1 global_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 501,
      PLAINROOT_UI_ICON_MORE, global_label, sizeof(global_label) - 1, 1,
      global_menu};
  plainroot_toolkit_navigation_menu_v1 home_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 502,
      PLAINROOT_UI_ICON_MORE, home_label, sizeof(home_label) - 1, 1,
      home_menu};
  plainroot_toolkit_navigation_menu_v1 settings_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 503,
      PLAINROOT_UI_ICON_MORE, settings_label, sizeof(settings_label) - 1, 1,
      settings_menu};
  if (!require(plainroot_toolkit_navigation_host_set_global_menu_v1(
                   fixture.host, &global_binding) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_destination_menu_v1(
                       fixture.host, 10, &home_binding) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_navigation_host_set_destination_menu_v1(
                       fixture.host, 20, &settings_binding) ==
                       PLAINROOT_TOOLKIT_RESULT_OK,
               "binds a global menu and menus for both pages"))
    return false;

  auto* const app_bar = child(
      plainroot_toolkit_navigation_host_get_widget_v1(fixture.host), 0);
  if (!require(fixture.layout(1000.0F, 800.0F),
               "lays out the shared shell before keyboard interaction"))
    return false;
  auto* global_trigger = find_accessible_name(app_bar, global_label);
  auto* home_trigger = find_accessible_name(app_bar, home_label);
  if (!require(global_trigger != nullptr && home_trigger != nullptr &&
                   has_accessible_name(app_bar, "Home options"),
               "shows global and active-page menu triggers"))
    return false;

  plainroot_toolkit_app_bar_action_v2 extra_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 504,
      PLAINROOT_UI_ICON_INFO, "Extra", 5, 1, unused_action, nullptr};
  auto duplicate_menu_binding = global_binding;
  duplicate_menu_binding.action_id = 505;
  if (!require(plainroot_toolkit_navigation_host_set_destination_actions_v2(
                   fixture.host, 10, &extra_action, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_navigation_host_set_destination_menu_v1(
                       fixture.host, 20, &duplicate_menu_binding) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects overflowing app-bar slots and duplicate menu widgets"))
    return false;

  const auto open_with_keyboard = [&](plainroot_ui_widget* trigger,
                                      plainroot_ui_widget* menu,
                                      plainroot_ui_widget* first_item,
                                      plainroot_ui_widget* second_item,
                                      uint32_t activation_key, float width,
                                      float height) {
    const char* trigger_activation_description =
        activation_key == PLAINROOT_UI_KEY_SPACE
            ? "activates the app-bar menu trigger with Space"
            : "activates the app-bar menu trigger with Enter";
    const char* item_activation_description =
        activation_key == PLAINROOT_UI_KEY_SPACE
            ? "activates the focused menu action with Space"
            : "activates the focused menu action with Enter";
    if (!require(plainroot_ui_widget_accessibility_perform_action_v1(
                     trigger, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                     PLAINROOT_UI_RESULT_OK,
                 "focuses the requested app-bar menu trigger"))
      return false;
    uint32_t open = 0;
    if (!require(dispatch_key(fixture.context, activation_key),
                 trigger_activation_description) ||
        !require(plainroot_ui_menu_get_open_v1(menu, &open) ==
                     PLAINROOT_UI_RESULT_OK && open == 1U,
                 "opens the anchored menu"))
      return false;
    if (!require(is_focused(first_item),
                 "moves keyboard focus into the opened menu") ||
        !require(fixture.layout(width, height),
                 "lays out the opened app-bar menu"))
      return false;
    const auto trigger_bounds = bounds(trigger);
    const auto menu_bounds = bounds(menu);
    const bool preferred_alignment = direction == PLAINROOT_UI_TEXT_RTL
        ? std::abs((menu_bounds.x + menu_bounds.width) -
                   (trigger_bounds.x + trigger_bounds.width)) < 1.0F
        : std::abs(menu_bounds.x - trigger_bounds.x) < 1.0F;
    const bool flipped_alignment = direction == PLAINROOT_UI_TEXT_RTL
        ? std::abs(menu_bounds.x -
                   (trigger_bounds.x + trigger_bounds.width)) < 1.0F
        : std::abs((menu_bounds.x + menu_bounds.width) -
                   trigger_bounds.x) < 1.0F;
    const bool attached = preferred_alignment || flipped_alignment;
    const bool contained = menu_bounds.x >= -0.5F &&
        menu_bounds.y >= -0.5F &&
        menu_bounds.x + menu_bounds.width <= width + 0.5F &&
        menu_bounds.y + menu_bounds.height <= height + 0.5F;
    if (!require(attached,
                 "anchors the menu logically or flips it beside the trigger") ||
        !require(contained,
                 "keeps the app-bar menu inside constrained viewports") ||
        !require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_DOWN) &&
                     is_focused(second_item),
                 "Arrow Down moves focus through the app-bar menu"))
      return false;
    const uint32_t previous_action_count = menu_action_count;
    if (!require(dispatch_key(fixture.context, activation_key),
                 item_activation_description) ||
        !require(plainroot_ui_menu_get_open_v1(menu, &open) ==
                     PLAINROOT_UI_RESULT_OK && open == 0U &&
                     menu_action_count == previous_action_count + 1U,
                 "runs the selected action and closes its menu") ||
        !require(is_focused(trigger),
                 "returns focus to the trigger after menu activation") ||
        !require(dispatch_key(fixture.context, activation_key) &&
                     plainroot_ui_menu_get_open_v1(menu, &open) ==
                         PLAINROOT_UI_RESULT_OK && open == 1U &&
                     is_focused(first_item),
                 "reopens the menu with focus at its first item") ||
        !require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_ESCAPE),
                 "dispatches Escape to the reopened menu") ||
        !require(plainroot_ui_menu_get_open_v1(menu, &open) ==
                     PLAINROOT_UI_RESULT_OK && open == 0U,
                 "closes the menu with Escape") ||
        !require(is_focused(trigger),
                 "restores focus to the app-bar trigger after dismissal"))
      return false;
    return true;
  };

  struct MenuViewport {
    float width;
    float height;
  };
  constexpr std::array menu_viewports = {
      MenuViewport{320.0F, 568.0F},
      MenuViewport{390.0F, 390.0F},
      MenuViewport{390.0F, 844.0F},
      MenuViewport{844.0F, 390.0F},
      MenuViewport{768.0F, 1024.0F},
      MenuViewport{1024.0F, 768.0F},
      MenuViewport{1366.0F, 768.0F},
  };
  constexpr std::array activation_keys = {
      PLAINROOT_UI_KEY_ENTER,
      PLAINROOT_UI_KEY_SPACE,
  };
  for (const auto& viewport : menu_viewports) {
    fixture.window.width = static_cast<uint32_t>(viewport.width);
    fixture.window.height = static_cast<uint32_t>(viewport.height);
    plainroot::toolkit::navigation_host_on_resize(
        fixture.host, fixture.window.width);
    if (!require(fixture.layout(viewport.width, viewport.height),
                 "lays out the app-bar menus for a target viewport"))
      return false;
    auto* viewport_global_trigger = find_accessible_name(app_bar, global_label);
    auto* viewport_page_trigger = find_accessible_name(app_bar, home_label);
    if (!require(viewport_global_trigger != nullptr &&
                     viewport_page_trigger != nullptr,
                 "keeps global and active-page menu triggers at every size"))
      return false;
    for (const auto activation_key : activation_keys) {
      if (!require(open_with_keyboard(
                       viewport_global_trigger, global_menu, global_item,
                       global_second_item, activation_key,
                       viewport.width, viewport.height),
                   "global app-bar menu supports keyboard focus and dismissal") ||
          !require(open_with_keyboard(
                       viewport_page_trigger, home_menu, home_item,
                       home_second_item, activation_key,
                       viewport.width, viewport.height),
                   "page app-bar menu supports keyboard focus and dismissal"))
        return false;
    }
  }

  fixture.window.width = 1000;
  fixture.window.height = 800;
  plainroot::toolkit::navigation_host_on_resize(fixture.host, 1000);
  if (!require(fixture.layout(1000.0F, 800.0F),
               "restores the wide navigation shell before page switching"))
    return false;
  home_trigger = find_accessible_name(app_bar, home_label);
  if (!require(plainroot_ui_widget_accessibility_perform_action_v1(
                   home_trigger, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                       PLAINROOT_UI_RESULT_OK &&
                   dispatch_key(fixture.context, PLAINROOT_UI_KEY_ENTER),
               "opens the current page menu before navigation"))
    return false;
  uint32_t home_open = 0;
  if (!require(plainroot_ui_menu_get_open_v1(home_menu, &home_open) ==
                       PLAINROOT_UI_RESULT_OK && home_open == 1U &&
                   plainroot_toolkit_navigation_host_set_active_v1(
                       fixture.host, 20) == PLAINROOT_TOOLKIT_RESULT_OK,
               "switches pages while a page menu is open"))
    return false;
  uint32_t still_open = 1;
  if (!require(plainroot_ui_menu_get_open_v1(home_menu, &still_open) ==
                       PLAINROOT_UI_RESULT_OK && still_open == 0U &&
                   has_accessible_name(app_bar, global_label) &&
                   has_accessible_name(app_bar, settings_label) &&
                   !has_accessible_name(app_bar, home_label),
               "closes the old menu and installs the new page menu"))
    return false;

  auto* settings_trigger = find_accessible_name(app_bar, settings_label);
  if (!require(settings_trigger != nullptr &&
                   open_with_keyboard(settings_trigger, settings_menu,
                                      settings_item, settings_second_item,
                                      PLAINROOT_UI_KEY_ENTER, 1000.0F,
                                      800.0F) &&
                   open_with_keyboard(settings_trigger, settings_menu,
                                      settings_item, settings_second_item,
                                      PLAINROOT_UI_KEY_SPACE, 1000.0F,
                                      800.0F),
               "the new page menu remains keyboard-operable"))
    return false;

  return true;
}

bool rtl_geometry_and_keyboard_drawer() {
  Fixture fixture(PLAINROOT_UI_TEXT_RTL);
  if (!require(fixture.valid(), "creates an RTL adaptive navigation host"))
    return false;

  plainroot::toolkit::navigation_host_on_resize(fixture.host, 768);
  if (!require(fixture.layout(768.0F, 1024.0F),
               "lays out the tablet rail in RTL"))
    return false;
  auto* root = plainroot_toolkit_navigation_host_get_widget_v1(fixture.host);
  auto* body = child(root, 1);
  auto* rail = child(body, 0);
  auto* content = child(body, 1);
  if (!require(bounds(rail).width >= 191.0F &&
                   bounds(content).width > 0.0F &&
                   bounds(rail).x > bounds(content).x,
               "RTL places the wide labeled navigation rail at logical start"))
    return false;

  plainroot::toolkit::navigation_host_on_resize(fixture.host, 390);
  if (!require(fixture.layout(390.0F, 844.0F),
               "lays out the compact RTL window"))
    return false;
  auto* app_bar = child(root, 0);
  plainroot_ui_widget* menu_button = nullptr;
  // The app bar has a row containing the leading action and title.
  auto* bar_row = child(app_bar, 0);
  for (size_t index = 0; index < child_count(bar_row); ++index)
    if (has_accessible_name(child(bar_row, index), "Open navigation"))
      menu_button = child(bar_row, index);
  if (!require(menu_button != nullptr &&
                   plainroot_ui_widget_accessibility_perform_action_v1(
                       menu_button, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                       PLAINROOT_UI_RESULT_OK,
               "focuses the menu action before opening its modal"))
    return false;
  if (!require(plainroot_toolkit_navigation_host_set_drawer_open_v1(
                   fixture.host, 1) == PLAINROOT_TOOLKIT_RESULT_OK,
               "opens the modal navigation drawer from compact layout"))
    return false;
  uint8_t modal_open = 0;
  if (!require(plainroot_ui_context_has_modal_v1(fixture.context,
                                                 &modal_open) ==
                       PLAINROOT_UI_RESULT_OK && modal_open == 1 &&
                   plainroot_toolkit_navigation_host_is_drawer_open_v1(
                       fixture.host) == 1,
               "modal state is shared between UI context and navigation host"))
    return false;
  if (!require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_ESCAPE),
               "Escape dispatches while the navigation modal owns focus"))
    return false;
  if (!require(plainroot_ui_context_has_modal_v1(fixture.context,
                                                 &modal_open) ==
                       PLAINROOT_UI_RESULT_OK && modal_open == 0 &&
                   plainroot_toolkit_navigation_host_is_drawer_open_v1(
                       fixture.host) == 0 && is_focused(menu_button),
               "Escape closes the modal and restores focus to its menu action"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_set_drawer_open_v1(
                   fixture.host, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_ui_widget_accessibility_perform_action_v1(
                       fixture.host->destinations[0].widget,
                       PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                       PLAINROOT_UI_RESULT_OK &&
                   dispatch_key(fixture.context, PLAINROOT_UI_KEY_DOWN),
               "arrow navigation moves focus through drawer destinations"))
    return false;
  const bool moved = is_focused(fixture.host->destinations[1].widget) &&
      plainroot_toolkit_navigation_host_get_active_v1(fixture.host) == 10;
  if (!require(moved,
               "arrow movement focuses the next item without activating it"))
    return false;
  if (!require(dispatch_key(fixture.context, PLAINROOT_UI_KEY_ENTER) &&
                   plainroot_toolkit_navigation_host_get_active_v1(
                       fixture.host) == 20 &&
                   plainroot_toolkit_navigation_host_is_drawer_open_v1(
                       fixture.host) == 0,
               "Enter activates a destination and closes the modal drawer"))
    return false;

  if (!require(plainroot_toolkit_navigation_host_set_drawer_open_v1(
                   fixture.host, 1) == PLAINROOT_TOOLKIT_RESULT_OK,
               "opens the drawer before widening the window"))
    return false;
  plainroot::toolkit::navigation_host_on_resize(fixture.host, 600);
  if (!require(plainroot_toolkit_navigation_host_is_drawer_open_v1(
                   fixture.host) == 0 &&
                   is_focused(fixture.host->destinations[1].widget),
               "leaving compact mode closes the drawer and focuses the active destination"))
    return false;
  plainroot::toolkit::navigation_host_on_resize(fixture.host, 599);

  if (!require(plainroot_toolkit_navigation_host_set_drawer_open_v1(
                   fixture.host, 1) == PLAINROOT_TOOLKIT_RESULT_OK,
               "reopens the modal drawer before teardown"))
    return false;
  auto* host = fixture.host;
  auto* window = &fixture.window;
  fixture.host = nullptr;
  plainroot_toolkit_navigation_host_destroy(host);
  if (!require(window->navigation_host == nullptr &&
                   plainroot_ui_context_has_modal_v1(fixture.context,
                                                     &modal_open) ==
                       PLAINROOT_UI_RESULT_OK && modal_open == 0 &&
                   fixture.layout(390.0F, 844.0F),
               "destroying an open host detaches it, closes the modal, and leaves the context usable"))
    return false;
  return true;
}

bool rtl_wide_drawer_geometry() {
  Fixture fixture(PLAINROOT_UI_TEXT_RTL);
  if (!require(fixture.valid(), "creates an RTL desktop navigation host"))
    return false;
  plainroot::toolkit::navigation_host_on_resize(fixture.host, 1366);
  if (!require(fixture.layout(1366.0F, 768.0F),
               "lays out the desktop drawer in RTL"))
    return false;
  auto* body = child(plainroot_toolkit_navigation_host_get_widget_v1(
                         fixture.host), 1);
  auto* drawer = child(body, 0);
  auto* content = child(body, 1);
  const auto drawer_bounds = bounds(drawer);
  const auto content_bounds = bounds(content);
  return require(drawer_bounds.width >= 255.0F &&
                     drawer_bounds.x > content_bounds.x,
                 "RTL places the full-width desktop drawer on logical start");
}

}  // namespace

// The test links only navigation/app-bar implementation files. These tiny
// runtime seams let it attach an unconfigured window without a Wayland server.
namespace plainroot::toolkit {
bool on_owner_thread(const plainroot_toolkit_application* application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}

plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window*, char*, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_ui_rect_v1 window_content_bounds(
    const plainroot_toolkit_window* window) {
  plainroot_ui_rect_v1 result{};
  result.struct_size = sizeof(result);
  if (window != nullptr) {
    result.width = static_cast<float>(window->width);
    result.height = static_cast<float>(window->height);
  }
  return result;
}
}  // namespace plainroot::toolkit

plainroot_toolkit_window::~plainroot_toolkit_window() = default;
plainroot_toolkit_application::~plainroot_toolkit_application() = default;

int main() {
  if (load_font().empty()) {
    std::cerr << "No test font found. Set PLAINROOT_UI_TEST_FONT to a TTF/OTF file.\n";
    return 77;
  }
  if (!modal_takeover_cancels_gestures() || !adaptive_breakpoints() || !destination_scroll_positions_are_independent() ||
      !explicit_navigation_intent() ||
      !navigation_respects_reduced_motion() ||
      !navigation_direction_mirrors_in_rtl() ||
      !resize_during_page_transition() ||
      !destination_menu_survives_resize() ||
      !modal_drawer_uses_transition_timeline() ||
      !destination_actions_and_state() ||
      !app_bar_menus_and_focus(PLAINROOT_UI_TEXT_LTR) ||
      !app_bar_menus_and_focus(PLAINROOT_UI_TEXT_RTL) ||
      !rtl_geometry_and_keyboard_drawer() || !rtl_wide_drawer_geometry())
    return 1;
  std::cout << "Toolkit navigation host tests passed\n";
  return 0;
}

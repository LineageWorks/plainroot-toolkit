#include "navigation_host_internal.hpp"

#include <plainroot/ui/widgets.h>

#include <array>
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
  return plainroot_ui_context_handle_event_v1(context, &down) ==
             PLAINROOT_UI_RESULT_OK &&
         plainroot_ui_context_handle_event_v1(context, &up) ==
             PLAINROOT_UI_RESULT_OK;
}

void unused_action(void*, plainroot_ui_widget*) {}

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

  explicit Fixture(uint32_t direction) {
    if (font.empty()) return;
    plainroot_ui_theme_v1 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v1(PLAINROOT_UI_THEME_DARK, &theme) !=
        PLAINROOT_UI_RESULT_OK)
      return;
    // Make modal dismissal synchronous and deterministic for keyboard tests.
    theme.motion_scale = 0.0F;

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

bool adaptive_breakpoints() {
  Fixture fixture(PLAINROOT_UI_TEXT_LTR);
  if (!require(fixture.valid(), "creates and attaches an adaptive navigation host"))
    return false;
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
  if (!adaptive_breakpoints() || !destination_actions_and_state() ||
      !rtl_geometry_and_keyboard_drawer() || !rtl_wide_drawer_geometry())
    return 1;
  std::cout << "Toolkit navigation host tests passed\n";
  return 0;
}

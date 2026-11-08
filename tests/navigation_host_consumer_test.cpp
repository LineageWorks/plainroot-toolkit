#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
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

const plainroot_ui_widget* child(const plainroot_ui_widget* parent,
                                 size_t index) {
  const plainroot_ui_widget* result = nullptr;
  if (parent == nullptr ||
      plainroot_ui_widget_accessibility_child_at_v1(parent, index, &result) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return result;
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

void unused_action(void*, plainroot_ui_widget*) {}

bool run_consumer(uint32_t direction, const std::vector<char>& font) {
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = direction;
  context_options.language = direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en";
  auto* context = plainroot_ui_context_create_v1(&context_options);
  if (!require(context != nullptr, "creates a UI context using public headers"))
    return false;

  static constexpr char app_title[] = "Consumer example";
  plainroot_toolkit_navigation_host_options_v1 host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.application_title_utf8 = app_title;
  host_options.application_title_length = sizeof(app_title) - 1;
  plainroot_toolkit_navigation_host* host = nullptr;
  if (!require(plainroot_toolkit_abi_version() ==
                   PLAINROOT_TOOLKIT_ABI_VERSION &&
                   plainroot_toolkit_navigation_host_create_v1(
                       context, &host_options, &host) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   host != nullptr,
               "creates a navigation host through the toolkit shared library")) {
    plainroot_ui_context_destroy(context);
    return false;
  }

  static constexpr char open_label[] = "Open navigation";
  static constexpr char close_label[] = "Close navigation";
  plainroot_toolkit_navigation_adaptive_options_v1 adaptive_options{};
  adaptive_options.struct_size = sizeof(adaptive_options);
  adaptive_options.open_navigation_utf8 = open_label;
  adaptive_options.open_navigation_length = sizeof(open_label) - 1;
  adaptive_options.close_navigation_utf8 = close_label;
  adaptive_options.close_navigation_length = sizeof(close_label) - 1;

  static constexpr char first_title[] = "Overview";
  static constexpr char second_title[] = "Preferences";
  static constexpr char global_label[] = "Help";
  static constexpr char first_action_label[] = "Refresh overview";
  static constexpr char second_action_label[] = "Reset preferences";
  static constexpr char leading_label[] = "Back";
  auto* first_page = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  auto* second_page = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  auto* page_state = plainroot_ui_checkbox_create_v1(
      context, "Keep overview state", 19, 0, 0.0F, nullptr, nullptr);
  const bool page_widgets_ready = first_page != nullptr &&
      second_page != nullptr && page_state != nullptr &&
      plainroot_ui_widget_add_child_v1(first_page, page_state) ==
          PLAINROOT_UI_RESULT_OK;
  const bool adaptive_ready =
      plainroot_toolkit_navigation_host_set_adaptive_v1(
          host, &adaptive_options) == PLAINROOT_TOOLKIT_RESULT_OK;
  const bool destinations_ready = page_widgets_ready && adaptive_ready &&
      plainroot_toolkit_navigation_host_add_destination_v2(
          host, 100, first_title, sizeof(first_title) - 1,
          PLAINROOT_UI_ICON_HOME, first_page) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_add_destination_v2(
          host, 200, second_title, sizeof(second_title) - 1,
          PLAINROOT_UI_ICON_SETTINGS, second_page) ==
          PLAINROOT_TOOLKIT_RESULT_OK;

  plainroot_toolkit_app_bar_action_v2 global_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 300,
      PLAINROOT_UI_ICON_INFO, global_label, sizeof(global_label) - 1,
      1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 first_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 301,
      PLAINROOT_UI_ICON_ADD, first_action_label,
      sizeof(first_action_label) - 1, 1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 second_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 302,
      PLAINROOT_UI_ICON_SETTINGS, second_action_label,
      sizeof(second_action_label) - 1, 1, unused_action, nullptr};
  plainroot_toolkit_app_bar_action_v2 leading_action{
      sizeof(plainroot_toolkit_app_bar_action_v2), 303,
      PLAINROOT_UI_ICON_ARROW_BACK, leading_label,
      sizeof(leading_label) - 1, 1, unused_action, nullptr};
  const bool actions_ready = destinations_ready &&
      plainroot_toolkit_navigation_host_set_destination_actions_v2(
          host, 100, &first_action, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_destination_actions_v2(
          host, 200, &second_action, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_global_action_v2(
          host, &global_action) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_navigation_action_v2(
          host, &leading_action) == PLAINROOT_TOOLKIT_RESULT_OK;
  const bool rooted = actions_ready &&
      plainroot_ui_context_set_root_v1(
          context, plainroot_toolkit_navigation_host_get_widget_v1(host)) ==
          PLAINROOT_UI_RESULT_OK;
  const bool initial_tree = rooted &&
      plainroot_toolkit_navigation_host_get_active_v1(host) == 100 &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          first_title) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          global_label) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          first_action_label);
  const bool state_and_switching = initial_tree &&
      plainroot_ui_checkbox_set_checked_v1(page_state, 1) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_active_v1(host, 200) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_get_active_v1(host) == 200 &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          second_title) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          global_label) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          second_action_label) &&
      !has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                           first_action_label) &&
      plainroot_toolkit_navigation_host_set_active_v1(host, 100) ==
          PLAINROOT_TOOLKIT_RESULT_OK;
  uint32_t checked = 0;
  const bool state_retained = state_and_switching &&
      plainroot_ui_checkbox_get_checked_v1(page_state, &checked) ==
          PLAINROOT_UI_RESULT_OK && checked == 1;
  const bool rejects_unknown_destination =
      plainroot_toolkit_navigation_host_set_active_v1(host, 999) ==
      PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  static constexpr char global_menu_label[] = "Application options";
  static constexpr char first_menu_label[] = "Overview options";
  static constexpr char second_menu_label[] = "Preferences options";
  auto* global_menu = plainroot_ui_menu_create_v1(context, nullptr, 0.0F);
  auto* first_menu = plainroot_ui_menu_create_v1(context, nullptr, 0.0F);
  auto* second_menu = plainroot_ui_menu_create_v1(context, nullptr, 0.0F);
  auto* global_item = plainroot_ui_menu_item_create_v1(
      context, "Help", 4, 0.0F, unused_action, nullptr);
  auto* first_item = plainroot_ui_menu_item_create_v1(
      context, "Refresh", 7, 0.0F, unused_action, nullptr);
  auto* second_item = plainroot_ui_menu_item_create_v1(
      context, "Reset", 5, 0.0F, unused_action, nullptr);
  const bool menu_widgets_ready = global_menu != nullptr &&
      first_menu != nullptr && second_menu != nullptr &&
      global_item != nullptr && first_item != nullptr &&
      second_item != nullptr &&
      plainroot_ui_widget_add_child_v1(global_menu, global_item) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_add_child_v1(first_menu, first_item) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_add_child_v1(second_menu, second_item) ==
          PLAINROOT_UI_RESULT_OK;
  const plainroot_toolkit_navigation_menu_v1 global_menu_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 400,
      PLAINROOT_UI_ICON_MORE, global_menu_label,
      sizeof(global_menu_label) - 1, 1, global_menu};
  const plainroot_toolkit_navigation_menu_v1 first_menu_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 401,
      PLAINROOT_UI_ICON_MORE, first_menu_label,
      sizeof(first_menu_label) - 1, 1, first_menu};
  const plainroot_toolkit_navigation_menu_v1 second_menu_binding{
      sizeof(plainroot_toolkit_navigation_menu_v1), 402,
      PLAINROOT_UI_ICON_MORE, second_menu_label,
      sizeof(second_menu_label) - 1, 1, second_menu};
  const bool menus_ready = menu_widgets_ready &&
      plainroot_toolkit_navigation_host_set_global_action_v2(host, nullptr) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_destination_actions_v2(
          host, 100, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_destination_actions_v2(
          host, 200, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_global_menu_v1(
          host, &global_menu_binding) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_destination_menu_v1(
          host, 100, &first_menu_binding) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_set_destination_menu_v1(
          host, 200, &second_menu_binding) == PLAINROOT_TOOLKIT_RESULT_OK &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          global_menu_label) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          first_menu_label) &&
      plainroot_toolkit_navigation_host_set_active_v1(host, 200) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          global_menu_label) &&
      has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                          second_menu_label) &&
      !has_accessible_name(plainroot_toolkit_navigation_host_get_widget_v1(host),
                           first_menu_label);

  plainroot_ui_rect_v1 viewport{};
  viewport.struct_size = sizeof(viewport);
  viewport.width = direction == PLAINROOT_UI_TEXT_RTL ? 900.0F : 800.0F;
  viewport.height = 640.0F;
  const bool laid_out = state_retained && rejects_unknown_destination && menus_ready &&
      plainroot_ui_context_layout_v1(context, &viewport) ==
          PLAINROOT_UI_RESULT_OK;
  bool ordered_for_direction = false;
  if (laid_out) {
    const auto* root = plainroot_toolkit_navigation_host_get_widget_v1(host);
    const auto* body = child(root, 1);
    plainroot_ui_rect_v1 navigation_bounds{};
    navigation_bounds.struct_size = sizeof(navigation_bounds);
    plainroot_ui_rect_v1 content_bounds{};
    content_bounds.struct_size = sizeof(content_bounds);
    const auto* navigation = child(body, 0);
    const auto* content = child(body, 1);
    ordered_for_direction = navigation != nullptr && content != nullptr &&
        plainroot_ui_widget_bounds_v1(navigation, &navigation_bounds) ==
            PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_widget_bounds_v1(content, &content_bounds) ==
            PLAINROOT_UI_RESULT_OK &&
        (direction == PLAINROOT_UI_TEXT_RTL
             ? navigation_bounds.x > content_bounds.x
             : navigation_bounds.x < content_bounds.x);
  }

  plainroot_toolkit_navigation_host_destroy(host);
  plainroot_ui_context_destroy(context);
  return require(laid_out,
                 "public consumer lays out the navigation host and menu bindings") &&
         require(ordered_for_direction,
                 direction == PLAINROOT_UI_TEXT_RTL
                     ? "public consumer observes RTL drawer ordering"
                     : "public consumer observes LTR drawer ordering");
}

}  // namespace

int main() {
  const auto font = load_font();
  if (font.empty()) {
    std::cerr << "No test font found. Set PLAINROOT_UI_TEST_FONT to a TTF/OTF file.\n";
    return 77;
  }
  if (!require(run_consumer(PLAINROOT_UI_TEXT_LTR, font),
               "runs the public navigation API in LTR") ||
      !require(run_consumer(PLAINROOT_UI_TEXT_RTL, font),
               "runs the public navigation API in RTL"))
    return 1;
  std::cout << "Toolkit navigation host consumer tests passed\n";
  return 0;
}

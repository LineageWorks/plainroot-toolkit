#include "../examples/showcase/demo_adaptive_content.hpp"
#include "../src/navigation_host_internal.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/theme.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool require(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

std::vector<char> load_font() {
  std::vector<std::string> candidates;
  if (const char* configured = std::getenv("PLAINROOT_UI_TEST_FONT"))
    candidates.emplace_back(configured);
  candidates.insert(candidates.end(), {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/FiraSans-Regular.ttf",
      "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  });
  for (const auto& path : candidates) {
    std::ifstream input(path, std::ios::binary);
    if (!input) continue;
    std::vector<char> data{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};
    if (!data.empty()) return data;
  }
  return {};
}

class Context final {
public:
  explicit Context(uint32_t direction = PLAINROOT_UI_TEXT_LTR,
                   const char* language = "en") : font_(load_font()) {
    if (font_.empty()) return;
    plainroot_ui_context_options_v1 options{};
    options.struct_size = sizeof(options);
    options.font_data = font_.data();
    options.font_data_size = font_.size();
    options.text_direction = direction;
    options.language = language;
    context_ = plainroot_ui_context_create_v1(&options);
    if (context_ == nullptr) return;

    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    if (plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT, &theme) !=
            PLAINROOT_UI_RESULT_OK) {
      plainroot_ui_context_destroy(context_);
      context_ = nullptr;
      return;
    }
    theme.base.base.base.base.motion_scale = 0.0F;
    theme.base.base.base.base.reduced_motion = 1;
    if (plainroot_ui_context_set_theme_v5(context_, &theme) !=
        PLAINROOT_UI_RESULT_OK) {
      plainroot_ui_context_destroy(context_);
      context_ = nullptr;
    }
  }

  ~Context() { plainroot_ui_context_destroy(context_); }
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  plainroot_ui_context* get() const { return context_; }
  explicit operator bool() const { return context_ != nullptr; }

private:
  std::vector<char> font_;
  plainroot_ui_context* context_ = nullptr;
};

plainroot_ui_widget* named_widget(const plainroot_ui_widget* widget,
                                  std::string_view wanted) {
  if (widget == nullptr) return nullptr;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      info.name_utf8 != nullptr &&
      std::string_view(info.name_utf8, info.name_length) == wanted)
    return const_cast<plainroot_ui_widget*>(widget);

  size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &child_count) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  for (size_t index = 0; index < child_count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) !=
        PLAINROOT_UI_RESULT_OK)
      continue;
    if (auto* found = named_widget(child, wanted)) return found;
  }
  return nullptr;
}

size_t count_named(const plainroot_ui_widget* widget, std::string_view wanted) {
  if (widget == nullptr) return 0;
  size_t count = 0;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      info.name_utf8 != nullptr &&
      std::string_view(info.name_utf8, info.name_length) == wanted)
    ++count;
  size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &child_count) !=
      PLAINROOT_UI_RESULT_OK)
    return count;
  for (size_t index = 0; index < child_count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) ==
        PLAINROOT_UI_RESULT_OK)
      count += count_named(child, wanted);
  }
  return count;
}

const plainroot_ui_widget* accessibility_root(plainroot_ui_context* context) {
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context, &root) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return root;
}

bool layout(plainroot_ui_context* context, float width, float height) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = width;
  bounds.height = height;
  return require(plainroot_ui_context_layout_v1(context, &bounds) ==
                     PLAINROOT_UI_RESULT_OK,
                 "lays out adaptive Showcase content at the requested size");
}

bool open_compact_details(plainroot_ui_context* context) {
  auto* button = named_widget(accessibility_root(context),
                              "Open details for Recent files");
  if (!require(button != nullptr,
               "compact feed exposes an action for item details") ||
      !require(plainroot_ui_widget_accessibility_perform_action_v1(
                   button, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
                   PLAINROOT_UI_RESULT_OK,
               "compact details action opens its sheet"))
    return false;
  uint8_t modal_open = 0;
  if (!require(plainroot_ui_context_has_modal_v1(context, &modal_open) ==
                       PLAINROOT_UI_RESULT_OK && modal_open == 1,
               "compact details are presented in a modal sheet"))
    return false;

  plainroot_ui_event_v1 escape{};
  escape.struct_size = sizeof(escape);
  escape.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  escape.key = PLAINROOT_UI_KEY_ESCAPE;
  if (!require(plainroot_ui_context_handle_event_v1(context, &escape) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_context_has_modal_v1(context, &modal_open) ==
                       PLAINROOT_UI_RESULT_OK && modal_open == 0,
               "Escape dismisses the compact details sheet"))
    return false;
  return true;
}

bool information_panel_lifecycle() {
  Context context;
  if (!context) return false;
  auto* ui = context.get();
  auto* opener = plainroot_ui_button_create_v1(ui, "Info", 4, 0, nullptr, nullptr);
  auto* page = plainroot_ui_box_create_v1(ui, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (!page || !opener || plainroot_ui_widget_add_child_v1(page, opener) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_set_root_v1(ui, page) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_accessibility_perform_action_v1(
          opener, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) != PLAINROOT_UI_RESULT_OK)
    return false;
  plainroot_toolkit_application app{};
  app.owner_thread = std::this_thread::get_id();
  plainroot_toolkit_window window{};
  window.application = &app;
  window.ui_context = ui;
  unsigned calls = 0;
  const auto dismissed = [](void* data, plainroot_toolkit_window*,
                            plainroot_toolkit_sheet_dismiss_reason_v1) {
    ++*static_cast<unsigned*>(data);
  };
  const plainroot_toolkit_information_panel_options_v1 options{
      sizeof(options), "Page", 4, "Details", 7, "Close", 5, dismissed, &calls};
  const auto focused = [](plainroot_ui_widget* widget) {
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    return widget && plainroot_ui_widget_accessibility_v1(widget, &info) ==
        PLAINROOT_UI_RESULT_OK && (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
  };
  for (bool use_escape : {false, true}) {
    if (!require(plainroot_toolkit_window_show_information_panel_v1(&window, &options) ==
                     PLAINROOT_TOOLKIT_RESULT_OK, "opens or reopens page information") ||
        !require(plainroot_toolkit_window_show_information_panel_v1(&window, &options) !=
                     PLAINROOT_TOOLKIT_RESULT_OK, "rejects a second modal"))
      return false;
    for (float width : {390.0F, 768.0F, 1366.0F}) {
      if (!layout(ui, width, 768) ||
          !require(focused(named_widget(window.active_sheet->owned_content, "Close")),
                   "resizing keeps focus on the panel close action"))
        return false;
    }
    if (use_escape) {
      plainroot_ui_event_v1 escape{};
      escape.struct_size = sizeof(escape);
      escape.type = PLAINROOT_UI_EVENT_KEY_DOWN;
      escape.key = PLAINROOT_UI_KEY_ESCAPE;
      if (plainroot_ui_context_handle_event_v1(ui, &escape) != PLAINROOT_UI_RESULT_OK)
        return false;
    } else if (plainroot_ui_widget_accessibility_perform_action_v1(
                   named_widget(window.active_sheet->owned_content, "Close"),
                   PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) != PLAINROOT_UI_RESULT_OK)
      return false;
    if (!require(focused(opener) && !window.active_sheet,
                 "dismissal restores focus and releases the managed sheet")) return false;
  }
  return require(calls == 2, "each completed panel sends one dismissal callback");
}

bool adaptive_content_layouts() {
  Context context;
  if (!require(static_cast<bool>(context),
               "creates an adaptive Showcase UI context"))
    return false;
  auto* page = plainroot_ui_box_create_v1(
      context.get(), PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  showcase::AdaptiveContentShowcase demo;
  std::string error;
  if (!require(page != nullptr && demo.append(context.get(), page, &error),
               "constructs the adaptive content Showcase page") ||
      plainroot_ui_context_set_root_v1(context.get(), page) !=
          PLAINROOT_UI_RESULT_OK)
    return false;

  struct Viewport {
    float width;
    float height;
    bool compact;
    bool supporting;
  };
  constexpr std::array viewports = {
      Viewport{288.0F, 568.0F, true, false},
      Viewport{358.0F, 760.0F, true, false},
      Viewport{528.0F, 976.0F, true, false},
      Viewport{540.0F, 342.0F, true, false},
      Viewport{719.0F, 720.0F, true, false},
      Viewport{720.0F, 720.0F, false, false},
      Viewport{896.0F, 704.0F, false, false},
      Viewport{959.0F, 704.0F, false, false},
      Viewport{960.0F, 704.0F, false, true},
      Viewport{1024.0F, 768.0F, false, true},
      Viewport{960.0F, 479.0F, false, false},
      Viewport{960.0F, 480.0F, false, true},
      Viewport{896.0F, 390.0F, false, false},
  };
  for (const auto& viewport : viewports) {
    if (!layout(context.get(), viewport.width, viewport.height)) return false;
    const auto* root = accessibility_root(context.get());
    const bool has_compact_action = named_widget(
        root, "Open details for Recent files") != nullptr;
    const bool has_related_information =
        named_widget(root, "Related information") != nullptr;
    if (!require(has_compact_action == viewport.compact,
                 "selects the feed or list-detail recipe by available width") ||
        !require(has_related_information == viewport.supporting,
                 "adds a supporting pane only when width and height permit"))
      return false;
  }

  if (!layout(context.get(), 358.0F, 760.0F) ||
      !open_compact_details(context.get()) ||
      !layout(context.get(), 720.0F, 720.0F))
    return false;
  auto* workspace_action = named_widget(accessibility_root(context.get()),
                                        "Workspace");
  if (!require(workspace_action != nullptr &&
                   plainroot_ui_widget_accessibility_perform_action_v1(
                       workspace_action,
                       PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
                       PLAINROOT_UI_RESULT_OK,
               "selects a list item in the medium list-detail layout") ||
      !require(count_named(accessibility_root(context.get()), "Workspace") >= 2 &&
                   count_named(accessibility_root(context.get()),
                               "Plainroot Toolkit") >= 2,
               "the selected item's details update with its list selection") ||
      !layout(context.get(), 896.0F, 704.0F) ||
      !require(count_named(accessibility_root(context.get()), "Workspace") >= 2 &&
                   count_named(accessibility_root(context.get()),
                               "Plainroot Toolkit") >= 2,
               "selection state is retained in the supporting-pane layout") ||
      !layout(context.get(), 720.0F, 720.0F) ||
      !require(count_named(accessibility_root(context.get()), "Workspace") >= 2 &&
                   count_named(accessibility_root(context.get()),
                               "Plainroot Toolkit") >= 2,
               "selection state survives responsive branch changes"))
    return false;
  return true;
}

bool adaptive_content_in_navigation_shell() {
  Context context;
  if (!require(static_cast<bool>(context),
               "creates a UI context for shell-integrated content"))
    return false;

  static constexpr char application_title[] = "Toolkit test";
  plainroot_toolkit_navigation_host_options_v1 host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.application_title_utf8 = application_title;
  host_options.application_title_length = sizeof(application_title) - 1;
  plainroot_toolkit_navigation_host* host = nullptr;
  if (!require(plainroot_toolkit_navigation_host_create_v1(
                   context.get(), &host_options, &host) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   host != nullptr,
               "creates the Toolkit app shell"))
    return false;

  static constexpr char open_navigation[] = "Open navigation";
  static constexpr char close_navigation[] = "Close navigation";
  plainroot_toolkit_navigation_adaptive_options_v1 adaptive_options{};
  adaptive_options.struct_size = sizeof(adaptive_options);
  adaptive_options.open_navigation_utf8 = open_navigation;
  adaptive_options.open_navigation_length = sizeof(open_navigation) - 1;
  adaptive_options.close_navigation_utf8 = close_navigation;
  adaptive_options.close_navigation_length = sizeof(close_navigation) - 1;
  auto* page = plainroot_ui_box_create_v1(
      context.get(), PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  showcase::AdaptiveContentShowcase demo;
  std::string error;
  const bool prepared =
      page != nullptr && demo.append(context.get(), page, &error) &&
      plainroot_toolkit_navigation_host_set_adaptive_v1(
          host, &adaptive_options) == PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_toolkit_navigation_host_add_destination_v2(
          host, 1, "Adaptive content", 16, PLAINROOT_UI_ICON_INFO, page) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      plainroot_ui_context_set_root_v1(
          context.get(), plainroot_toolkit_navigation_host_get_widget_v1(host)) ==
          PLAINROOT_UI_RESULT_OK;
  if (!require(prepared, "adds adaptive content to the Toolkit app shell")) {
    plainroot_toolkit_navigation_host_destroy(host);
    return false;
  }

  plainroot_toolkit_application application{};
  application.owner_thread = std::this_thread::get_id();
  plainroot_toolkit_window window{};
  window.application = &application;
  window.ui_context = context.get();
  window.configured = true;
  if (!require(plainroot_toolkit_navigation_host_attach_window_v1(
                   host, &window) == PLAINROOT_TOOLKIT_RESULT_OK,
               "attaches the shell for resize-aware layout")) {
    plainroot_toolkit_navigation_host_destroy(host);
    return false;
  }

  struct ShellViewport {
    uint32_t width;
    uint32_t height;
    bool compact;
    bool supporting;
    float minimum_page_width;
  };
  constexpr std::array viewports = {
      ShellViewport{320, 568, true, false, 276.0F},
      ShellViewport{390, 390, true, false, 346.0F},
      ShellViewport{390, 844, true, false, 346.0F},
      ShellViewport{599, 760, true, false, 555.0F},
      ShellViewport{600, 760, true, false, 0.0F},
      ShellViewport{719, 760, true, false, 0.0F},
      ShellViewport{720, 720, false, false, 460.0F},
      ShellViewport{768, 1024, false, false, 460.0F},
      ShellViewport{839, 768, false, false, 460.0F},
      ShellViewport{840, 390, false, false, 460.0F},
      ShellViewport{959, 768, false, false, 460.0F},
      ShellViewport{960, 768, false, true, 640.0F},
      ShellViewport{960, 479, false, false, 460.0F},
      ShellViewport{960, 480, false, true, 640.0F},
      ShellViewport{1024, 768, false, true, 640.0F},
      ShellViewport{1366, 768, false, true, 640.0F},
  };
  bool passed = true;
  for (const auto& viewport : viewports) {
    window.width = viewport.width;
    window.height = viewport.height;
    passed = passed &&
        require(plainroot_toolkit_navigation_host_attach_window_v1(
                    host, &window) == PLAINROOT_TOOLKIT_RESULT_OK,
                "updates shell presentation for each viewport") &&
        layout(context.get(), static_cast<float>(viewport.width),
               static_cast<float>(viewport.height));
    const auto* root = accessibility_root(context.get());
    const bool compact = named_widget(
        root, "Open details for Recent files") != nullptr;
    const bool supporting = named_widget(root, "Related information") != nullptr;
    plainroot_ui_rect_v1 page_bounds{};
    page_bounds.struct_size = sizeof(page_bounds);
    const bool has_page_bounds =
        plainroot_ui_widget_bounds_v1(page, &page_bounds) ==
        PLAINROOT_UI_RESULT_OK;
    passed = passed &&
        require(compact == viewport.compact,
                "selects content layout using width left by app navigation") &&
        require(supporting == viewport.supporting,
                "shows supporting content when shell width permits it") &&
        require(has_page_bounds && page_bounds.width > 0.0F &&
                    page_bounds.height > 0.0F,
                "keeps a visible page viewport at each shell size");
    if (viewport.minimum_page_width > 0.0F) {
      if (page_bounds.width < viewport.minimum_page_width) {
        std::cerr << "viewport " << viewport.width << 'x' << viewport.height
                  << " page width " << page_bounds.width << " below expected "
                  << viewport.minimum_page_width << '\n';
      }
      passed = passed && require(
          page_bounds.width >= viewport.minimum_page_width,
          "page content fits the actual app-shell width after insets");
    }
    if (!passed) break;
  }

  if (passed) {
    window.width = 390;
    window.height = 390;
    auto* page_scroll = host->destinations.front().page_scroll;
    passed = require(plainroot_toolkit_navigation_host_attach_window_v1(
                        host, &window) == PLAINROOT_TOOLKIT_RESULT_OK,
                    "restores the constrained phone shell before scrolling") &&
        layout(context.get(), 390.0F, 390.0F);
    auto* final_action = named_widget(
        page_scroll, "Open details for Release notes");
    plainroot_ui_rect_v1 scrollport_bounds{};
    scrollport_bounds.struct_size = sizeof(scrollport_bounds);
    plainroot_ui_rect_v1 initial_action_bounds{};
    initial_action_bounds.struct_size = sizeof(initial_action_bounds);
    passed = passed &&
        require(page_scroll != nullptr && final_action != nullptr &&
                    plainroot_ui_widget_bounds_v1(
                        page_scroll, &scrollport_bounds) ==
                        PLAINROOT_UI_RESULT_OK &&
                    plainroot_ui_widget_bounds_v1(
                        final_action, &initial_action_bounds) ==
                        PLAINROOT_UI_RESULT_OK,
                "reads the scrollport and final feed action bounds") &&
        require(initial_action_bounds.y + initial_action_bounds.height >
                    scrollport_bounds.y + scrollport_bounds.height,
                "keeps the final feed action available below the phone fold");

    if (passed) {
      const float scroll_pointer_x =
          scrollport_bounds.x + scrollport_bounds.width * 0.5F;
      const float scroll_pointer_y =
          scrollport_bounds.y + scrollport_bounds.height * 0.5F;
      passed = require(plainroot_ui_context_handle_scroll_v1(
                           context.get(), scroll_pointer_x, scroll_pointer_y,
                           0.0F, 10000.0F) == PLAINROOT_UI_RESULT_OK &&
                           layout(context.get(), 390.0F, 390.0F),
                       "wheel-scrolls the constrained feed to its maximum offset");
      float scroll_x = 0.0F;
      float scroll_y = 0.0F;
      plainroot_ui_rect_v1 final_action_bounds{};
      final_action_bounds.struct_size = sizeof(final_action_bounds);
      passed = passed &&
          require(plainroot_ui_scroll_area_get_offset_v1(
                      page_scroll, &scroll_x, &scroll_y) ==
                      PLAINROOT_UI_RESULT_OK && scroll_y > 0.0F,
                  "clamps the requested offset to a scrollable phone range") &&
          require(plainroot_ui_widget_bounds_v1(
                      final_action, &final_action_bounds) ==
                      PLAINROOT_UI_RESULT_OK &&
                      final_action_bounds.y >= scrollport_bounds.y &&
                      final_action_bounds.y + final_action_bounds.height <=
                          scrollport_bounds.y + scrollport_bounds.height,
                  "brings the final feed action fully inside the phone scrollport");
    }
  }

  plainroot_toolkit_navigation_host_destroy(host);
  return passed;
}

bool rtl_list_detail_order() {
  Context context(PLAINROOT_UI_TEXT_RTL, "ar");
  if (!require(static_cast<bool>(context), "creates an RTL Showcase context"))
    return false;
  auto* page = plainroot_ui_box_create_v1(
      context.get(), PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  showcase::AdaptiveContentShowcase demo;
  std::string error;
  if (!require(page != nullptr && demo.append(context.get(), page, &error),
               "constructs adaptive content under RTL") ||
      plainroot_ui_context_set_root_v1(context.get(), page) !=
          PLAINROOT_UI_RESULT_OK ||
      !layout(context.get(), 720.0F, 720.0F))
    return false;

  auto* list_button = named_widget(accessibility_root(context.get()),
                                   "Recent files");
  auto* details_pane = named_widget(accessibility_root(context.get()),
                                    "Details");
  plainroot_ui_rect_v1 list_bounds{};
  list_bounds.struct_size = sizeof(list_bounds);
  plainroot_ui_rect_v1 details_bounds{};
  details_bounds.struct_size = sizeof(details_bounds);
  if (!require(list_button != nullptr && details_pane != nullptr &&
                   plainroot_ui_widget_bounds_v1(list_button, &list_bounds) ==
                       PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_widget_bounds_v1(details_pane,
                                                 &details_bounds) ==
                       PLAINROOT_UI_RESULT_OK,
               "reads the RTL list and detail pane bounds"))
    return false;
  return require(list_bounds.x > details_bounds.x,
                 "RTL keeps the logical-start list pane on the visual right");
}

}  // namespace

// This test uses a configured-shaped window without a compositor so the
// navigation host can exercise its normal adaptive layout path.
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
  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  i18n_options.locale_name = "C";
  i18n_options.fallback_language_tag = "en";
  std::array<char, 256> error{};
  if (!require(plainroot_i18n_initialize_v1(
                   &i18n_options, error.data(), error.size()) ==
                   PLAINROOT_I18N_RESULT_OK,
               "initializes deterministic English test localization") ||
      !require(plainroot_i18n_bind_domain_v1(
                   "plainroot-toolkit-showcase", nullptr, error.data(),
                   error.size()) == PLAINROOT_I18N_RESULT_OK,
               "binds Showcase translations"))
    return 1;
  return information_panel_lifecycle() && adaptive_content_layouts() &&
                 adaptive_content_in_navigation_shell() &&
                 rtl_list_detail_order()
             ? 0
             : 1;
}

#include <plainroot/graph_lua/graph_lua.hpp>
#include <plainroot/render/render.h>
#include <plainroot/toolkit_graph/graph_view.hpp>
#include <plainroot/ui/widgets.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

#ifndef PLAINROOT_TOOLKIT_SOURCE_DIR
#define PLAINROOT_TOOLKIT_SOURCE_DIR "."
#endif

bool require(bool condition, const char *message) {
  if (condition) return true;
  std::fprintf(stderr, "Toolkit graph view: %s\n", message);
  return false;
}

class GraphDocument final {
 public:
  ~GraphDocument() {
    if (handle_ != nullptr)
      (void)plainroot_graph_lua_document_destroy_v1(handle_);
  }
  bool create(const std::filesystem::path &path, std::string *error) {
    char buffer[1024]{};
    const auto result = plainroot_graph_lua_document_create_v1(
        path.c_str(), nullptr, &handle_, buffer, sizeof(buffer));
    if (error != nullptr) *error = buffer;
    return result == PLAINROOT_GRAPH_LUA_RESULT_OK;
  }
  bool set_source(const char *id, const plainroot_graph_lua_sample_v1 *samples,
                  size_t count, std::string *error) {
    char buffer[1024]{};
    const auto result = plainroot_graph_lua_document_set_source_samples_v1(
        handle_, id, samples, count, buffer, sizeof(buffer));
    if (error != nullptr) *error = buffer;
    return result == PLAINROOT_GRAPH_LUA_RESULT_OK;
  }
  plainroot_graph_lua_document *native_handle() const { return handle_; }

 private:
  plainroot_graph_lua_document *handle_ = nullptr;
};

std::vector<char> load_font() {
  for (const auto *path : {
           "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
           "/usr/share/fonts/TTF/DejaVuSans.ttf",
           "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
       }) {
    std::ifstream input(path, std::ios::binary);
    if (!input) continue;
    std::vector<char> result{std::istreambuf_iterator<char>(input),
                             std::istreambuf_iterator<char>()};
    if (!result.empty()) return result;
  }
  return {};
}

std::filesystem::path fixture(const char *name) {
  return std::filesystem::path(PLAINROOT_TOOLKIT_SOURCE_DIR) / "tests" /
         "fixtures" / name;
}

int selection_count = 0;
uint64_t last_selected_id = 0;

void selection_changed(void *, const char *, size_t, uint64_t datum_id,
                       double, double) {
  ++selection_count;
  last_selected_id = datum_id;
}

bool test_live_cartesian_view() {
  GraphDocument document;
  std::string error;
  if (!require(document.create(fixture("monitor.graph.lua"), &error),
               ("loads graph document: " + error).c_str()))
    return false;

  const std::array<plainroot_graph_lua_sample_v1, 3> initial{{
      {0.0, 0.0, 1, 1}, {1.0, 5.0, 2, 1}, {2.0, 10.0, 3, 1},
  }};
  if (!require(document.set_source("monitor.cpu.percent", initial.data(),
                                   initial.size(), &error),
               "sets bounded graph source samples"))
    return false;

  auto font = load_font();
  if (!require(!font.empty(), "finds a system test font")) return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  context_options.language = "en";
  auto *context = plainroot_ui_context_create_v1(&context_options);
  if (!require(context != nullptr, "creates a headless UI context"))
    return false;

  static constexpr char name[] = "CPU usage history";
  static constexpr char description[] = "Use arrow keys to inspect samples.";
  plainroot_toolkit_graph_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.document = document.native_handle();
  options.accessible_name_utf8 = name;
  options.accessible_name_length = sizeof(name) - 1;
  options.accessible_description_utf8 = description;
  options.accessible_description_length = sizeof(description) - 1;
  options.language_utf8 = "en";
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.minimum_width = 280.0F;
  options.minimum_height = 220.0F;
  options.selection_changed = selection_changed;

  plainroot::toolkit_graph::GraphView view;
  if (!require(plainroot::toolkit_graph::GraphView::create(
                   context, options, view, &error),
               ("creates graph widget: " + error).c_str())) {
    plainroot_ui_context_destroy(context);
    return false;
  }
  auto *root = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  const bool attached = root != nullptr && view.widget() != nullptr &&
      plainroot_ui_widget_add_child_v1(root, view.widget()) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_context_set_root_v1(context, root) == PLAINROOT_UI_RESULT_OK;
  if (!require(attached, "attaches graph widget to the UI tree")) {
    view.reset();
    plainroot_ui_context_destroy(context);
    return false;
  }

  plainroot_ui_accessibility_info_v1 accessibility{};
  accessibility.struct_size = sizeof(accessibility);
  const bool accessible =
      plainroot_ui_widget_accessibility_v1(view.widget(), &accessibility) ==
          PLAINROOT_UI_RESULT_OK &&
      accessibility.name_utf8 != nullptr &&
      std::string(accessibility.name_utf8, accessibility.name_length) == name;

  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = 640.0F;
  bounds.height = 360.0F;
  const bool laid_out = plainroot_ui_context_layout_v1(context, &bounds) ==
                        PLAINROOT_UI_RESULT_OK;
  plainroot_render_command_list_v2 *commands =
      plainroot_render_command_list_v2_create();
  const bool emitted = commands != nullptr &&
      plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK &&
      plainroot_render_command_list_v2_count(commands) > 0 &&
      plainroot_render_command_list_v2_validate(commands) != 0;

  plainroot_toolkit_graph_view_selection_v1 selected{};
  selected.struct_size = sizeof(selected);
  const bool initial_selection =
      view.selection(&selected) == PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK &&
      selected.datum_id == 3;

  plainroot_ui_event_v1 pointer_down{};
  pointer_down.struct_size = sizeof(pointer_down);
  pointer_down.type = PLAINROOT_UI_EVENT_POINTER_DOWN;
  pointer_down.x = 340.0F;
  pointer_down.y = 179.0F;
  const bool clicked = plainroot_ui_context_handle_event_v1(
                           context, &pointer_down) == PLAINROOT_UI_RESULT_OK;
  plainroot_ui_event_v1 pointer_up = pointer_down;
  pointer_up.type = PLAINROOT_UI_EVENT_POINTER_UP;
  const bool pointer_selected = clicked &&
      plainroot_ui_context_handle_event_v1(context, &pointer_up) ==
          PLAINROOT_UI_RESULT_OK &&
      view.selection(&selected) == PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK &&
      selected.datum_id == 2 && selection_count == 1 &&
      last_selected_id == 2;
  plainroot_ui_event_v1 key_left{};
  key_left.struct_size = sizeof(key_left);
  key_left.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  key_left.key = PLAINROOT_UI_KEY_LEFT;
  const bool navigated = pointer_selected &&
      plainroot_ui_context_handle_event_v1(context, &key_left) ==
          PLAINROOT_UI_RESULT_OK &&
      view.selection(&selected) == PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK &&
      selected.datum_id == 1 && selection_count == 2 &&
      last_selected_id == 1;

  // Replacing a source preserves the selected datum by stable identity and
  // updates its coordinates. A removed datum falls back to the newest sample.
  const std::array<plainroot_graph_lua_sample_v1, 3> replacement{{
      {0.0, 2.0, 1, 1}, {1.0, 6.0, 2, 1}, {2.0, 9.0, 3, 1},
  }};
  const bool replaced =
      document.set_source("monitor.cpu.percent", replacement.data(),
                          replacement.size(), &error) &&
      view.refresh(&error) && view.selection(&selected) ==
          PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK &&
      selected.datum_id == 1 && selected.y == 2.0;
  const std::array<plainroot_graph_lua_sample_v1, 1> removed{{
      {1.5, 8.0, 4, 1},
  }};
  const bool reconciled =
      document.set_source("monitor.cpu.percent", removed.data(),
                           removed.size(), &error) &&
      view.refresh(&error) && view.selection(&selected) ==
          PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK &&
      selected.datum_id == 4 && selection_count >= 1 &&
      last_selected_id == 4;

  const bool result = require(accessible, "publishes the accessible name") &&
      require(laid_out, "lays out the graph at a wide viewport") &&
      require(emitted, "emits validated graph render commands") &&
      require(initial_selection, "selects a valid initial sample") &&
      require(pointer_selected, "selects an area sample with the pointer") &&
      require(navigated, "supports pointer focus and keyboard sample navigation") &&
      require(replaced, "refresh retains selected sample identity") &&
      require(reconciled, "refresh reconciles a removed selected sample");
  if (commands != nullptr) plainroot_render_command_list_v2_destroy(commands);
  view.reset();
  plainroot_ui_context_destroy(context);
  return result;
}

bool test_long_histories_render_with_bounded_paths() {
  GraphDocument document;
  std::string error;
  if (!require(document.create(fixture("bounded-paths.graph.lua"), &error),
               ("loads long-path graph document: " + error).c_str()))
    return false;

  std::array<plainroot_graph_lua_sample_v1, 300> samples{};
  for (size_t index = 0; index < samples.size(); ++index) {
    const double x = static_cast<double>(index);
    const double y = 1.0 + 8.0 * x / static_cast<double>(samples.size() - 1);
    samples[index] = {x, y, static_cast<uint64_t>(index) + 1, 1};
  }
  const bool sources_set =
      document.set_source("monitor.area", samples.data(), samples.size(),
                          &error) &&
      document.set_source("monitor.line", samples.data(), samples.size(),
                          &error) &&
      document.set_source("monitor.bar", samples.data(), samples.size(),
                          &error);
  if (!require(sources_set, ("sets long graph sources: " + error).c_str()))
    return false;

  auto font = load_font();
  if (!require(!font.empty(), "finds a system font for long histories"))
    return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  auto *context = plainroot_ui_context_create_v1(&context_options);
  if (!require(context != nullptr, "creates a long-history UI context"))
    return false;

  static constexpr char name[] = "Long graph histories";
  static constexpr char description[] = "300 samples per series.";
  plainroot_toolkit_graph_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.document = document.native_handle();
  options.accessible_name_utf8 = name;
  options.accessible_name_length = sizeof(name) - 1;
  options.accessible_description_utf8 = description;
  options.accessible_description_length = sizeof(description) - 1;
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  plainroot::toolkit_graph::GraphView view;
  if (!require(plainroot::toolkit_graph::GraphView::create(
                   context, options, view, &error),
               ("creates long-history graph view: " + error).c_str())) {
    plainroot_ui_context_destroy(context);
    return false;
  }

  auto *root = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL,
                                          0.0F, 1.0F);
  const bool attached =
      root != nullptr && view.widget() != nullptr &&
      plainroot_ui_widget_add_child_v1(root, view.widget()) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_context_set_root_v1(context, root) == PLAINROOT_UI_RESULT_OK;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = 640.0F;
  bounds.height = 360.0F;
  const bool laid_out =
      attached && plainroot_ui_context_layout_v1(context, &bounds) ==
                      PLAINROOT_UI_RESULT_OK;
  auto *commands = plainroot_render_command_list_v2_create();
  const bool rendered =
      laid_out && commands != nullptr &&
      plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK &&
      plainroot_render_command_list_v2_count(commands) > 0 &&
      plainroot_render_command_list_v2_validate(commands) != 0;
  if (commands != nullptr)
    plainroot_render_command_list_v2_destroy(commands);
  view.reset();
  plainroot_ui_context_destroy(context);
  return require(attached, "attaches long-history graph") &&
         require(laid_out, "lays out 300 samples per series") &&
         require(rendered,
                 "renders area, line, and bar batches under path limits");
}

bool test_rejects_polar_chart() {
  GraphDocument document;
  std::string error;
  if (!require(document.create(fixture("monitor-polar.graph.lua"), &error),
               ("loads polar document: " + error).c_str()))
    return false;
  auto font = load_font();
  if (font.empty()) return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  auto *context = plainroot_ui_context_create_v1(&context_options);
  if (context == nullptr) return false;
  static constexpr char name[] = "Unsupported chart";
  static constexpr char description[] = "Test.";
  plainroot_toolkit_graph_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.document = document.native_handle();
  options.accessible_name_utf8 = name;
  options.accessible_name_length = sizeof(name) - 1;
  options.accessible_description_utf8 = description;
  options.accessible_description_length = sizeof(description) - 1;
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  plainroot_toolkit_graph_view *view = nullptr;
  const auto result = plainroot_toolkit_graph_view_create_v1(
      context, &options, &view, nullptr, 0);
  const bool rejected = result ==
                            PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UNSUPPORTED_CHART &&
                        view == nullptr;
  plainroot_ui_context_destroy(context);
  return require(rejected, "rejects unsupported polar documents explicitly");
}

}  // namespace

int main() {
  return test_live_cartesian_view() &&
                 test_long_histories_render_with_bounded_paths() &&
                 test_rejects_polar_chart()
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}

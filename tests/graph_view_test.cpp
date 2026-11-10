#include <plainroot/graph_lua/graph_lua.hpp>
#include <plainroot/render/render.h>
#include <plainroot/render/text.h>
#include <plainroot/toolkit_graph/graph_view.hpp>
#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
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

struct LinePathStats {
  size_t count = 0;
  size_t operations = 0;
  size_t moves = 0;
  size_t lines = 0;
  bool subpaths_valid = true;
};

LinePathStats inspect_line_paths(
    const plainroot_render_command_list_v2 *commands) {
  LinePathStats stats;
  if (commands == nullptr) {
    stats.subpaths_valid = false;
    return stats;
  }
  const size_t command_count = plainroot_render_command_list_v2_count(commands);
  for (size_t index = 0; index < command_count; ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command)) {
      stats.subpaths_valid = false;
      break;
    }
    if (command.base.type != PLAINROOT_RENDER_COMMAND_PATH_STROKE ||
        command.base.bar_count <= 2)
      continue;
    ++stats.count;
    stats.operations += command.base.bar_count;
    size_t move_count = 0;
    size_t line_count = 0;
    for (size_t operation = 0; operation < command.base.bar_count;
         ++operation) {
      const auto verb = static_cast<uint32_t>(
          command.base.spectrum[operation * 7]);
      move_count += verb == PLAINROOT_RENDER_PATH_MOVE_TO ? 1 : 0;
      line_count += verb == PLAINROOT_RENDER_PATH_LINE_TO ? 1 : 0;
    }
    stats.moves += move_count;
    stats.lines += line_count;
    if (move_count == 0 || line_count + move_count != command.base.bar_count)
      stats.subpaths_valid = false;
  }
  return stats;
}

size_t focus_ring_edge_count(
    const plainroot_render_command_list_v2 *commands,
    const plainroot_ui_rect_v1 &bounds) {
  const std::array<std::array<double, 4>, 4> expected{{
      {bounds.x + 1.0, bounds.y + 1.0, bounds.width - 2.0, 2.0},
      {bounds.x + bounds.width - 3.0, bounds.y + 1.0, 2.0,
       bounds.height - 2.0},
      {bounds.x + 1.0, bounds.y + bounds.height - 3.0,
       bounds.width - 2.0, 2.0},
      {bounds.x + 1.0, bounds.y + 1.0, 2.0, bounds.height - 2.0},
  }};
  std::array<bool, 4> matched{};
  const auto close = [](float actual, double wanted) {
    return std::abs(static_cast<double>(actual) - wanted) < 0.01;
  };
  for (size_t index = 0;
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_PATH_STROKE ||
        command.base.bar_count != 2)
      continue;
    for (size_t edge = 0; edge < expected.size(); ++edge) {
      if (!matched[edge] && close(command.base.x, expected[edge][0]) &&
          close(command.base.y, expected[edge][1]) &&
          close(command.base.width, expected[edge][2]) &&
          close(command.base.height, expected[edge][3])) {
        matched[edge] = true;
        break;
      }
    }
  }
  return static_cast<size_t>(std::count(matched.begin(), matched.end(), true));
}

int selection_count = 0;
uint64_t last_selected_id = 0;

void selection_changed(void *, const char *, size_t, uint64_t datum_id,
                       double, double) {
  ++selection_count;
  last_selected_id = datum_id;
}

int format_long_y_tick(void *, uint32_t axis, double, char *output,
                       size_t output_capacity, size_t *output_length) {
  if (output == nullptr || output_length == nullptr) return 0;
  const std::string_view label =
      axis == PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_Y ? "54.4 MiB/s" : "Now";
  if (label.size() > output_capacity) return 0;
  std::memcpy(output, label.data(), label.size());
  *output_length = label.size();
  return 1;
}

int format_rtl_numeric_tick(void *, uint32_t axis, double, char *output,
                            size_t output_capacity, size_t *output_length) {
  static constexpr char x_label[] = "-\xD9\xA5m";
  static constexpr char y_label[] = "\xD9\xA5 MiB/s";
  const std::string_view label =
      axis == PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_X ? x_label : y_label;
  if (output == nullptr || output_length == nullptr ||
      label.size() >= output_capacity)
    return 0;
  std::memcpy(output, label.data(), label.size());
  output[label.size()] = '\0';
  *output_length = label.size();
  return 1;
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

  plainroot_ui_event_v1 tab_down{};
  tab_down.struct_size = sizeof(tab_down);
  tab_down.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  tab_down.key = PLAINROOT_UI_KEY_TAB;
  const bool tab_pressed = plainroot_ui_context_handle_event_v1(
      context, &tab_down) == PLAINROOT_UI_RESULT_OK;
  plainroot_ui_event_v1 tab_up = tab_down;
  tab_up.type = PLAINROOT_UI_EVENT_KEY_UP;
  const bool tab_released = tab_pressed &&
      plainroot_ui_context_handle_event_v1(context, &tab_up) ==
          PLAINROOT_UI_RESULT_OK;
  plainroot_ui_accessibility_info_v1 focused_accessibility{};
  focused_accessibility.struct_size = sizeof(focused_accessibility);
  const bool keyboard_focused = tab_released &&
      plainroot_ui_widget_accessibility_v1(view.widget(),
                                           &focused_accessibility) ==
          PLAINROOT_UI_RESULT_OK &&
      (focused_accessibility.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
  if (commands != nullptr)
    plainroot_render_command_list_v2_clear(commands);
  const bool focused_emitted = keyboard_focused && commands != nullptr &&
      plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK &&
      plainroot_render_command_list_v2_validate(commands) != 0;
  const size_t focused_edges = focus_ring_edge_count(commands, bounds);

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
      require(keyboard_focused, "receives keyboard focus through Tab") &&
      require(focused_emitted && focused_edges == 4,
              "renders the focus ring immediately after Tab focus") &&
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
  const auto connected_paths = inspect_line_paths(commands);

  auto samples_with_gaps = samples;
  samples_with_gaps[100].valid = 0;
  samples_with_gaps[200].valid = 0;
  const bool gaps_refreshed =
      document.set_source("monitor.line", samples_with_gaps.data(),
                          samples_with_gaps.size(), &error) &&
      view.refresh(&error);
  const bool gaps_laid_out =
      gaps_refreshed &&
      plainroot_ui_context_layout_v1(context, &bounds) ==
          PLAINROOT_UI_RESULT_OK;
  if (commands != nullptr) {
    plainroot_render_command_list_v2_destroy(commands);
    commands = nullptr;
  }
  auto *gap_commands = plainroot_render_command_list_v2_create();
  const bool gap_rendered =
      gaps_laid_out && gap_commands != nullptr &&
      plainroot_ui_context_emit_v1(context, gap_commands) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_render_command_list_v2_validate(gap_commands) != 0;
  const auto gap_paths = inspect_line_paths(gap_commands);
  if (!gap_rendered || gap_paths.count != 3 ||
      gap_paths.operations != 300 || gap_paths.moves != 5 ||
      gap_paths.lines != 295 || !gap_paths.subpaths_valid)
    std::fprintf(stderr,
                 "gapped line stats: laid_out=%u rendered=%u paths=%zu "
                 "operations=%zu moves=%zu lines=%zu valid=%u (%s)\n",
                 gaps_laid_out ? 1U : 0U, gap_rendered ? 1U : 0U,
                 gap_paths.count, gap_paths.operations, gap_paths.moves,
                 gap_paths.lines, gap_paths.subpaths_valid ? 1U : 0U,
                 error.c_str());
  if (gap_commands != nullptr)
    plainroot_render_command_list_v2_destroy(gap_commands);
  view.reset();
  plainroot_ui_context_destroy(context);
  return require(attached, "attaches long-history graph") &&
         require(laid_out, "lays out 300 samples per series") &&
         require(rendered,
                 "renders area, line, and bar batches under path limits") &&
         require(connected_paths.count == 3 &&
                     connected_paths.operations == 302,
                 "batches 300 line samples into three connected paths") &&
         require(connected_paths.subpaths_valid &&
                     connected_paths.moves == 3 &&
                     connected_paths.lines == 299,
                 "keeps connected line paths within each operation batch") &&
         require(gap_rendered && gap_paths.count == 3 &&
                     gap_paths.operations == 300 && gap_paths.moves == 5 &&
                     gap_paths.lines == 295,
                 "keeps invalid-sample gaps separate in bounded paths") &&
         require(gap_paths.subpaths_valid,
                 "emits valid disconnected subpaths around gaps");
}

bool test_y_axis_labels_fit_compact_viewport() {
  GraphDocument document;
  std::string error;
  if (!require(document.create(fixture("monitor.graph.lua"), &error),
               ("loads compact graph document: " + error).c_str()))
    return false;
  const std::array<plainroot_graph_lua_sample_v1, 3> samples{{
      {0.0, 0.0, 1, 1}, {1.0, 5.0, 2, 1}, {2.0, 10.0, 3, 1},
  }};
  if (!require(document.set_source("monitor.cpu.percent", samples.data(),
                                   samples.size(), &error),
               ("sets compact graph source: " + error).c_str()))
    return false;

  auto font = load_font();
  if (!require(!font.empty(), "finds a system font for compact labels"))
    return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  context_options.language = "en";
  auto *context = plainroot_ui_context_create_v1(&context_options);
  if (!require(context != nullptr, "creates compact graph UI context"))
    return false;

  plainroot_render_text_context_options_v1 text_options{};
  text_options.struct_size = sizeof(text_options);
  text_options.font_data = font.data();
  text_options.font_data_size = font.size();
  auto *text_context = plainroot_render_text_context_create_v1(&text_options);
  if (!require(text_context != nullptr, "creates compact graph text context")) {
    plainroot_ui_context_destroy(context);
    return false;
  }

  static constexpr char name[] = "Network receive rate";
  static constexpr char description[] = "Compact graph label layout test.";
  plainroot_toolkit_graph_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.document = document.native_handle();
  options.text_context = text_context;
  options.accessible_name_utf8 = name;
  options.accessible_name_length = sizeof(name) - 1;
  options.accessible_description_utf8 = description;
  options.accessible_description_length = sizeof(description) - 1;
  options.language_utf8 = "en";
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.minimum_width = 280.0F;
  options.minimum_height = 220.0F;
  options.format_tick = format_long_y_tick;

  plainroot::toolkit_graph::GraphView view;
  if (!require(plainroot::toolkit_graph::GraphView::create(
                   context, options, view, &error),
               ("creates compact graph view: " + error).c_str())) {
    plainroot_render_text_context_destroy(text_context);
    plainroot_ui_context_destroy(context);
    return false;
  }
  auto *root = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  const bool attached = root != nullptr && view.widget() != nullptr &&
      plainroot_ui_widget_add_child_v1(root, view.widget()) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_context_set_root_v1(context, root) == PLAINROOT_UI_RESULT_OK;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = 280.0F;
  bounds.height = 220.0F;
  const bool laid_out = attached &&
      plainroot_ui_context_layout_v1(context, &bounds) == PLAINROOT_UI_RESULT_OK;
  auto *commands = plainroot_render_command_list_v2_create();
  const bool emitted = laid_out && commands != nullptr &&
      plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK;

  bool labels_fit = emitted;
  size_t y_label_count = 0;
  if (emitted) {
    const size_t count = plainroot_render_command_list_v2_count(commands);
    for (size_t index = 0; index < count; ++index) {
      plainroot_render_command_v2 command{};
      command.struct_size = sizeof(command);
      if (!plainroot_render_command_list_v2_get(commands, index, &command)) {
        labels_fit = false;
        break;
      }
      if (command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
          command.layout == nullptr)
        continue;
      uint32_t text_length = 0;
      const char *text =
          plainroot_render_text_layout_utf8(command.layout, &text_length);
      if (text == nullptr ||
          std::string_view(text, text_length) != "54.4 MiB/s")
        continue;
      ++y_label_count;
      plainroot_render_text_metrics_v1 metrics{};
      metrics.struct_size = sizeof(metrics);
      if (!plainroot_render_text_layout_metrics_v1(command.layout, &metrics) ||
          command.base.x < bounds.x ||
          static_cast<double>(command.base.x) + metrics.advance_x >
              static_cast<double>(bounds.x + bounds.width))
        labels_fit = false;
    }
  }

  if (commands != nullptr) plainroot_render_command_list_v2_destroy(commands);
  view.reset();
  plainroot_render_text_context_destroy(text_context);
  plainroot_ui_context_destroy(context);
  return require(attached, "attaches compact graph view") &&
         require(laid_out, "lays out graph at its 280x220 minimum size") &&
         require(emitted, "emits compact graph text commands") &&
         require(y_label_count > 0, "renders unit-bearing Y-axis labels") &&
         require(labels_fit, "keeps full Y-axis labels inside the viewport");
}

bool test_rtl_numeric_ticks_keep_ltr_order() {
  GraphDocument document;
  std::string error;
  if (!require(document.create(fixture("monitor.graph.lua"), &error),
               ("loads RTL tick graph: " + error).c_str()))
    return false;
  const std::array<plainroot_graph_lua_sample_v1, 3> samples{{
      {0.0, 0.0, 1, 1}, {1.0, 5.0, 2, 1}, {2.0, 10.0, 3, 1},
  }};
  if (!require(document.set_source("monitor.cpu.percent", samples.data(),
                                   samples.size(), &error),
               ("sets RTL tick samples: " + error).c_str()))
    return false;

  auto font = load_font();
  if (!require(!font.empty(), "finds a font for RTL tick labels")) return false;
  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_RTL;
  context_options.language = "ar";
  auto *context = plainroot_ui_context_create_v1(&context_options);
  if (!require(context != nullptr, "creates an RTL UI context")) return false;

  plainroot_render_text_context_options_v1 text_options{};
  text_options.struct_size = sizeof(text_options);
  text_options.font_data = font.data();
  text_options.font_data_size = font.size();
  auto *text_context = plainroot_render_text_context_create_v1(&text_options);
  if (!require(text_context != nullptr, "creates an RTL graph text context")) {
    plainroot_ui_context_destroy(context);
    return false;
  }

  static constexpr char name[] = "CPU history";
  static constexpr char description[] = "RTL numeric axis label test.";
  plainroot_toolkit_graph_view_options_v1 options{};
  options.struct_size = sizeof(options);
  options.document = document.native_handle();
  options.text_context = text_context;
  options.accessible_name_utf8 = name;
  options.accessible_name_length = sizeof(name) - 1;
  options.accessible_description_utf8 = description;
  options.accessible_description_length = sizeof(description) - 1;
  options.language_utf8 = "ar";
  options.text_direction = PLAINROOT_UI_TEXT_RTL;
  options.minimum_width = 280.0F;
  options.minimum_height = 220.0F;
  options.format_tick = format_rtl_numeric_tick;

  plainroot::toolkit_graph::GraphView view;
  if (!require(plainroot::toolkit_graph::GraphView::create(
                   context, options, view, &error),
               ("creates RTL graph view: " + error).c_str())) {
    plainroot_render_text_context_destroy(text_context);
    plainroot_ui_context_destroy(context);
    return false;
  }
  auto *root = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  const bool attached = root != nullptr && view.widget() != nullptr &&
      plainroot_ui_widget_add_child_v1(root, view.widget()) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_context_set_root_v1(context, root) == PLAINROOT_UI_RESULT_OK;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.width = 420.0F;
  bounds.height = 300.0F;
  const bool laid_out = attached &&
      plainroot_ui_context_layout_v1(context, &bounds) == PLAINROOT_UI_RESULT_OK;
  auto *commands = plainroot_render_command_list_v2_create();
  const bool emitted = laid_out && commands != nullptr &&
      plainroot_ui_context_emit_v1(context, commands) == PLAINROOT_UI_RESULT_OK;

  struct Extent {
    float left = std::numeric_limits<float>::infinity();
    float right = -std::numeric_limits<float>::infinity();
    bool found = false;
    float center() const { return (left + right) * 0.5F; }
  };
  std::array<Extent, 3> x_label_glyphs{};
  bool found_numeric_tick = false;
  if (emitted) {
    const auto count = plainroot_render_command_list_v2_count(commands);
    for (size_t index = 0; index < count; ++index) {
      plainroot_render_command_v2 command{};
      command.struct_size = sizeof(command);
      if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
          command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
          command.layout == nullptr)
        continue;
      uint32_t text_length = 0;
      const char *text =
          plainroot_render_text_layout_utf8(command.layout, &text_length);
      static constexpr char expected[] = "-\xD9\xA5m";
      if (text == nullptr ||
          std::string_view(text, text_length) !=
              std::string_view(expected, sizeof(expected) - 1))
        continue;
      found_numeric_tick = true;
      for (size_t glyph_index = 0;
           glyph_index < plainroot_render_text_layout_glyph_count(
                             command.layout);
           ++glyph_index) {
        plainroot_render_text_glyph_v1 glyph{};
        glyph.struct_size = sizeof(glyph);
        if (!plainroot_render_text_layout_glyph_v1(command.layout, glyph_index,
                                                    &glyph))
          continue;
        const size_t cluster = glyph.cluster == 0 ? 0
                             : glyph.cluster == 1 ? 1
                             : glyph.cluster == 3 ? 2
                                                  : 3;
        if (cluster >= x_label_glyphs.size()) continue;
        auto &extent = x_label_glyphs[cluster];
        const float end = glyph.x + glyph.advance_x;
        extent.left = std::min(extent.left, std::min(glyph.x, end));
        extent.right = std::max(extent.right, std::max(glyph.x, end));
        extent.found = true;
      }
    }
  }
  const bool correct_order = std::all_of(
      x_label_glyphs.begin(), x_label_glyphs.end(),
      [](const Extent &extent) { return extent.found; }) &&
      x_label_glyphs[0].center() < x_label_glyphs[1].center() &&
      x_label_glyphs[1].center() < x_label_glyphs[2].center();

  if (commands != nullptr) plainroot_render_command_list_v2_destroy(commands);
  view.reset();
  plainroot_render_text_context_destroy(text_context);
  plainroot_ui_context_destroy(context);
  return require(attached, "attaches the RTL graph view") &&
         require(laid_out, "lays out the RTL graph") &&
         require(emitted, "emits RTL graph tick labels") &&
         require(found_numeric_tick, "renders the negative Arabic numeral tick") &&
         require(correct_order,
                 "keeps negative sign, Arabic digits, and Latin unit left-to-right");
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
                 test_y_axis_labels_fit_compact_viewport() &&
                 test_rtl_numeric_ticks_keep_ltr_order() &&
                 test_rejects_polar_chart()
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
}

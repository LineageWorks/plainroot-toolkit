#include <plainroot/graph/graph.hpp>
#include <plainroot/render/canvas.hpp>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using plainroot::graph::CartesianTransform;
using plainroot::graph::Geometry;
using plainroot::graph::Layer;
using plainroot::graph::Sample;
using plainroot::graph::Scale;
using plainroot::graph::ScaleType;
using plainroot::render::Canvas2D;
using plainroot::render::Color;
using plainroot::render::Point;
using plainroot::render::Rect;

constexpr std::size_t curve_sample_count = 49;
constexpr std::size_t marker_sample_count = 13;
constexpr std::uint64_t curve_layer_id = 1;
constexpr std::uint64_t marker_layer_id = 2;
constexpr std::uint64_t first_datum_id = 1000;

struct CachedText {
  std::string text;
  plainroot_render_text_layout *layout = nullptr;
  plainroot_render_text_metrics_v1 metrics{};
};

struct GraphFrame {
  CartesianTransform transform{};
  std::array<double, PLAINROOT_GRAPH_MAX_TICKS_V1> x_ticks{};
  std::array<double, PLAINROOT_GRAPH_MAX_TICKS_V1> y_ticks{};
  std::uint32_t x_tick_count = 0;
  std::uint32_t y_tick_count = 0;
};

struct Demo {
  plainroot_toolkit_application *application = nullptr;
  plainroot_toolkit_window *window = nullptr;
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *graph_widget = nullptr;
  plainroot_ui_widget *selection_label = nullptr;
  plainroot_render_text_context *text_context = nullptr;
  std::array<Sample, curve_sample_count> curve_samples{};
  std::array<Sample, marker_sample_count> marker_samples{};
  std::array<Geometry, curve_sample_count + marker_sample_count>
      data_geometry{};
  std::array<Geometry, 2 * PLAINROOT_GRAPH_MAX_TICKS_V1> grid_geometry{};
  std::array<Geometry, 2> axis_geometry{};
  std::array<Geometry, marker_sample_count> hit_geometry{};
  std::vector<CachedText> text_cache;
  std::uint32_t data_geometry_count = 0;
  std::uint32_t grid_geometry_count = 0;
  std::uint32_t axis_geometry_count = 0;
  std::uint32_t hit_geometry_count = 0;
  std::uint64_t selected_datum_id = first_datum_id;
  bool focused = false;
};

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

Color theme_color(const plainroot_ui_theme_v1 *theme, std::uint32_t role,
                  float alpha = 1.0F) {
  if (theme == nullptr)
    return {0.2F, 0.4F, 0.8F, alpha};
  return {theme->colors[role][0], theme->colors[role][1],
          theme->colors[role][2], theme->colors[role][3] * alpha};
}

CachedText *text_layout(Demo *demo, std::string_view text) {
  if (demo == nullptr || demo->text_context == nullptr ||
      text.size() > std::numeric_limits<std::uint32_t>::max())
    return nullptr;
  for (auto &cached : demo->text_cache) {
    if (cached.text == text)
      return &cached;
  }

  plainroot_render_text_layout_options_v1 options{};
  options.struct_size = sizeof(options);
  options.utf8 = text.data();
  options.utf8_length = static_cast<std::uint32_t>(text.size());
  options.font_size = 12.0F;
  options.direction = PLAINROOT_RENDER_TEXT_LTR;
  options.language = "en";
  auto *layout =
      plainroot_render_text_layout_create_v1(demo->text_context, &options);
  if (layout == nullptr)
    return nullptr;

  plainroot_render_text_metrics_v1 metrics{};
  metrics.struct_size = sizeof(metrics);
  if (!plainroot_render_text_layout_metrics_v1(layout, &metrics)) {
    plainroot_render_text_layout_destroy(layout);
    return nullptr;
  }

  try {
    demo->text_cache.push_back({std::string(text), layout, metrics});
  } catch (...) {
    plainroot_render_text_layout_destroy(layout);
    return nullptr;
  }
  return &demo->text_cache.back();
}

bool draw_label(Canvas2D &canvas, Demo *demo, std::string_view text,
                double center_x, double baseline_y, Color color) {
  auto *cached = text_layout(demo, text);
  if (cached == nullptr)
    return false;
  return canvas.draw_text_layout(
      cached->layout,
      {center_x - static_cast<double>(cached->metrics.advance_x) * 0.5,
       baseline_y},
      color);
}

bool draw_value_label(Canvas2D &canvas, Demo *demo, std::string_view text,
                      double right_x, double baseline_y, Color color) {
  auto *cached = text_layout(demo, text);
  if (cached == nullptr)
    return false;
  return canvas.draw_text_layout(
      cached->layout,
      {right_x - static_cast<double>(cached->metrics.advance_x), baseline_y},
      color);
}

void initialize_samples(Demo *demo) {
  for (std::size_t i = 0; i < demo->curve_samples.size(); ++i) {
    const double x = -6.0 + 12.0 * static_cast<double>(i) /
                                static_cast<double>(curve_sample_count - 1);
    demo->curve_samples[i] = {x, std::sin(x), first_datum_id + i, 1};
  }
  for (std::size_t i = 0; i < demo->marker_samples.size(); ++i) {
    const std::size_t sample_index = i * 4;
    demo->marker_samples[i] = demo->curve_samples[sample_index];
  }
  demo->selected_datum_id =
      demo->marker_samples[marker_sample_count / 2].datum_id;
}

bool prepare_graph(Demo *demo, Rect plot, GraphFrame *frame) {
  if (demo == nullptr || frame == nullptr || plot.width < 32.0 ||
      plot.height < 32.0)
    return false;

  frame->transform.x = {ScaleType::linear, -6.0, 6.0, plot.x,
                        plot.x + plot.width};
  frame->transform.y = {ScaleType::linear, -1.0, 1.0, plot.y + plot.height,
                        plot.y};
  std::array<double, curve_sample_count> y_values{};
  for (std::size_t i = 0; i < demo->curve_samples.size(); ++i)
    y_values[i] = demo->curve_samples[i].y;
  if (frame->transform.y.fit_values(y_values, 0.12) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;

  const std::array<Layer, 2> layers{{
      {sizeof(plainroot_graph_layer_v1), PLAINROOT_GRAPH_LAYER_LINE,
       curve_layer_id, demo->curve_samples.data(),
       static_cast<std::uint32_t>(demo->curve_samples.size()), 0.0, 0.0, 0.0},
      {sizeof(plainroot_graph_layer_v1), PLAINROOT_GRAPH_LAYER_SCATTER,
       marker_layer_id, demo->marker_samples.data(),
       static_cast<std::uint32_t>(demo->marker_samples.size()), 0.0, 0.0, 4.5},
  }};
  if (plainroot::graph::layout_cartesian(
          frame->transform, layers, demo->data_geometry,
          &demo->data_geometry_count) != PLAINROOT_GRAPH_RESULT_OK)
    return false;

  demo->hit_geometry_count = 0;
  for (std::uint32_t i = 0; i < demo->data_geometry_count; ++i) {
    if (demo->data_geometry[i].type != PLAINROOT_GRAPH_GEOMETRY_SCATTER_POINT)
      continue;
    if (demo->hit_geometry_count >= demo->hit_geometry.size())
      return false;
    demo->hit_geometry[demo->hit_geometry_count++] = demo->data_geometry[i];
  }

  const auto x_max_ticks = static_cast<std::uint32_t>(
      std::clamp(static_cast<int>(plot.width / 76.0), 4, 8));
  const auto y_max_ticks = static_cast<std::uint32_t>(
      std::clamp(static_cast<int>(plot.height / 58.0), 3, 6));
  if (frame->transform.x.ticks(x_max_ticks, frame->x_ticks,
                               &frame->x_tick_count) !=
          PLAINROOT_GRAPH_RESULT_OK ||
      frame->transform.y.ticks(y_max_ticks, frame->y_ticks,
                               &frame->y_tick_count) !=
          PLAINROOT_GRAPH_RESULT_OK)
    return false;

  if (plainroot::graph::cartesian_grid(
          frame->transform,
          std::span<const double>(frame->x_ticks.data(), frame->x_tick_count),
          std::span<const double>(frame->y_ticks.data(), frame->y_tick_count),
          true, true, demo->grid_geometry,
          &demo->grid_geometry_count) != PLAINROOT_GRAPH_RESULT_OK)
    return false;
  if (plainroot::graph::cartesian_axes(frame->transform, demo->axis_geometry,
                                       &demo->axis_geometry_count) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;
  return true;
}

int draw_graph(void *user_data, const plainroot_ui_rect_v1 *widget_bounds,
               const plainroot_ui_theme_v1 *theme,
               plainroot_render_command_list_v2 *commands) {
  auto *demo = static_cast<Demo *>(user_data);
  if (demo == nullptr || widget_bounds == nullptr || commands == nullptr)
    return false;

  const Rect bounds{widget_bounds->x, widget_bounds->y, widget_bounds->width,
                    widget_bounds->height};
  Canvas2D canvas(commands, bounds);
  if (!canvas.ok())
    return false;

  const Color surface = theme_color(theme, PLAINROOT_UI_COLOR_SURFACE);
  const Color subtle = theme_color(theme, PLAINROOT_UI_COLOR_SURFACE_VARIANT);
  const Color secondary = theme_color(theme, PLAINROOT_UI_COLOR_TEXT_SECONDARY);
  const Color accent = theme_color(theme, PLAINROOT_UI_COLOR_ACCENT);
  const Color focus = theme_color(theme, PLAINROOT_UI_COLOR_FOCUS);
  const float radius = theme == nullptr ? 16.0F : theme->control_radius;
  if (!canvas.fill_rect(bounds, surface, radius))
    return false;

  const double compact = bounds.width < 480.0 ? 1.0 : 0.0;
  const double left_margin = compact ? 48.0 : 58.0;
  const double right_margin = compact ? 16.0 : 24.0;
  const double top_margin = 18.0;
  const double bottom_margin = compact ? 38.0 : 42.0;
  const Rect plot{bounds.x + left_margin, bounds.y + top_margin,
                  std::max(0.0, bounds.width - left_margin - right_margin),
                  std::max(0.0, bounds.height - top_margin - bottom_margin)};
  GraphFrame frame;
  if (!prepare_graph(demo, plot, &frame))
    return false;

  const float grid_width = bounds.width < 480.0 ? 1.0F : 1.25F;
  for (std::uint32_t i = 0; i < demo->grid_geometry_count; ++i) {
    const auto &line = demo->grid_geometry[i];
    if (!canvas.stroke_line(
            {line.points[0], line.points[1]}, {line.points[2], line.points[3]},
            {subtle.red, subtle.green, subtle.blue, subtle.alpha * 0.72F},
            grid_width))
      return false;
  }

  for (std::uint32_t i = 0; i < demo->data_geometry_count; ++i) {
    const auto &shape = demo->data_geometry[i];
    if (shape.type == PLAINROOT_GRAPH_GEOMETRY_LINE_SEGMENT) {
      if (!canvas.stroke_line({shape.points[0], shape.points[1]},
                              {shape.points[2], shape.points[3]}, accent, 2.5F))
        return false;
    }
  }

  for (std::uint32_t i = 0; i < demo->axis_geometry_count; ++i) {
    const auto &axis = demo->axis_geometry[i];
    if (!canvas.stroke_line({axis.points[0], axis.points[1]},
                            {axis.points[2], axis.points[3]}, secondary, 1.75F))
      return false;
  }

  for (std::uint32_t i = 0; i < demo->hit_geometry_count; ++i) {
    const auto &point = demo->hit_geometry[i];
    const double center_x = point.points[0];
    const double center_y = point.points[1];
    const bool selected = point.datum_id == demo->selected_datum_id;
    const double radius_px = selected ? point.radius + 3.5 : point.radius;
    const Color marker_color = selected ? focus : accent;
    if (!canvas.fill_ellipse({center_x - radius_px, center_y - radius_px,
                              radius_px * 2.0, radius_px * 2.0},
                             selected ? surface : marker_color))
      return false;
    if (selected &&
        !canvas.fill_ellipse({center_x - point.radius, center_y - point.radius,
                              point.radius * 2.0, point.radius * 2.0},
                             marker_color))
      return false;
  }

  const double label_font_height = 12.0;
  for (std::uint32_t i = 0; i < frame.x_tick_count; ++i) {
    double x = 0.0;
    if (frame.transform.x.map(frame.x_ticks[i], &x) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return false;
    char label[32]{};
    std::snprintf(label, sizeof(label), "%.2g", frame.x_ticks[i]);
    auto *cached = text_layout(demo, label);
    if (cached == nullptr)
      return false;
    const double label_width = cached->metrics.advance_x;
    if (label_width > plot.width)
      continue;
    const double label_center = std::clamp(
        x, plot.x + label_width * 0.5,
        plot.x + plot.width - label_width * 0.5);
    const double baseline =
        plot.y + plot.height + 14.0 +
        std::max(label_font_height,
                 static_cast<double>(cached->metrics.ascent));
    if (!draw_label(canvas, demo, label, label_center, baseline, secondary))
      return false;
  }

  for (std::uint32_t i = 0; i < frame.y_tick_count; ++i) {
    double y = 0.0;
    if (frame.transform.y.map(frame.y_ticks[i], &y) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return false;
    char label[32]{};
    std::snprintf(label, sizeof(label), "%.2g", frame.y_ticks[i]);
    auto *cached = text_layout(demo, label);
    if (cached == nullptr)
      return false;
    const double baseline = y + (static_cast<double>(cached->metrics.ascent) -
                                 static_cast<double>(cached->metrics.descent)) *
                                    0.5;
    if (!draw_value_label(canvas, demo, label, plot.x - 8.0, baseline,
                          secondary))
      return false;
  }

  if (demo->focused) {
    const Color focus_ring = theme_color(theme, PLAINROOT_UI_COLOR_FOCUS);
    const double inset = 3.0;
    const Point top_left{bounds.x + inset, bounds.y + inset};
    const Point top_right{bounds.x + bounds.width - inset, bounds.y + inset};
    const Point bottom_left{bounds.x + inset, bounds.y + bounds.height - inset};
    const Point bottom_right{bounds.x + bounds.width - inset,
                             bounds.y + bounds.height - inset};
    if (!canvas.stroke_line(top_left, top_right, focus_ring, 2.0F) ||
        !canvas.stroke_line(top_right, bottom_right, focus_ring, 2.0F) ||
        !canvas.stroke_line(bottom_right, bottom_left, focus_ring, 2.0F) ||
        !canvas.stroke_line(bottom_left, top_left, focus_ring, 2.0F))
      return false;
  }

  return canvas.finish();
}

void update_selection(Demo *demo, std::uint64_t datum_id) {
  if (demo == nullptr || datum_id < first_datum_id ||
      datum_id >= first_datum_id + curve_sample_count)
    return;
  demo->selected_datum_id = datum_id;
  const auto index = static_cast<std::size_t>(datum_id - first_datum_id);
  char value[96]{};
  std::snprintf(value, sizeof(value), "Selected sample: x = %.2f, y = %.3f",
                demo->curve_samples[index].x, demo->curve_samples[index].y);
  if (demo->selection_label != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        demo->selection_label, value,
        static_cast<std::uint32_t>(std::char_traits<char>::length(value)));
  if (demo->graph_widget != nullptr) {
    char description[192]{};
    std::snprintf(
        description, sizeof(description),
        "Interactive sine graph. Selected sample x is %.2f and y is %.3f. "
        "Use left and right arrows to move between samples.",
        demo->curve_samples[index].x, demo->curve_samples[index].y);
    (void)plainroot_ui_widget_set_accessible_description_v1(
        demo->graph_widget, description,
        static_cast<std::uint32_t>(
            std::char_traits<char>::length(description)));
  }
}

plainroot_ui_result_v1 handle_graph_input(void *user_data,
                                          plainroot_ui_widget *,
                                          const plainroot_ui_event_v1 *event,
                                          std::uint8_t *handled) {
  auto *demo = static_cast<Demo *>(user_data);
  if (demo == nullptr || event == nullptr || handled == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  *handled = 0;

  if (event->type == PLAINROOT_UI_EVENT_FOCUS_LOST) {
    demo->focused = false;
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN) {
    std::size_t current = marker_sample_count / 2;
    for (std::size_t i = 0; i < demo->marker_samples.size(); ++i) {
      if (demo->marker_samples[i].datum_id == demo->selected_datum_id) {
        current = i;
        break;
      }
    }
    std::size_t next = current;
    if (event->key == PLAINROOT_UI_KEY_LEFT)
      next = current == 0 ? marker_sample_count - 1 : current - 1;
    else if (event->key == PLAINROOT_UI_KEY_RIGHT)
      next = (current + 1) % marker_sample_count;
    else if (event->key == PLAINROOT_UI_KEY_HOME)
      next = 0;
    else if (event->key == PLAINROOT_UI_KEY_END)
      next = marker_sample_count - 1;
    else
      return PLAINROOT_UI_RESULT_OK;
    demo->focused = true;
    update_selection(demo, demo->marker_samples[next].datum_id);
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }

  if (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN) {
    demo->focused = true;
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type != PLAINROOT_UI_EVENT_POINTER_UP)
    return PLAINROOT_UI_RESULT_OK;

  plainroot_graph_hit_result_v1 hit{};
  hit.struct_size = sizeof(hit);
  const auto result = plainroot::graph::hit_test(
      std::span<const Geometry>(demo->hit_geometry.data(),
                                demo->hit_geometry_count),
      event->x, event->y, 8.0, &hit);
  if (result == PLAINROOT_GRAPH_RESULT_OK) {
    demo->focused = true;
    update_selection(demo, hit.datum_id);
  }
  *handled = 1;
  return PLAINROOT_UI_RESULT_OK;
}

bool build_ui(Demo *demo) {
  auto *root = plainroot_ui_padding_create_v1(demo->context, 20.0F, 20.0F,
                                              20.0F, 20.0F, 1.0F);
  auto *page = plainroot_ui_box_create_v1(
      demo->context, PLAINROOT_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  static constexpr char title_text[] = "Interactive graph";
  static constexpr char description_text[] =
      "Select a sample with the pointer or arrow keys."
      " The graph layout is provided by plainroot-graph.";
  static constexpr char initial_selection[] =
      "Select a point to inspect its coordinates.";
  static constexpr char accessible_name[] = "Interactive sine graph";
  static constexpr char accessible_description[] =
      "Use left and right arrows to move between samples, or click a point.";
  auto *title = plainroot_ui_label_create_v1(
      demo->context, title_text, sizeof(title_text) - 1,
      PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  auto *description = plainroot_ui_rich_text_create_v1(
      demo->context, 0.0F, 0.0F);
  demo->selection_label = plainroot_ui_label_create_v1(
      demo->context, initial_selection, sizeof(initial_selection) - 1,
      PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  demo->graph_widget = plainroot_ui_box_create_v1(
      demo->context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);

  if (root == nullptr || page == nullptr || title == nullptr ||
      description == nullptr || demo->selection_label == nullptr ||
      demo->graph_widget == nullptr)
    return false;
  if (plainroot_ui_widget_set_surface_color_role_v1(
          root, PLAINROOT_UI_COLOR_CANVAS) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          title, PLAINROOT_UI_LABEL_HEADLINE_SMALL) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_rich_text_append_v1(
          description, description_text, sizeof(description_text) - 1,
          PLAINROOT_UI_COLOR_TEXT_SECONDARY, 0, nullptr, 0, nullptr, nullptr) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          demo->graph_widget, 0.0F, 260.0F) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          demo->graph_widget, accessible_name, sizeof(accessible_name) - 1) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(
          demo->graph_widget, accessible_description,
          sizeof(accessible_description) - 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          demo->graph_widget, draw_graph, demo) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(
          demo->graph_widget, handle_graph_input, nullptr, nullptr, demo) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(root, page) || !add_child(page, title) ||
      !add_child(page, description) || !add_child(page, demo->graph_widget) ||
      !add_child(page, demo->selection_label) ||
      plainroot_ui_context_set_root_v1(demo->context, root) !=
          PLAINROOT_UI_RESULT_OK)
    return false;

  update_selection(demo, demo->selected_datum_id);
  return true;
}

void cleanup(Demo *demo) {
  if (demo == nullptr)
    return;
  if (demo->window != nullptr) {
    (void)plainroot_toolkit_window_destroy(demo->window);
    demo->window = nullptr;
  }
  if (demo->application != nullptr) {
    plainroot_toolkit_application_destroy(demo->application);
    demo->application = nullptr;
  }
  for (auto &cached : demo->text_cache) {
    if (cached.layout != nullptr)
      plainroot_render_text_layout_destroy(cached.layout);
  }
  demo->text_cache.clear();
  if (demo->text_context != nullptr) {
    plainroot_render_text_context_destroy(demo->text_context);
    demo->text_context = nullptr;
  }
  if (demo->context != nullptr) {
    plainroot_ui_context_destroy(demo->context);
    demo->context = nullptr;
  }
}

bool create_context_and_text(Demo *demo, plainroot_toolkit_font_set *fonts) {
  if (demo == nullptr || fonts == nullptr ||
      plainroot_toolkit_font_set_face_count(fonts) == 0)
    return false;
  plainroot_toolkit_font_face_info_v1 face{};
  face.struct_size = sizeof(face);
  if (!plainroot_toolkit_font_set_face_v1(fonts, 0, &face))
    return false;

  plainroot_ui_context_options_v1 ui_options{};
  ui_options.struct_size = sizeof(ui_options);
  ui_options.font_data = face.font_data;
  ui_options.font_data_size = face.font_data_size;
  ui_options.font_face_index = face.face_index;
  ui_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  ui_options.language = "en";
  demo->context = plainroot_ui_context_create_v1(&ui_options);
  if (demo->context == nullptr)
    return false;

  plainroot_render_text_context_options_v1 text_options{};
  text_options.struct_size = sizeof(text_options);
  text_options.font_data = face.font_data;
  text_options.font_data_size = face.font_data_size;
  text_options.face_index = face.face_index;
  demo->text_context = plainroot_render_text_context_create_v1(&text_options);
  return demo->text_context != nullptr;
}

} // namespace

int main() {
  Demo demo;
  initialize_samples(&demo);

  std::array<char, 512> error{};
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = "en";
  auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  const bool contexts_ready = create_context_and_text(&demo, fonts);
  plainroot_toolkit_font_set_destroy(fonts);
  if (!contexts_ready || !build_ui(&demo)) {
    std::fprintf(
        stderr,
        "plainroot-toolkit-graph-demo: unable to create the graph UI\n");
    cleanup(&demo);
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  demo.application = plainroot_toolkit_application_create_v1(
      &application_options, error.data(), error.size());
  if (demo.application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-graph-demo: %s\n", error.data());
    cleanup(&demo);
    return 1;
  }
  if (plainroot_toolkit_application_follow_active_theme_v1(
          demo.application, demo.context, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-graph-demo: %s\n",
                 error[0] == '\0' ? "unable to follow the active theme"
                                  : error.data());

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Interactive graph";
  window_options.app_id = "org.plainroot.ToolkitGraphDemo";
  window_options.initial_width = 900;
  window_options.initial_height = 640;
  window_options.minimum_width = 320;
  window_options.minimum_height = 360;
  window_options.content_max_width = 1120.0F;
  window_options.ui_context = demo.context;
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;
  if (plainroot_toolkit_window_create_v1(
          demo.application, &window_options, nullptr, nullptr, &demo.window,
          error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-graph-demo: %s\n", error.data());
    cleanup(&demo);
    return 1;
  }

  const auto result = plainroot_toolkit_application_run_v1(
      demo.application, error.data(), error.size());
  cleanup(&demo);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-graph-demo: %s\n", error.data());
    return 1;
  }
  return 0;
}

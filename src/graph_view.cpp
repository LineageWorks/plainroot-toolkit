#include <plainroot/toolkit_graph/graph_view.h>

#include <plainroot/graph/graph.hpp>
#include <plainroot/render/canvas.hpp>
#include <plainroot/render/text.h>
#include <plainroot/ui/theme.h>
#include <plainroot/ui/ui.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <numbers>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

using plainroot::graph::CartesianTransform;
using plainroot::graph::Geometry;
using plainroot::graph::Layer;
using plainroot::graph::PolarSlice;
using plainroot::graph::Scale;
using plainroot::graph::ScaleType;
using plainroot::render::Canvas2D;
using plainroot::render::Color;
using plainroot::render::Path;
using plainroot::render::Point;
using plainroot::render::PolylinePoint;
using plainroot::render::Rect;

struct plainroot_toolkit_graph_view {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *widget = nullptr;
  plainroot_graph_lua_document *document = nullptr;
  plainroot_render_text_context *text_context = nullptr;
  std::string accessible_name;
  std::string accessible_description;
  std::string language;
  uint32_t text_direction = PLAINROOT_UI_TEXT_LTR;
  uint32_t chart_type = PLAINROOT_GRAPH_LUA_CHART_CARTESIAN;
  float minimum_width = 280.0F;
  float minimum_height = 220.0F;
  plainroot_toolkit_graph_view_format_tick_fn format_tick = nullptr;
  plainroot_toolkit_graph_view_selection_fn selection_changed = nullptr;
  plainroot_toolkit_graph_view_summary_fn selection_summary = nullptr;
  void *user_data = nullptr;
  std::string selected_layer;
  uint64_t selected_datum_id = 0;
  double selected_x = 0.0;
  double selected_y = 0.0;
  bool has_selection = false;
  std::vector<Layer> layout_layers;
  std::vector<std::string> layer_ids;
  std::vector<uint64_t> layer_keys;
  std::unordered_map<uint64_t, size_t> slice_color_indices;
  std::vector<Geometry> data_geometry;
  std::vector<Geometry> hit_geometry;
  uint32_t data_geometry_count = 0;
  uint32_t hit_geometry_count = 0;
  std::array<char, 512> callback_error{};
};

namespace {

constexpr uint32_t kMaximumLayers = PLAINROOT_GRAPH_LUA_MAX_LAYERS_V1;
constexpr size_t kMaximumSummaryBytes = 512;
constexpr std::array<uint32_t, 4> kLayerColorRoles{
    PLAINROOT_UI_COLOR_ACCENT, PLAINROOT_UI_COLOR_FOCUS,
    PLAINROOT_UI_COLOR_TEXT_SECONDARY, PLAINROOT_UI_COLOR_ON_ACCENT};

void write_error(char *buffer, size_t capacity, const char *message) noexcept {
  if (buffer == nullptr || capacity == 0) return;
  std::snprintf(buffer, capacity, "%s", message == nullptr ? "" : message);
}

bool valid_string(const char *data, size_t length, size_t maximum,
                  bool allow_empty) noexcept {
  return length <= maximum && (allow_empty || length != 0) &&
         (data != nullptr || length == 0);
}

bool supported_chart(plainroot_graph_lua_document *document,
                     uint32_t *chart_type) {
  if (document == nullptr || chart_type == nullptr) return false;
  const uint32_t type =
      plainroot_graph_lua_document_chart_type_v1(document);
  if (type == PLAINROOT_GRAPH_LUA_CHART_CARTESIAN) {
    *chart_type = type;
    return true;
  }
  if (type != PLAINROOT_GRAPH_LUA_CHART_POLAR ||
      plainroot_graph_lua_document_layer_count_v1(document) != 1)
    return false;
  plainroot_graph_lua_layer_v1 layer{};
  layer.struct_size = sizeof(layer);
  if (plainroot_graph_lua_document_layer_v1(document, 0, &layer) !=
          PLAINROOT_GRAPH_LUA_RESULT_OK ||
      layer.type != PLAINROOT_GRAPH_LUA_LAYER_PIE)
    return false;
  *chart_type = type;
  return true;
}

Color color_for(const plainroot_ui_theme_v1 *theme, uint32_t role,
                float alpha = 1.0F) noexcept {
  if (theme == nullptr || role >= PLAINROOT_UI_COLOR_ROLE_COUNT)
    return {0.25F, 0.45F, 0.8F, alpha};
  return {theme->colors[role][0], theme->colors[role][1],
          theme->colors[role][2], theme->colors[role][3] * alpha};
}

bool format_tick(plainroot_toolkit_graph_view *view, uint32_t axis,
                 double value, std::array<char, 96> *output,
                 size_t *length) {
  if (output == nullptr || length == nullptr || !std::isfinite(value))
    return false;
  *length = 0;
  if (view->format_tick != nullptr) {
    size_t written = 0;
    if (view->format_tick(view->user_data, axis, value, output->data(),
                          output->size(), &written) != 0 &&
        written <= output->size()) {
      *length = written;
      return true;
    }
  }
  const int written = std::snprintf(output->data(), output->size(), "%.3g",
                                    value);
  if (written < 0 || static_cast<size_t>(written) >= output->size())
    return false;
  *length = static_cast<size_t>(written);
  return true;
}

plainroot_render_text_layout *create_text_layout(
    plainroot_toolkit_graph_view *view, std::string_view text) {
  if (view == nullptr || view->text_context == nullptr || text.empty() ||
      text.size() > std::numeric_limits<uint32_t>::max())
    return nullptr;
  plainroot_render_text_layout_options_v1 options{};
  options.struct_size = sizeof(options);
  options.utf8 = text.data();
  options.utf8_length = static_cast<uint32_t>(text.size());
  options.font_size = 12.0F;
  // Tick labels carry measurement syntax (signs, localized numerals, and
  // Latin units). Keep their paragraph base LTR in an RTL UI so the sign and
  // unit stay in numeric order; strong RTL words still shape right-to-left.
  options.direction = PLAINROOT_RENDER_TEXT_LTR;
  options.language = view->language.empty() ? "en" : view->language.c_str();
  return plainroot_render_text_layout_create_v1(view->text_context, &options);
}

bool measure_text_advance(plainroot_toolkit_graph_view *view,
                          std::string_view text, double *advance) {
  if (advance == nullptr) return false;
  *advance = 0.0;
  if (view == nullptr || view->text_context == nullptr || text.empty())
    return true;
  auto *layout = create_text_layout(view, text);
  if (layout == nullptr) return false;
  plainroot_render_text_metrics_v1 metrics{};
  metrics.struct_size = sizeof(metrics);
  const bool measured =
      plainroot_render_text_layout_metrics_v1(layout, &metrics) != 0;
  if (measured) *advance = metrics.advance_x;
  plainroot_render_text_layout_destroy(layout);
  return measured;
}

bool draw_text(plainroot_toolkit_graph_view *view, Canvas2D &canvas,
               std::string_view text, double baseline_x, double baseline_y,
               Color color, bool centered) {
  if (view->text_context == nullptr || text.empty()) return true;
  auto *layout = create_text_layout(view, text);
  if (layout == nullptr) return false;

  plainroot_render_text_metrics_v1 metrics{};
  metrics.struct_size = sizeof(metrics);
  if (!plainroot_render_text_layout_metrics_v1(layout, &metrics)) {
    plainroot_render_text_layout_destroy(layout);
    return false;
  }
  const double x = centered
                       ? baseline_x - static_cast<double>(metrics.advance_x) * 0.5
                       : baseline_x - static_cast<double>(metrics.advance_x);
  const bool result = canvas.draw_text_layout(layout, {x, baseline_y}, color);
  plainroot_render_text_layout_destroy(layout);
  return result;
}

bool get_axis(const plainroot_graph_lua_document *document, uint32_t index,
              Scale *output) {
  if (output == nullptr) return false;
  plainroot_graph_lua_axis_v1 axis{};
  axis.struct_size = sizeof(axis);
  if (plainroot_graph_lua_document_axis_v1(document, index, &axis) !=
      PLAINROOT_GRAPH_LUA_RESULT_OK)
    return false;
  if (axis.scale_type != PLAINROOT_GRAPH_SCALE_LINEAR &&
      axis.scale_type != PLAINROOT_GRAPH_SCALE_LOG10)
    return false;
  output->type = static_cast<ScaleType>(axis.scale_type);
  output->domain_min = axis.domain_min;
  output->domain_max = axis.domain_max;
  return true;
}

bool find_sample(plainroot_toolkit_graph_view *view,
                 std::string_view wanted_layer, uint64_t datum_id,
                 plainroot_graph_lua_sample_v1 *sample) {
  const size_t count =
      plainroot_graph_lua_document_layer_count_v1(view->document);
  for (size_t index = 0; index < count; ++index) {
    plainroot_graph_lua_layer_v1 layer{};
    layer.struct_size = sizeof(layer);
    if (plainroot_graph_lua_document_layer_v1(view->document, index, &layer) !=
            PLAINROOT_GRAPH_LUA_RESULT_OK ||
        layer.id_utf8 == nullptr || layer.samples == nullptr)
      continue;
    const std::string_view id(layer.id_utf8, layer.id_length);
    if (id != wanted_layer) continue;
    for (size_t sample_index = 0; sample_index < layer.sample_count;
         ++sample_index) {
      const auto &candidate = layer.samples[sample_index];
      if (candidate.valid != 0 && candidate.datum_id == datum_id) {
        if (sample != nullptr) *sample = candidate;
        return true;
      }
    }
  }
  return false;
}

void update_accessible_description(plainroot_toolkit_graph_view *view) {
  if (view == nullptr || view->widget == nullptr) return;
  std::array<char, kMaximumSummaryBytes> summary{};
  size_t summary_length = 0;
  if (view->has_selection && view->selection_summary != nullptr &&
      view->selection_summary(
          view->user_data, view->selected_layer.data(),
          view->selected_layer.size(), view->selected_datum_id,
          view->selected_x, view->selected_y, summary.data(), summary.size(),
          &summary_length) != 0 &&
      summary_length <= summary.size()) {
    (void)plainroot_ui_widget_set_accessible_description_v1(
        view->widget, summary.data(), static_cast<uint32_t>(summary_length));
    return;
  }
  (void)plainroot_ui_widget_set_accessible_description_v1(
      view->widget, view->accessible_description.data(),
      static_cast<uint32_t>(view->accessible_description.size()));
}

void select_sample(plainroot_toolkit_graph_view *view, std::string_view layer,
                   const plainroot_graph_lua_sample_v1 &sample,
                   bool notify) {
  if (view == nullptr || sample.valid == 0 || sample.datum_id == 0 ||
      !std::isfinite(sample.x) || !std::isfinite(sample.y))
    return;
  const bool changed = !view->has_selection || view->selected_layer != layer ||
                       view->selected_datum_id != sample.datum_id;
  view->selected_layer.assign(layer);
  view->selected_datum_id = sample.datum_id;
  view->selected_x = sample.x;
  view->selected_y = sample.y;
  view->has_selection = true;
  update_accessible_description(view);
  if (changed && notify && view->selection_changed != nullptr) {
    try {
      view->selection_changed(view->user_data, view->selected_layer.data(),
                              view->selected_layer.size(),
                              view->selected_datum_id, view->selected_x,
                              view->selected_y);
    } catch (...) {
      // C callbacks must not throw across the ABI boundary.
    }
  }
}

bool reconcile_selection(plainroot_toolkit_graph_view *view, bool notify) {
  if (view == nullptr) return false;
  plainroot_graph_lua_sample_v1 current{};
  if (view->has_selection &&
      find_sample(view, view->selected_layer, view->selected_datum_id,
                  &current)) {
    view->selected_x = current.x;
    view->selected_y = current.y;
    update_accessible_description(view);
    return true;
  }

  const size_t layer_count =
      plainroot_graph_lua_document_layer_count_v1(view->document);
  for (size_t index = 0; index < layer_count; ++index) {
    plainroot_graph_lua_layer_v1 layer{};
    layer.struct_size = sizeof(layer);
    if (plainroot_graph_lua_document_layer_v1(view->document, index, &layer) !=
            PLAINROOT_GRAPH_LUA_RESULT_OK ||
        layer.id_utf8 == nullptr || layer.samples == nullptr)
      continue;
    for (size_t sample_index = layer.sample_count; sample_index > 0;
         --sample_index) {
      const auto &sample = layer.samples[sample_index - 1];
      if (sample.valid != 0) {
        select_sample(view,
                      std::string_view(layer.id_utf8, layer.id_length), sample,
                      notify);
        return true;
      }
    }
  }
  view->has_selection = false;
  view->selected_layer.clear();
  view->selected_datum_id = 0;
  view->selected_x = 0.0;
  view->selected_y = 0.0;
  update_accessible_description(view);
  return true;
}

struct GraphFrame {
  CartesianTransform transform{};
  std::array<double, PLAINROOT_GRAPH_MAX_TICKS_V1> x_ticks{};
  std::array<double, PLAINROOT_GRAPH_MAX_TICKS_V1> y_ticks{};
  uint32_t x_tick_count = 0;
  uint32_t y_tick_count = 0;
  Rect plot{};
};

bool prepare_graph(plainroot_toolkit_graph_view *view, Rect bounds,
                   GraphFrame *frame) {
  if (view == nullptr || frame == nullptr || bounds.width < 80.0 ||
      bounds.height < 80.0)
    return false;
  const bool compact = bounds.width < 420.0;
  const double minimum_left = compact ? 48.0 : 56.0;
  const double right = 16.0;
  const double top = 16.0;
  const double bottom = view->text_context == nullptr ? 18.0 : 34.0;

  if (!get_axis(view->document, 0, &frame->transform.x) ||
      !get_axis(view->document, 1, &frame->transform.y))
    return false;

  const double plot_height = std::max(0.0, bounds.height - top - bottom);
  if (plot_height < 24.0) return false;
  const auto y_max_ticks = static_cast<uint32_t>(
      std::clamp(static_cast<int>(plot_height / 48.0), 2, 6));
  if (frame->transform.y.ticks(y_max_ticks, frame->y_ticks,
                               &frame->y_tick_count) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;

  double widest_y_label = 0.0;
  if (view->text_context != nullptr) {
    for (uint32_t index = 0; index < frame->y_tick_count; ++index) {
      std::array<char, 96> text{};
      size_t length = 0;
      double advance = 0.0;
      if (!format_tick(view, PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_Y,
                       frame->y_ticks[index], &text, &length) ||
          !measure_text_advance(view, {text.data(), length}, &advance))
        return false;
      widest_y_label = std::max(widest_y_label, advance);
    }
  }

  // Keep labels clear of the plot and the widget edge. Long localized or
  // unit-bearing values need more than the compact graph's base margin.
  const double required_left =
      std::max(minimum_left, widest_y_label + 16.0);
  const double maximum_left = bounds.width - right - 24.0;
  if (maximum_left < minimum_left) return false;
  const double left = std::min(required_left, maximum_left);
  frame->plot = {bounds.x + left, bounds.y + top,
                 std::max(0.0, bounds.width - left - right),
                 plot_height};
  if (frame->plot.width < 24.0 || frame->plot.height < 24.0) return false;

  frame->transform.x.range_min = frame->plot.x;
  frame->transform.x.range_max = frame->plot.x + frame->plot.width;
  frame->transform.y.range_min = frame->plot.y + frame->plot.height;
  frame->transform.y.range_max = frame->plot.y;
  if (frame->transform.validate() != PLAINROOT_GRAPH_RESULT_OK) return false;

  const auto x_max_ticks = static_cast<uint32_t>(
      std::clamp(static_cast<int>(frame->plot.width / 72.0), 2, 8));
  return frame->transform.x.ticks(x_max_ticks, frame->x_ticks,
                                  &frame->x_tick_count) ==
         PLAINROOT_GRAPH_RESULT_OK;
}

bool build_geometry(plainroot_toolkit_graph_view *view,
                    const GraphFrame &frame) {
  const size_t count =
      plainroot_graph_lua_document_layer_count_v1(view->document);
  if (count > kMaximumLayers) return false;
  view->layout_layers.clear();
  view->layer_ids.clear();
  view->layer_keys.clear();
  view->layout_layers.reserve(count);
  view->layer_ids.reserve(count);
  view->layer_keys.reserve(count);
  size_t total_samples = 0;
  for (size_t index = 0; index < count; ++index) {
    plainroot_graph_lua_layer_v1 source{};
    source.struct_size = sizeof(source);
    if (plainroot_graph_lua_document_layer_v1(view->document, index,
                                              &source) !=
            PLAINROOT_GRAPH_LUA_RESULT_OK ||
        source.id_utf8 == nullptr || source.id_length == 0 ||
        source.sample_count > std::numeric_limits<uint32_t>::max())
      return false;
    view->layer_ids.emplace_back(source.id_utf8, source.id_length);
    // Graph layer IDs are opaque integers; use per-document ordinals so
    // distinct Lua IDs cannot collide after hashing.
    view->layer_keys.push_back(static_cast<uint64_t>(index) + 1U);
    view->layout_layers.push_back(
        {sizeof(plainroot_graph_layer_v1), source.type,
         view->layer_keys.back(), source.samples,
         static_cast<uint32_t>(source.sample_count), source.baseline,
         source.bar_width, source.point_radius});
    if (source.sample_count > PLAINROOT_GRAPH_LUA_MAX_TOTAL_SAMPLES_V1 -
                                  total_samples)
      return false;
    total_samples += source.sample_count;
  }
  const size_t capacity = std::min<size_t>(
      PLAINROOT_GRAPH_MAX_GEOMETRY_V1,
      std::max<size_t>(8, total_samples * 2 + 4));
  if (view->data_geometry.size() < capacity)
    view->data_geometry.resize(capacity);
  view->data_geometry_count = 0;
  const auto layout_result = plainroot::graph::layout_cartesian(
      frame.transform, view->layout_layers, view->data_geometry,
      &view->data_geometry_count);
  if (layout_result != PLAINROOT_GRAPH_RESULT_OK ||
      view->data_geometry_count > view->data_geometry.size())
    return false;

  view->hit_geometry.clear();
  view->hit_geometry.reserve(view->data_geometry_count);
  for (uint32_t index = 0; index < view->data_geometry_count; ++index) {
    const auto &item = view->data_geometry[index];
    if (item.type == PLAINROOT_GRAPH_GEOMETRY_LINE_SEGMENT ||
        item.type == PLAINROOT_GRAPH_GEOMETRY_AREA_QUAD ||
        item.type == PLAINROOT_GRAPH_GEOMETRY_AREA_TRIANGLE ||
        item.type == PLAINROOT_GRAPH_GEOMETRY_SCATTER_POINT ||
        item.type == PLAINROOT_GRAPH_GEOMETRY_BAR_RECT)
      view->hit_geometry.push_back(item);
  }
  view->hit_geometry_count =
      static_cast<uint32_t>(view->hit_geometry.size());
  return true;
}

bool build_polar_geometry(plainroot_toolkit_graph_view *view, Rect bounds) {
  if (view == nullptr || view->chart_type != PLAINROOT_GRAPH_LUA_CHART_POLAR ||
      plainroot_graph_lua_document_layer_count_v1(view->document) != 1)
    return false;
  plainroot_graph_lua_layer_v1 layer{};
  layer.struct_size = sizeof(layer);
  if (plainroot_graph_lua_document_layer_v1(view->document, 0, &layer) !=
          PLAINROOT_GRAPH_LUA_RESULT_OK ||
      layer.id_utf8 == nullptr || layer.id_length == 0 ||
      layer.type != PLAINROOT_GRAPH_LUA_LAYER_PIE ||
      (layer.sample_count != 0 && layer.samples == nullptr) ||
      layer.sample_count > PLAINROOT_GRAPH_MAX_POLAR_SLICES_V1)
    return false;

  view->layer_ids.clear();
  view->layer_ids.emplace_back(layer.id_utf8, layer.id_length);
  view->layer_keys.assign(1, 1);
  view->layout_layers.clear();
  view->data_geometry_count = 0;
  view->hit_geometry.clear();
  view->slice_color_indices.clear();
  view->slice_color_indices.reserve(layer.sample_count);
  if (layer.sample_count == 0) {
    view->hit_geometry_count = 0;
    return true;
  }
  std::vector<PolarSlice> slices;
  slices.reserve(layer.sample_count);
  long double total = 0.0L;
  for (size_t index = 0; index < layer.sample_count; ++index) {
    const auto &sample = layer.samples[index];
    if (sample.datum_id == 0 || !std::isfinite(sample.y) || sample.y < 0.0)
      return false;
    const double value = sample.valid == 0 ? 0.0 : sample.y;
    slices.push_back({sample.datum_id, value});
    view->slice_color_indices.emplace(sample.datum_id, index);
    total += value;
  }

  if (!(total > 0.0L)) {
    view->hit_geometry_count = 0;
    return true;
  }
  const size_t capacity = std::min<size_t>(
      layer.sample_count, PLAINROOT_GRAPH_MAX_GEOMETRY_V1);
  if (view->data_geometry.size() < capacity)
    view->data_geometry.resize(capacity);
  const double radius = std::max(
      0.0, std::min(bounds.width, bounds.height) * 0.5 - 12.0);
  if (radius < 12.0) return false;
  const auto layout_result = plainroot::graph::layout_polar(
      1, slices, bounds.x + bounds.width * 0.5,
      bounds.y + bounds.height * 0.5, 0.0, radius, -std::numbers::pi / 2.0,
      view->data_geometry, &view->data_geometry_count);
  if (layout_result != PLAINROOT_GRAPH_RESULT_OK ||
      view->data_geometry_count > view->data_geometry.size())
    return false;
  view->hit_geometry.reserve(view->data_geometry_count);
  for (uint32_t index = 0; index < view->data_geometry_count; ++index)
    if (view->data_geometry[index].type ==
        PLAINROOT_GRAPH_GEOMETRY_POLAR_SECTOR)
      view->hit_geometry.push_back(view->data_geometry[index]);
  view->hit_geometry_count =
      static_cast<uint32_t>(view->hit_geometry.size());
  return true;
}

bool draw_grid(Canvas2D &canvas, const GraphFrame &frame,
               const plainroot_ui_theme_v1 *theme) {
  std::array<Geometry, 2 * PLAINROOT_GRAPH_MAX_TICKS_V1> grid{};
  uint32_t count = 0;
  if (plainroot::graph::cartesian_grid(
          frame.transform,
          std::span<const double>(frame.x_ticks.data(), frame.x_tick_count),
          std::span<const double>(frame.y_ticks.data(), frame.y_tick_count),
          true, true, grid, &count) != PLAINROOT_GRAPH_RESULT_OK)
    return false;
  const Color subtle = color_for(theme, PLAINROOT_UI_COLOR_SURFACE_VARIANT);
  for (uint32_t index = 0; index < count; ++index) {
    const auto &line = grid[index];
    if (!canvas.stroke_line({line.points[0], line.points[1]},
                            {line.points[2], line.points[3]},
                            {subtle.red, subtle.green, subtle.blue,
                             subtle.alpha * 0.75F},
                            1.0F))
      return false;
  }
  std::array<Geometry, 2> axes{};
  if (plainroot::graph::cartesian_axes(frame.transform, axes, &count) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;
  const Color axis_color = color_for(theme, PLAINROOT_UI_COLOR_TEXT_SECONDARY);
  for (uint32_t index = 0; index < count; ++index) {
    const auto &line = axes[index];
    if (!canvas.stroke_line({line.points[0], line.points[1]},
                            {line.points[2], line.points[3]}, axis_color,
                            1.25F))
      return false;
  }
  return true;
}

bool draw_axis_labels(plainroot_toolkit_graph_view *view, Canvas2D &canvas,
                      const GraphFrame &frame,
                      const plainroot_ui_theme_v1 *theme) {
  if (view->text_context == nullptr) return true;
  const Color label = color_for(theme, PLAINROOT_UI_COLOR_TEXT_SECONDARY);
  for (uint32_t index = 0; index < frame.x_tick_count; ++index) {
    double x = 0.0;
    std::array<char, 96> text{};
    size_t length = 0;
    if (frame.transform.x.map(frame.x_ticks[index], &x) !=
            PLAINROOT_GRAPH_RESULT_OK ||
        !format_tick(view, PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_X,
                     frame.x_ticks[index], &text, &length))
      return false;
    if (length == 0) continue;
    if (!draw_text(view, canvas, {text.data(), length}, x,
                   frame.plot.y + frame.plot.height + 22.0, label, true))
      return false;
  }
  for (uint32_t index = 0; index < frame.y_tick_count; ++index) {
    double y = 0.0;
    std::array<char, 96> text{};
    size_t length = 0;
    if (frame.transform.y.map(frame.y_ticks[index], &y) !=
            PLAINROOT_GRAPH_RESULT_OK ||
        !format_tick(view, PLAINROOT_TOOLKIT_GRAPH_VIEW_AXIS_Y,
                     frame.y_ticks[index], &text, &length))
      return false;
    if (length == 0) continue;
    const double baseline = y + 4.0;
    if (!draw_text(view, canvas, {text.data(), length}, frame.plot.x - 8.0,
                   baseline, label, false))
      return false;
  }
  return true;
}

Color layer_color(const plainroot_ui_theme_v1 *theme, size_t index,
                  float alpha = 1.0F) noexcept {
  return color_for(theme, kLayerColorRoles[index % kLayerColorRoles.size()],
                   alpha);
}

constexpr std::array<uint32_t, 4> kPieColorRoles{
    PLAINROOT_UI_COLOR_PRIMARY_V3, PLAINROOT_UI_COLOR_SECONDARY_V3,
    PLAINROOT_UI_COLOR_TERTIARY_V3,
    PLAINROOT_UI_COLOR_PRIMARY_CONTAINER_V3};

Color pie_color(const plainroot_toolkit_graph_view *view,
                const plainroot_ui_theme_v1 *theme, uint64_t datum_id) {
  size_t index = 0;
  if (view != nullptr) {
    const auto found = view->slice_color_indices.find(datum_id);
    if (found != view->slice_color_indices.end()) index = found->second;
  }
  std::array<float, 4> rgba{};
  if (view != nullptr &&
      plainroot_ui_context_theme_color_v3(
          view->context, kPieColorRoles[index % kPieColorRoles.size()],
          rgba.data()) == PLAINROOT_UI_RESULT_OK)
    return {rgba[0], rgba[1], rgba[2], rgba[3]};
  return layer_color(theme, index);
}

bool sector_path(const Geometry &sector, Path *path) {
  if (path == nullptr || sector.type != PLAINROOT_GRAPH_GEOMETRY_POLAR_SECTOR ||
      sector.vertex_count != 1 || !std::isfinite(sector.radius) ||
      !std::isfinite(sector.start_angle) ||
      !std::isfinite(sector.end_angle) || sector.radius <= 0.0 ||
      sector.end_angle <= sector.start_angle)
    return false;
  const Point center{sector.points[0], sector.points[1]};
  const double span = sector.end_angle - sector.start_angle;
  constexpr double maximum_step = std::numbers::pi / 36.0;
  const auto steps = static_cast<size_t>(std::clamp(
      std::ceil(span / maximum_step), 1.0, 144.0));
  path->move_to(center);
  for (size_t index = 0; index <= steps; ++index) {
    const double angle = sector.start_angle +
                         span * static_cast<double>(index) /
                             static_cast<double>(steps);
    path->line_to({center.x + sector.radius * std::cos(angle),
                   center.y + sector.radius * std::sin(angle)});
  }
  path->close();
  return path->valid();
}

bool draw_polar_data(plainroot_toolkit_graph_view *view, Canvas2D &canvas,
                     const plainroot_ui_theme_v1 *theme) {
  if (view == nullptr) return false;
  const Color separator = color_for(theme, PLAINROOT_UI_COLOR_SURFACE);
  const Color selected = color_for(theme, PLAINROOT_UI_COLOR_FOCUS);
  for (uint32_t index = 0; index < view->data_geometry_count; ++index) {
    const auto &sector = view->data_geometry[index];
    Path path;
    if (!sector_path(sector, &path) ||
        !canvas.fill_path(path, pie_color(view, theme, sector.datum_id)) ||
        !canvas.stroke_path(path, separator, 1.5F))
      return false;
    if (view->has_selection &&
        view->selected_datum_id == sector.datum_id &&
        !canvas.stroke_path(path, selected, 2.5F))
      return false;
  }
  return true;
}

struct PolylineBatches {
  static constexpr size_t kMaximumPoints = 4096;

  std::vector<std::vector<PolylinePoint>> complete;
  std::vector<PolylinePoint> current;
  uint64_t last_line_datum_id = 0;

  void finish() {
    if (current.size() < 2) {
      current.clear();
      return;
    }
    complete.push_back(std::move(current));
    current.clear();
  }
};

struct PathBatches {
  std::vector<Path> complete;
  Path current;

  void begin_shape(size_t segment_count) {
    if (current.segments().empty() ||
        current.segments().size() + segment_count <=
            PLAINROOT_RENDER_MAX_PATH_SEGMENTS_V2)
      return;
    complete.push_back(std::move(current));
    current = Path{};
  }

  void finish() {
    if (current.segments().empty()) return;
    complete.push_back(std::move(current));
    current = Path{};
  }
};

PolylinePoint polyline_point(Point point, Color color) {
  return {point.x, point.y,
          {static_cast<float>(color.red), static_cast<float>(color.green),
           static_cast<float>(color.blue), static_cast<float>(color.alpha)}};
}

void append_line_segment(PolylineBatches *batch, const Geometry &shape,
                         Color color) {
  const Point start{shape.points[0], shape.points[1]};
  const Point end{shape.points[2], shape.points[3]};
  const bool continues_current_path =
      batch->current.size() >= 2 &&
      batch->last_line_datum_id == shape.datum_id &&
      batch->current.back().x == start.x &&
      batch->current.back().y == start.y;

  if (continues_current_path) {
    if (batch->current.size() >= PolylineBatches::kMaximumPoints) {
      const auto last = batch->current.back();
      batch->finish();
      batch->current.push_back(last);
    }
    batch->current.push_back(polyline_point(end, color));
  } else {
    batch->finish();
    batch->current.push_back(polyline_point(start, color));
    batch->current.push_back(polyline_point(end, color));
  }
  batch->last_line_datum_id = shape.next_datum_id;
}

bool has_fill_extent(const Geometry &shape) noexcept {
  if (shape.vertex_count < 2 || shape.vertex_count > 4) return false;
  double minimum_x = shape.points[0];
  double maximum_x = shape.points[0];
  double minimum_y = shape.points[1];
  double maximum_y = shape.points[1];
  for (uint32_t index = 1; index < shape.vertex_count; ++index) {
    const double x = shape.points[index * 2];
    const double y = shape.points[index * 2 + 1];
    if (!std::isfinite(x) || !std::isfinite(y)) return false;
    minimum_x = std::min(minimum_x, x);
    maximum_x = std::max(maximum_x, x);
    minimum_y = std::min(minimum_y, y);
    maximum_y = std::max(maximum_y, y);
  }
  return maximum_x > minimum_x && maximum_y > minimum_y;
}

void append_rect(PathBatches *batch, const Geometry &shape) {
  if (!has_fill_extent(shape)) return;
  batch->begin_shape(5);
  const Point first{shape.points[0], shape.points[1]};
  const Point second{shape.points[2], shape.points[3]};
  batch->current.move_to(first)
      .line_to({second.x, first.y})
      .line_to(second)
      .line_to({first.x, second.y})
      .close();
}

struct LayerPaths {
  uint64_t key = 0;
  PolylineBatches lines;
  PathBatches areas;
  PathBatches bars;
  std::vector<const Geometry *> points;
};

bool draw_data(plainroot_toolkit_graph_view *view, Canvas2D &canvas,
               const GraphFrame &frame,
               const plainroot_ui_theme_v1 *theme) {
  std::vector<LayerPaths> paths;
  paths.reserve(view->layer_ids.size());
  std::unordered_map<uint64_t, size_t> path_index;
  path_index.reserve(view->layer_ids.size());
  for (size_t index = 0; index < view->layer_ids.size(); ++index) {
    LayerPaths layer{};
    layer.key = view->layer_keys[index];
    paths.push_back(std::move(layer));
    path_index.emplace(view->layer_keys[index], index);
  }
  for (uint32_t index = 0; index < view->data_geometry_count; ++index) {
    const auto &item = view->data_geometry[index];
    const auto entry = path_index.find(item.layer_id);
    if (entry == path_index.end()) continue;
    auto &layer = paths[entry->second];
    switch (item.type) {
      case PLAINROOT_GRAPH_GEOMETRY_LINE_SEGMENT:
        append_line_segment(&layer.lines, item,
                            layer_color(theme, entry->second));
        break;
      case PLAINROOT_GRAPH_GEOMETRY_AREA_QUAD:
        if (!has_fill_extent(item)) break;
        layer.areas.begin_shape(5);
        layer.areas.current.move_to({item.points[0], item.points[1]})
            .line_to({item.points[2], item.points[3]})
            .line_to({item.points[4], item.points[5]})
            .line_to({item.points[6], item.points[7]})
            .close();
        break;
      case PLAINROOT_GRAPH_GEOMETRY_AREA_TRIANGLE:
        if (!has_fill_extent(item)) break;
        layer.areas.begin_shape(4);
        layer.areas.current.move_to({item.points[0], item.points[1]})
            .line_to({item.points[2], item.points[3]})
            .line_to({item.points[4], item.points[5]})
            .close();
        break;
      case PLAINROOT_GRAPH_GEOMETRY_BAR_RECT:
        append_rect(&layer.bars, item);
        break;
      case PLAINROOT_GRAPH_GEOMETRY_SCATTER_POINT:
        layer.points.push_back(&item);
        break;
      default:
        break;
    }
  }

  for (size_t index = 0; index < paths.size(); ++index) {
    paths[index].areas.finish();
    paths[index].bars.finish();
    paths[index].lines.finish();
    const Color color = layer_color(theme, index);
    const Color area_color{color.red, color.green, color.blue,
                           color.alpha * 0.2F};
    for (const auto &path : paths[index].areas.complete)
      if (!canvas.fill_path(path, area_color)) return false;
    for (const auto &path : paths[index].bars.complete)
      if (!canvas.fill_path(path, color)) return false;
    for (const auto &line : paths[index].lines.complete)
      if (!canvas.stroke_polyline(line, 2.25F)) return false;
    for (const auto *point : paths[index].points) {
      const double radius = std::max(2.0, point->radius);
      if (!canvas.fill_ellipse(
              {point->points[0] - radius, point->points[1] - radius,
               radius * 2.0, radius * 2.0},
              color))
        return false;
    }
  }

  if (!view->has_selection) return true;
  Scale x_scale = frame.transform.x;
  Scale y_scale = frame.transform.y;
  double x = 0.0;
  double y = 0.0;
  if (x_scale.map(view->selected_x, &x) != PLAINROOT_GRAPH_RESULT_OK ||
      y_scale.map(view->selected_y, &y) != PLAINROOT_GRAPH_RESULT_OK)
    return true;
  const double radius = 5.0;
  const Color accent = color_for(theme, PLAINROOT_UI_COLOR_ACCENT);
  const Color surface = color_for(theme, PLAINROOT_UI_COLOR_SURFACE);
  return canvas.fill_ellipse({x - radius - 2.0, y - radius - 2.0,
                              2.0 * radius + 4.0, 2.0 * radius + 4.0},
                             surface) &&
         canvas.fill_ellipse({x - radius, y - radius, 2.0 * radius,
                              2.0 * radius},
                             accent);
}

bool draw_focus_ring(Canvas2D &canvas, Rect bounds,
                     const plainroot_ui_theme_v1 *theme) {
  const Color color = color_for(theme, PLAINROOT_UI_COLOR_FOCUS);
  constexpr double inset = 2.0;
  const Point top_left{bounds.x + inset, bounds.y + inset};
  const Point top_right{bounds.x + bounds.width - inset, bounds.y + inset};
  const Point bottom_left{bounds.x + inset, bounds.y + bounds.height - inset};
  const Point bottom_right{bounds.x + bounds.width - inset,
                           bounds.y + bounds.height - inset};
  return canvas.stroke_line(top_left, top_right, color, 2.0F) &&
         canvas.stroke_line(top_right, bottom_right, color, 2.0F) &&
         canvas.stroke_line(bottom_right, bottom_left, color, 2.0F) &&
         canvas.stroke_line(bottom_left, top_left, color, 2.0F);
}

int render_graph(void *user_data, const plainroot_ui_rect_v1 *widget_bounds,
                 const plainroot_ui_theme_v1 *theme,
                 plainroot_render_command_list_v2 *commands) {
  auto *view = static_cast<plainroot_toolkit_graph_view *>(user_data);
  if (view == nullptr || widget_bounds == nullptr || theme == nullptr ||
      commands == nullptr || widget_bounds->struct_size < sizeof(*widget_bounds) ||
      theme->struct_size < sizeof(*theme))
    return 0;
  try {
    const Rect bounds{widget_bounds->x, widget_bounds->y,
                      widget_bounds->width, widget_bounds->height};
    Canvas2D canvas(commands, bounds);
    if (!canvas.ok()) return 0;
    const Color surface = color_for(theme, PLAINROOT_UI_COLOR_SURFACE);
    const float radius = theme->control_radius;
    if (!canvas.fill_rect(bounds, surface, radius)) return 0;
    if (view->chart_type == PLAINROOT_GRAPH_LUA_CHART_POLAR) {
      if (!build_polar_geometry(view, bounds)) return 0;
      auto clip = canvas.push_clip(bounds);
      if (!clip || !draw_polar_data(view, canvas, theme) || !clip.close())
        return 0;
    } else {
      GraphFrame frame;
      if (!prepare_graph(view, bounds, &frame) ||
          !build_geometry(view, frame))
        return 0;
      {
        auto clip = canvas.push_clip(frame.plot);
        if (!clip || !draw_grid(canvas, frame, theme) ||
            !draw_data(view, canvas, frame, theme) || !clip.close())
          return 0;
      }
      if (!draw_axis_labels(view, canvas, frame, theme)) return 0;
    }
    plainroot_ui_accessibility_info_v1 accessibility{};
    accessibility.struct_size = sizeof(accessibility);
    const bool focused =
        plainroot_ui_widget_accessibility_v1(view->widget, &accessibility) ==
            PLAINROOT_UI_RESULT_OK &&
        (accessibility.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
    if (focused && !draw_focus_ring(canvas, bounds, theme)) return 0;
    return canvas.finish() ? 1 : 0;
  } catch (const std::bad_alloc &) {
    return 0;
  } catch (...) {
    return 0;
  }
}

bool move_selection(plainroot_toolkit_graph_view *view, int direction) {
  if (view == nullptr || direction == 0) return false;
  const size_t layer_count =
      plainroot_graph_lua_document_layer_count_v1(view->document);
  for (size_t layer_index = 0; layer_index < layer_count; ++layer_index) {
    plainroot_graph_lua_layer_v1 layer{};
    layer.struct_size = sizeof(layer);
    if (plainroot_graph_lua_document_layer_v1(view->document, layer_index,
                                              &layer) !=
            PLAINROOT_GRAPH_LUA_RESULT_OK ||
        layer.id_utf8 == nullptr || layer.samples == nullptr)
      continue;
    const std::string_view id(layer.id_utf8, layer.id_length);
    if (view->has_selection && id != view->selected_layer) continue;
    std::vector<size_t> valid_indices;
    valid_indices.reserve(layer.sample_count);
    for (size_t index = 0; index < layer.sample_count; ++index)
      if (layer.samples[index].valid != 0)
        valid_indices.push_back(index);
    if (valid_indices.empty()) continue;
    size_t selected_position = direction > 0 ? 0 : valid_indices.size() - 1;
    for (size_t index = 0; index < valid_indices.size(); ++index) {
      if (view->has_selection &&
          layer.samples[valid_indices[index]].datum_id ==
              view->selected_datum_id) {
        if (direction == std::numeric_limits<int>::max())
          selected_position = 0;
        else if (direction == std::numeric_limits<int>::min())
          selected_position = valid_indices.size() - 1;
        else if (direction < 0)
          selected_position = index == 0 ? 0 : index - 1;
        else
          selected_position = std::min(index + 1, valid_indices.size() - 1);
        break;
      }
    }
    select_sample(view, id, layer.samples[valid_indices[selected_position]],
                  true);
    return true;
  }
  return false;
}

plainroot_ui_result_v1 handle_graph_input(
    void *user_data, plainroot_ui_widget *, const plainroot_ui_event_v1 *event,
    uint8_t *handled) {
  auto *view = static_cast<plainroot_toolkit_graph_view *>(user_data);
  if (view == nullptr || event == nullptr || handled == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  *handled = 0;
  if (event->type == PLAINROOT_UI_EVENT_FOCUS_LOST) {
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN) {
    bool moved = false;
    if (event->key == PLAINROOT_UI_KEY_LEFT)
      moved = move_selection(view, -1);
    else if (event->key == PLAINROOT_UI_KEY_RIGHT)
      moved = move_selection(view, 1);
    else if (event->key == PLAINROOT_UI_KEY_HOME)
      moved = move_selection(view, std::numeric_limits<int>::max());
    else if (event->key == PLAINROOT_UI_KEY_END)
      moved = move_selection(view, std::numeric_limits<int>::min());
    if (moved) {
      *handled = 1;
    }
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN) {
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type != PLAINROOT_UI_EVENT_POINTER_UP) return PLAINROOT_UI_RESULT_OK;

  plainroot_graph_hit_result_v1 hit{};
  hit.struct_size = sizeof(hit);
  if (plainroot::graph::hit_test(
          std::span<const Geometry>(view->hit_geometry.data(),
                                    view->hit_geometry_count),
          event->x, event->y, 8.0, &hit) == PLAINROOT_GRAPH_RESULT_OK) {
    for (size_t index = 0; index < view->layer_ids.size(); ++index) {
      if (view->layer_keys[index] != hit.layer_id) continue;
      plainroot_graph_lua_sample_v1 sample{};
      if (find_sample(view, view->layer_ids[index], hit.datum_id, &sample))
        select_sample(view, view->layer_ids[index], sample, true);
      break;
    }
  }
  *handled = 1;
  return PLAINROOT_UI_RESULT_OK;
}

}  // namespace

extern "C" uint32_t plainroot_toolkit_graph_view_abi_version(void) {
  return PLAINROOT_TOOLKIT_GRAPH_VIEW_ABI_VERSION;
}

extern "C" plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_graph_view_options_v1 *options,
    plainroot_toolkit_graph_view **output, char *error_buffer,
    size_t error_buffer_size) {
  if (output == nullptr) {
    write_error(error_buffer, error_buffer_size, "invalid graph view output");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INVALID_ARGUMENT;
  }
  *output = nullptr;
  constexpr size_t required_size =
      offsetof(plainroot_toolkit_graph_view_options_v1, user_data) +
      sizeof(options->user_data);
  if (context == nullptr || options == nullptr ||
      options->struct_size < required_size || options->document == nullptr ||
      !valid_string(options->accessible_name_utf8,
                    options->accessible_name_length, 512, false) ||
      !valid_string(options->accessible_description_utf8,
                    options->accessible_description_length, 2048, false) ||
      !valid_string(options->language_utf8,
                    options->language_utf8 == nullptr
                        ? 0
                        : std::strlen(options->language_utf8),
                    63, true) ||
      !std::isfinite(options->minimum_width) ||
      !std::isfinite(options->minimum_height) || options->minimum_width < 0.0F ||
      options->minimum_height < 0.0F ||
      (options->text_direction != PLAINROOT_UI_TEXT_LTR &&
       options->text_direction != PLAINROOT_UI_TEXT_RTL)) {
    write_error(error_buffer, error_buffer_size, "invalid graph view options");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INVALID_ARGUMENT;
  }
  uint32_t chart_type = 0;
  if (!supported_chart(options->document, &chart_type)) {
    write_error(error_buffer, error_buffer_size,
                "supported charts are Cartesian and single-layer pie charts");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UNSUPPORTED_CHART;
  }
  try {
    auto view = std::make_unique<plainroot_toolkit_graph_view>();
    view->context = context;
    view->document = options->document;
    view->chart_type = chart_type;
    view->text_context = options->text_context;
    view->accessible_name.assign(options->accessible_name_utf8,
                                 options->accessible_name_length);
    view->accessible_description.assign(options->accessible_description_utf8,
                                        options->accessible_description_length);
    if (options->language_utf8 != nullptr)
      view->language = options->language_utf8;
    view->text_direction = options->text_direction;
    view->minimum_width = options->minimum_width == 0.0F
                              ? 280.0F
                              : options->minimum_width;
    view->minimum_height = options->minimum_height == 0.0F
                               ? 220.0F
                               : options->minimum_height;
    view->format_tick = options->format_tick;
    view->selection_changed = options->selection_changed;
    view->selection_summary = options->selection_summary;
    view->user_data = options->user_data;
    view->widget = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
    if (view->widget == nullptr ||
        plainroot_ui_widget_set_minimum_size_v1(
            view->widget, view->minimum_width, view->minimum_height) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_name_v1(
            view->widget, view->accessible_name.data(),
            static_cast<uint32_t>(view->accessible_name.size())) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_description_v1(
            view->widget, view->accessible_description.data(),
            static_cast<uint32_t>(view->accessible_description.size())) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessibility_role_v1(
            view->widget, PLAINROOT_UI_WIDGET_CHART) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_render_callback_v1(
            view->widget, render_graph, view.get()) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_input_callbacks_v1(
            view->widget, handle_graph_input, nullptr, nullptr, view.get()) !=
            PLAINROOT_UI_RESULT_OK) {
      if (view->widget != nullptr)
        (void)plainroot_ui_widget_destroy_subtree_v1(view->widget);
      write_error(error_buffer, error_buffer_size,
                  "unable to create the graph UI widget");
      return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UI_ERROR;
    }
    if (!reconcile_selection(view.get(), false)) {
      (void)plainroot_ui_widget_destroy_subtree_v1(view->widget);
      write_error(error_buffer, error_buffer_size,
                  "unable to initialize graph selection");
      return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INTERNAL_ERROR;
    }
    *output = view.release();
    write_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK;
  } catch (const std::bad_alloc &) {
    write_error(error_buffer, error_buffer_size,
                "out of memory creating graph view");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    write_error(error_buffer, error_buffer_size,
                "unexpected error creating graph view");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_ui_widget *plainroot_toolkit_graph_view_get_widget_v1(
    const plainroot_toolkit_graph_view *view) {
  return view == nullptr ? nullptr : view->widget;
}

extern "C" plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_refresh_v1(
    plainroot_toolkit_graph_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || view->document == nullptr) {
    write_error(error_buffer, error_buffer_size, "invalid graph view");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INVALID_ARGUMENT;
  }
  uint32_t chart_type = 0;
  if (!supported_chart(view->document, &chart_type)) {
    write_error(error_buffer, error_buffer_size,
                "supported charts are Cartesian and single-layer pie charts");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_UNSUPPORTED_CHART;
  }
  try {
    view->chart_type = chart_type;
    if (!reconcile_selection(view, true)) {
      write_error(error_buffer, error_buffer_size,
                  "unable to refresh graph selection");
      return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INTERNAL_ERROR;
    }
    write_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK;
  } catch (const std::bad_alloc &) {
    write_error(error_buffer, error_buffer_size,
                "out of memory refreshing graph view");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    write_error(error_buffer, error_buffer_size,
                "unexpected error refreshing graph view");
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_graph_view_result_v1
plainroot_toolkit_graph_view_get_selection_v1(
    const plainroot_toolkit_graph_view *view,
    plainroot_toolkit_graph_view_selection_v1 *selection) {
  constexpr size_t required_size =
      offsetof(plainroot_toolkit_graph_view_selection_v1, y) +
      sizeof(selection->y);
  if (view == nullptr || selection == nullptr ||
      selection->struct_size < required_size)
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_INVALID_ARGUMENT;
  if (!view->has_selection)
    return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_NOT_FOUND;
  selection->layer_id_utf8 = view->selected_layer.data();
  selection->layer_id_length = view->selected_layer.size();
  selection->datum_id = view->selected_datum_id;
  selection->x = view->selected_x;
  selection->y = view->selected_y;
  return PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK;
}

extern "C" void plainroot_toolkit_graph_view_destroy_v1(
    plainroot_toolkit_graph_view *view) {
  if (view == nullptr) return;
  if (view->widget != nullptr) {
    (void)plainroot_ui_widget_destroy_subtree_v1(view->widget);
    view->widget = nullptr;
  }
  delete view;
}

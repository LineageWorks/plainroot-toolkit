#include <plainroot/render/canvas.hpp>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace {

using plainroot::render::Canvas2D;
using plainroot::render::Color;
using plainroot::render::Gradient;
using plainroot::render::GradientKind;
using plainroot::render::GradientStop;
using plainroot::render::Path;
using plainroot::render::Point;
using plainroot::render::Rect;

struct Demo {
  plainroot_toolkit_application* application = nullptr;
  plainroot_toolkit_window* window = nullptr;
  plainroot_ui_context* context = nullptr;
  std::chrono::steady_clock::time_point started{};
  bool animation_active = false;
};

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_context* create_context(plainroot_toolkit_font_set* fonts) {
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0)
    return nullptr;
  plainroot_toolkit_font_face_info_v1 face{};
  face.struct_size = sizeof(face);
  if (!plainroot_toolkit_font_set_face_v1(fonts, 0, &face)) return nullptr;

  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = face.font_data;
  options.font_data_size = face.font_data_size;
  options.font_face_index = face.face_index;
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.language = "en";
  return plainroot_ui_context_create_v1(&options);
}

int draw_canvas(void* user_data, const plainroot_ui_rect_v1* widget_bounds,
                const plainroot_ui_theme_v1*,
                plainroot_render_command_list_v2* commands) {
  auto* demo = static_cast<Demo*>(user_data);
  if (demo == nullptr || widget_bounds == nullptr || commands == nullptr)
    return 0;

  const Rect bounds{widget_bounds->x, widget_bounds->y,
                    widget_bounds->width, widget_bounds->height};
  Canvas2D canvas(commands, bounds);
  if (!canvas.ok()) return 0;

  const auto now = std::chrono::steady_clock::now();
  const float time = std::chrono::duration<float>(now - demo->started).count();
  const double inset = 16.0;
  const Rect inner{bounds.x + inset, bounds.y + inset,
                   std::max(0.0, bounds.width - inset * 2.0),
                   std::max(0.0, bounds.height - inset * 2.0)};

  if (!canvas.fill_rect(bounds, {0.055F, 0.075F, 0.12F, 1.0F}, 24.0F))
    return 0;

  const std::array<GradientStop, 3> stops{{
      {0.0, {0.25F, 0.54F, 0.95F, 1.0F}},
      {0.55, {0.61F, 0.36F, 0.94F, 1.0F}},
      {1.0, {0.95F, 0.36F, 0.63F, 1.0F}},
  }};
  const Gradient gradient{GradientKind::linear, {0.0F, 0.0F, 1.0F, 1.0F},
                          stops};
  if (inner.width <= 0.0 || inner.height <= 0.0) return canvas.finish();
  const double tile_width = std::min(340.0, inner.width * 0.38);
  const double tile_height = std::min(170.0, inner.height * 0.3);
  const Rect tile{inner.x + inner.width * 0.07,
                  inner.y + inner.height * 0.08,
                  tile_width, tile_height};
  if (!canvas.fill_gradient_rect(tile, gradient)) return 0;

  Path curve;
  const double start_x = inner.x + inner.width * 0.07;
  const double start_y = inner.y + inner.height * 0.57;
  const double curve_width = std::min(360.0, inner.width * 0.42);
  curve.move_to({start_x, start_y})
      .cubic_to({start_x + curve_width * 0.28, start_y - 76.0},
                {start_x + curve_width * 0.68, start_y + 76.0},
                {start_x + curve_width, start_y});
  if (!canvas.stroke_path(curve, {0.94F, 0.92F, 1.0F, 1.0F}, 5.0F))
    return 0;

  const double trace_y = inner.y + inner.height * 0.84;
  const std::array<plainroot::render::PolylinePoint, 4> trace{{
      {inner.x + inner.width * 0.12, trace_y + 18.0,
       {0.25F, 0.76F, 0.95F, 1.0F}},
      {inner.x + inner.width * 0.3, trace_y - 16.0,
       {0.48F, 0.65F, 0.98F, 1.0F}},
      {inner.x + inner.width * 0.48, trace_y + 20.0,
       {0.72F, 0.5F, 0.94F, 1.0F}},
      {inner.x + inner.width * 0.66, trace_y - 8.0,
       {0.95F, 0.42F, 0.72F, 1.0F}},
  }};
  if (!canvas.stroke_polyline(trace, 8.0F)) return 0;

  {
    auto clip = canvas.push_clip(
        {inner.x + inner.width * 0.56, inner.y,
         inner.width * 0.44,
         inner.height});
    if (!clip) return 0;
    const double center_x = inner.x + inner.width * 0.76 +
        std::min(54.0, inner.width * 0.07) * std::sin(time * 1.4);
    const double center_y = inner.y + inner.height * 0.28 +
        std::min(38.0, inner.height * 0.07) * std::cos(time * 1.1);
    if (!canvas.fill_ellipse({center_x - 26.0, center_y - 26.0, 52.0, 52.0},
                             {0.35F, 0.82F, 0.74F, 0.95F}))
      return 0;
    if (!canvas.stroke_arc(
            {center_x - 40.0, center_y - 40.0, 80.0, 80.0},
            {.start_turn = 0.05F, .sweep_turn = 0.76F,
             .stroke_width = 3.0F},
            {0.74F, 0.9F, 1.0F, 0.9F}))
      return 0;
  }

  return canvas.finish() ? 1 : 0;
}

bool build_ui(Demo* demo) {
  auto* padding = plainroot_ui_padding_create_v1(
      demo->context, 20.0F, 20.0F, 20.0F, 20.0F, 1.0F);
  auto* content = plainroot_ui_box_create_v1(
      demo->context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  static constexpr char title_text[] = "Native C++ Canvas2D";
  static constexpr char description_text[] =
      "Paths, gradients, clips, and animated shapes through plainroot-render";
  auto* title = plainroot_ui_label_create_v1(
      demo->context, title_text, sizeof(title_text) - 1,
      PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  auto* description = plainroot_ui_label_create_v1(
      demo->context, description_text, sizeof(description_text) - 1,
      PLAINROOT_UI_COLOR_TEXT_SECONDARY, 0.0F);
  auto* viewport = plainroot_ui_vertical_scroll_area_create_v1(
      demo->context, 0.0F, 280.0F, 1.0F);
  auto* drawing = plainroot_ui_box_create_v1(
      demo->context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);

  return padding != nullptr && content != nullptr && title != nullptr &&
         description != nullptr && viewport != nullptr && drawing != nullptr &&
         plainroot_ui_widget_set_minimum_size_v1(drawing, 0.0F, 1200.0F) ==
             PLAINROOT_UI_RESULT_OK &&
         plainroot_ui_widget_set_render_callback_v1(
             drawing, draw_canvas, demo) == PLAINROOT_UI_RESULT_OK &&
         add_child(padding, content) && add_child(content, title) &&
         add_child(content, description) && add_child(content, viewport) &&
         add_child(viewport, drawing) &&
         plainroot_ui_context_set_root_v1(demo->context, padding) ==
             PLAINROOT_UI_RESULT_OK;
}

void cleanup(Demo* demo) {
  if (demo == nullptr) return;
  if (demo->window != nullptr) {
    if (demo->animation_active)
      (void)plainroot_toolkit_window_set_animation_active_v1(demo->window, 0U);
    (void)plainroot_toolkit_window_destroy(demo->window);
    demo->window = nullptr;
  }
  if (demo->application != nullptr) {
    plainroot_toolkit_application_destroy(demo->application);
    demo->application = nullptr;
  }
  plainroot_ui_context_destroy(demo->context);
  demo->context = nullptr;
}

}  // namespace

int main() {
  Demo demo;
  std::array<char, 512> error{};
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = "en";
  auto* fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  demo.context = create_context(fonts);
  plainroot_toolkit_font_set_destroy(fonts);
  if (demo.context == nullptr || !build_ui(&demo)) {
    std::fprintf(stderr,
                 "plainroot-toolkit-cpp-canvas-demo: unable to create the UI\n");
    cleanup(&demo);
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  demo.application = plainroot_toolkit_application_create_v1(
      &application_options, error.data(), error.size());
  if (demo.application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-cpp-canvas-demo: %s\n",
                 error.data());
    cleanup(&demo);
    return 1;
  }

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Native C++ Canvas2D";
  window_options.app_id = "org.plainroot.ToolkitCppCanvasDemo";
  window_options.initial_width = 920;
  window_options.initial_height = 620;
  window_options.minimum_width = 360;
  window_options.minimum_height = 420;
  window_options.ui_context = demo.context;
  if (plainroot_toolkit_window_create_v1(
          demo.application, &window_options, nullptr, nullptr, &demo.window,
          error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-cpp-canvas-demo: %s\n",
                 error.data());
    cleanup(&demo);
    return 1;
  }

  demo.started = std::chrono::steady_clock::now();
  if (plainroot_toolkit_window_set_animation_active_v1(demo.window, 1U) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr,
                 "plainroot-toolkit-cpp-canvas-demo: unable to start animation\n");
    cleanup(&demo);
    return 1;
  }
  demo.animation_active = true;
  const auto result = plainroot_toolkit_application_run_v1(
      demo.application, error.data(), error.size());
  cleanup(&demo);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-cpp-canvas-demo: %s\n",
                 error.data());
    return 1;
  }
  return 0;
}

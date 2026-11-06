#include <plainroot/toolkit/toolkit.h>
#include <plainroot/toolkit_lua/canvas_view.h>
#include <plainroot/ui/widgets.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>

#ifndef PLAINROOT_TOOLKIT_CANVAS_DEMO_STATIC_PATH
#error "Canvas demo script paths must be configured by Meson"
#endif
#ifndef PLAINROOT_TOOLKIT_CANVAS_DEMO_ANIMATED_PATH
#error "Canvas demo script paths must be configured by Meson"
#endif

namespace {

struct Resources {
  plainroot_toolkit_application *application = nullptr;
  plainroot_toolkit_window *window = nullptr;
  plainroot_ui_context *context = nullptr;
  plainroot_toolkit_lua_canvas_view *static_view = nullptr;
  plainroot_toolkit_lua_canvas_view *animated_view = nullptr;
  plainroot_ui_widget *static_widget = nullptr;
  plainroot_ui_widget *animated_widget = nullptr;
  plainroot_ui_widget *animation_button = nullptr;
  std::array<plainroot_canvas_lua_value_v1, 1> animation_data{};
  bool animation_active = false;
};

void set_error(char *buffer, size_t capacity, const char *message) {
  if (buffer != nullptr && capacity != 0)
    std::snprintf(buffer, capacity, "%s", message == nullptr ? "" : message);
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_context *create_ui_context(plainroot_toolkit_font_set *font_set) {
  if (font_set == nullptr ||
      plainroot_toolkit_font_set_face_count(font_set) == 0)
    return nullptr;
  plainroot_toolkit_font_face_info_v1 font{};
  font.struct_size = sizeof(font);
  if (!plainroot_toolkit_font_set_face_v1(font_set, 0, &font))
    return nullptr;
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.font_data;
  options.font_data_size = font.font_data_size;
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.language = "en";
  return plainroot_ui_context_create_v1(&options);
}

int provide_animation_frame(void *user_data, const plainroot_ui_rect_v1 *,
                            const plainroot_ui_theme_v1 *,
                            plainroot_canvas_lua_context_v1 *context) {
  auto *resources = static_cast<Resources *>(user_data);
  if (resources == nullptr || context == nullptr)
    return 0;

  plainroot_toolkit_window_state_v1 state{};
  state.struct_size = sizeof(state);
  if (resources->window != nullptr &&
      plainroot_toolkit_window_get_state(resources->window, &state) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      std::isfinite(state.scale) && state.scale > 0.0F)
    context->area.scale = state.scale;

  static constexpr char level_name[] = "level";
  auto &level = resources->animation_data[0];
  level = {};
  level.struct_size = sizeof(level);
  level.type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
  level.name = level_name;
  level.name_length = sizeof(level_name) - 1;
  level.number_value = 0.5 + 0.42 * std::sin(context->time_seconds * 1.3);
  context->data = resources->animation_data.data();
  context->data_count = 1;
  return 1;
}

void animation_button_activated(void *user_data, plainroot_ui_widget *button) {
  auto *resources = static_cast<Resources *>(user_data);
  if (resources == nullptr || button == nullptr || resources->window == nullptr)
    return;

  const bool next_active = !resources->animation_active;
  if (plainroot_toolkit_window_set_animation_active_v1(resources->window,
                                                       next_active ? 1U : 0U) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    return;
  resources->animation_active = next_active;
  const char *label = next_active ? "Pause animation" : "Resume animation";
  (void)plainroot_ui_widget_set_text_v1(
      button, label, static_cast<uint32_t>(std::string_view(label).size()));
}

bool create_view(const char *path,
                 plainroot_toolkit_lua_canvas_frame_fn frame_callback,
                 Resources *resources, plainroot_toolkit_lua_canvas_view **view,
                 char *error, size_t error_size) {
  return plainroot_toolkit_lua_canvas_view_create_v1(
             path, nullptr, frame_callback, resources, view, error,
             error_size) == PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK;
}

bool build_ui(Resources *resources, char *error, size_t error_size) {
  auto *padding = plainroot_ui_padding_create_v1(resources->context, 16.0F,
                                                 16.0F, 16.0F, 16.0F, 1.0F);
  auto *content = plainroot_ui_box_create_v1(
      resources->context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
  auto *title =
      plainroot_ui_label_create_v1(resources->context, "Canvas Lua", 10,
                                   PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  auto *toolbar = plainroot_ui_box_create_v1(
      resources->context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto *description = plainroot_ui_label_create_v1(
      resources->context, "Static drawing and a time-driven view", 37,
      PLAINROOT_UI_COLOR_TEXT_SECONDARY, 1.0F);
  resources->animation_button = plainroot_ui_button_create_v1(
      resources->context, "Pause animation", 15, 0.0F,
      animation_button_activated, resources);
  auto *views = plainroot_ui_adaptive_box_create_v1(
      resources->context, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_AXIS_HORIZONTAL, 680.0F, 16.0F, 1.0F);
  auto *static_card = plainroot_ui_card_create_v1(
      resources->context, PLAINROOT_UI_CARD_ELEVATED, 1.0F);
  auto *animated_card = plainroot_ui_card_create_v1(
      resources->context, PLAINROOT_UI_CARD_ELEVATED, 1.0F);
  auto *static_heading =
      plainroot_ui_label_create_v1(resources->context, "Static view", 11,
                                   PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  auto *animated_heading =
      plainroot_ui_label_create_v1(resources->context, "Animated view", 13,
                                   PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0.0F);
  resources->static_widget = plainroot_ui_box_create_v1(
      resources->context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.0F, 1.0F);
  resources->animated_widget = plainroot_ui_box_create_v1(
      resources->context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.0F, 1.0F);

  const bool widgets_created =
      padding != nullptr && content != nullptr && title != nullptr &&
      toolbar != nullptr && description != nullptr &&
      resources->animation_button != nullptr && views != nullptr &&
      static_card != nullptr && animated_card != nullptr &&
      static_heading != nullptr && animated_heading != nullptr &&
      resources->static_widget != nullptr &&
      resources->animated_widget != nullptr;
  if (!widgets_created ||
      plainroot_ui_label_set_typography_v1(
          title, PLAINROOT_UI_LABEL_HEADLINE_SMALL) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(resources->animation_button,
                                       PLAINROOT_UI_BUTTON_STYLE_FILLED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          resources->static_widget, 220.0F, 144.0F) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(resources->animated_widget,
                                              220.0F, 144.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          resources->static_widget,
          plainroot_toolkit_lua_canvas_view_render_callback_v1,
          resources->static_view) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          resources->animated_widget,
          plainroot_toolkit_lua_canvas_view_render_callback_v1,
          resources->animated_view) != PLAINROOT_UI_RESULT_OK ||
      !add_child(padding, content) || !add_child(content, title) ||
      !add_child(content, toolbar) || !add_child(toolbar, description) ||
      !add_child(toolbar, resources->animation_button) ||
      !add_child(content, views) || !add_child(views, static_card) ||
      !add_child(views, animated_card) ||
      !add_child(static_card, static_heading) ||
      !add_child(static_card, resources->static_widget) ||
      !add_child(animated_card, animated_heading) ||
      !add_child(animated_card, resources->animated_widget) ||
      plainroot_ui_context_set_root_v1(resources->context, padding) !=
          PLAINROOT_UI_RESULT_OK) {
    set_error(error, error_size, "unable to build the Canvas demo UI");
    return false;
  }
  return true;
}

void cleanup(Resources *resources) {
  if (resources->window != nullptr) {
    if (resources->animation_active)
      (void)plainroot_toolkit_window_set_animation_active_v1(resources->window,
                                                             0U);
    if (resources->static_widget != nullptr)
      (void)plainroot_ui_widget_set_render_callback_v1(resources->static_widget,
                                                       nullptr, nullptr);
    if (resources->animated_widget != nullptr)
      (void)plainroot_ui_widget_set_render_callback_v1(
          resources->animated_widget, nullptr, nullptr);
    plainroot_toolkit_window_destroy(resources->window);
    resources->window = nullptr;
  }
  if (resources->application != nullptr) {
    plainroot_toolkit_application_destroy(resources->application);
    resources->application = nullptr;
  }
  plainroot_toolkit_lua_canvas_view_destroy(resources->static_view);
  resources->static_view = nullptr;
  plainroot_toolkit_lua_canvas_view_destroy(resources->animated_view);
  resources->animated_view = nullptr;
  plainroot_ui_context_destroy(resources->context);
  resources->context = nullptr;
}

} // namespace

int main() {
  Resources resources;
  std::array<char, 512> error{};
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = "en";
  auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  resources.context = create_ui_context(fonts);
  plainroot_toolkit_font_set_destroy(fonts);
  if (resources.context == nullptr ||
      !create_view(PLAINROOT_TOOLKIT_CANVAS_DEMO_STATIC_PATH, nullptr,
                   &resources, &resources.static_view, error.data(),
                   error.size()) ||
      !create_view(PLAINROOT_TOOLKIT_CANVAS_DEMO_ANIMATED_PATH,
                   provide_animation_frame, &resources,
                   &resources.animated_view, error.data(), error.size()) ||
      !build_ui(&resources, error.data(), error.size())) {
    std::fprintf(stderr, "plainroot-toolkit-canvas-demo: %s\n",
                 error[0] == '\0' ? "unable to initialize the demo"
                                  : error.data());
    cleanup(&resources);
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  resources.application = plainroot_toolkit_application_create_v1(
      &application_options, error.data(), error.size());
  if (resources.application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-canvas-demo: %s\n", error.data());
    cleanup(&resources);
    return 1;
  }
  if (plainroot_toolkit_application_follow_active_theme_v1(
          resources.application, resources.context, error.data(),
          error.size()) != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-canvas-demo: %s\n", error.data());

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Canvas Lua Adapter Demo";
  window_options.app_id = "org.plainroot.ToolkitCanvasDemo";
  window_options.initial_width = 920;
  window_options.initial_height = 620;
  window_options.minimum_width = 320;
  window_options.minimum_height = 360;
  window_options.ui_context = resources.context;
  plainroot_toolkit_window *window = nullptr;
  if (plainroot_toolkit_window_create_v1(
          resources.application, &window_options, nullptr, nullptr, &window,
          error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-canvas-demo: %s\n", error.data());
    cleanup(&resources);
    return 1;
  }
  resources.window = window;
  if (plainroot_toolkit_window_set_animation_active_v1(window, 1U) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr,
                 "plainroot-toolkit-canvas-demo: unable to start animation\n");
    cleanup(&resources);
    return 1;
  }
  resources.animation_active = true;

  const auto result = plainroot_toolkit_application_run_v1(
      resources.application, error.data(), error.size());
  cleanup(&resources);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-canvas-demo: %s\n", error.data());
    return 1;
  }
  return 0;
}

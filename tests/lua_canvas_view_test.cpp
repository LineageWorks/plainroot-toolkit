#include <plainroot/toolkit_lua/canvas_view.h>
#include <plainroot/render/text.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,             \
                   #condition);                                                \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

struct ContextDeleter {
  void operator()(plainroot_ui_context *context) const {
    plainroot_ui_context_destroy(context);
  }
};
using Context = std::unique_ptr<plainroot_ui_context, ContextDeleter>;

struct CommandsDeleter {
  void operator()(plainroot_render_command_list_v2 *commands) const {
    plainroot_render_command_list_v2_destroy(commands);
  }
};
using Commands =
    std::unique_ptr<plainroot_render_command_list_v2, CommandsDeleter>;

struct CanvasViewDeleter {
  void operator()(plainroot_toolkit_lua_canvas_view *view) const {
    plainroot_toolkit_lua_canvas_view_destroy(view);
  }
};
using CanvasView =
    std::unique_ptr<plainroot_toolkit_lua_canvas_view, CanvasViewDeleter>;

struct TextContextDeleter {
  void operator()(plainroot_render_text_context *context) const {
    plainroot_render_text_context_destroy(context);
  }
};
using TextContext =
    std::unique_ptr<plainroot_render_text_context, TextContextDeleter>;

struct TextLayoutDeleter {
  void operator()(plainroot_render_text_layout *layout) const {
    plainroot_render_text_layout_destroy(layout);
  }
};
using TextLayout =
    std::unique_ptr<plainroot_render_text_layout, TextLayoutDeleter>;

struct TempDirectory {
  std::filesystem::path path;

  TempDirectory() {
    std::string pattern = "/tmp/plainroot-toolkit-canvas-XXXXXX";
    std::vector<char> writable(pattern.begin(), pattern.end());
    writable.push_back('\0');
    char *result = ::mkdtemp(writable.data());
    if (result != nullptr)
      path = result;
  }

  ~TempDirectory() {
    if (!path.empty()) {
      std::error_code error;
      std::filesystem::remove_all(path, error);
    }
  }
};

struct FrameData {
  double level = 27.0;
  double time = 12.5;
  double delta = 0.02;
  uint64_t frame_index = 77;
  float scale = 2.0F;
  uint32_t calls = 0;
  bool decline = false;
  bool provide_image = false;
  bool provide_text = false;
  float last_width = 0.0F;
  float primary[4]{};
  plainroot_canvas_lua_image_resource_v1 image_resource{};
  plainroot_canvas_lua_text_layout_resource_v1 text_resource{};
};

std::vector<char> load_test_font() {
  std::array<std::string, 3> paths{
      std::getenv("PLAINROOT_UI_TEST_FONT") == nullptr
          ? ""
          : std::getenv("PLAINROOT_UI_TEST_FONT"),
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf"};
  for (const auto &path : paths) {
    if (path.empty())
      continue;
    std::ifstream input(path, std::ios::binary);
    if (!input)
      continue;
    std::vector<char> data{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};
    if (!data.empty())
      return data;
  }
  return {};
}

int provide_frame(void *user_data, const plainroot_ui_rect_v1 *bounds,
                  const plainroot_ui_theme_v1 *theme,
                  plainroot_canvas_lua_context_v1 *context) {
  auto *frame = static_cast<FrameData *>(user_data);
  ++frame->calls;
  frame->last_width = bounds->width;
  std::copy(theme->colors[PLAINROOT_UI_COLOR_ACCENT],
            theme->colors[PLAINROOT_UI_COLOR_ACCENT] + 4, frame->primary);
  if (frame->decline)
    return 0;

  context->area.scale = frame->scale;
  context->time_seconds = frame->time;
  context->delta_seconds = frame->delta;
  context->frame_index = frame->frame_index;
  static const char level_name[] = "level";
  static thread_local plainroot_canvas_lua_value_v1 level;
  level = {};
  level.struct_size = sizeof(level);
  level.type = PLAINROOT_CANVAS_LUA_VALUE_NUMBER;
  level.name = level_name;
  level.name_length = sizeof(level_name) - 1;
  level.number_value = frame->level;
  context->data = &level;
  context->data_count = 1;
  if (frame->provide_image) {
    context->images = &frame->image_resource;
    context->image_count = 1;
  }
  if (frame->provide_text) {
    context->text_layouts = &frame->text_resource;
    context->text_layout_count = 1;
  }
  return 1;
}

bool write_script(const std::filesystem::path &path, std::string_view script) {
  std::ofstream output(path, std::ios::binary);
  output.write(script.data(), static_cast<std::streamsize>(script.size()));
  return output.good();
}

plainroot_render_command_v2
get_command(const plainroot_render_command_list_v2 *commands, size_t index) {
  plainroot_render_command_v2 command{};
  command.struct_size = sizeof(command);
  CHECK(plainroot_render_command_list_v2_get(commands, index, &command) != 0);
  return command;
}

bool emit(plainroot_ui_context *context,
          plainroot_render_command_list_v2 *commands) {
  return plainroot_ui_context_emit_v1(context, commands) ==
         PLAINROOT_UI_RESULT_OK;
}

} // namespace

int main() {
  CHECK(plainroot_toolkit_lua_canvas_abi_version() ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_ABI_VERSION);
  TempDirectory temporary;
  if (temporary.path.empty()) {
    std::fprintf(stderr, "unable to create temporary test directory\n");
    return EXIT_FAILURE;
  }

  const auto initial_script = temporary.path / "initial.lua";
  const auto replacement_script = temporary.path / "replacement.lua";
  const auto invalid_script = temporary.path / "invalid.lua";
  const auto path_script = temporary.path / "paths.lua";
  const auto transform_script = temporary.path / "transforms.lua";
  const auto resource_script = temporary.path / "host-image.lua";
  const auto text_script = temporary.path / "host-text.lua";
  CHECK(write_script(initial_script, R"lua(
return {
  api_version = 1,
  bar_count = 23,
  render = function(ctx, canvas)
    canvas.rect(2, 3, ctx.data.level + ctx.area.scale,
                ctx.area.height * 0.25, ctx.theme.colors.primary)
  end,
}
)lua"));
  CHECK(write_script(transform_script, R"lua(
return {
  api_version = 1,
  render = function(ctx, canvas)
    canvas.push_transform(1, 0, 0, 1, 6, 9)
    canvas.rect(2, 3, 10, 12, ctx.theme.colors.primary)
    canvas.pop_transform()
  end,
}
)lua"));
  CHECK(write_script(resource_script, R"lua(
return {
  api_version = 1,
  render = function(ctx, canvas)
    assert(ctx.images.logo)
    canvas.image("logo", 7, 8, 20, 16)
  end,
}
)lua"));
  CHECK(write_script(text_script, R"lua(
return {
  api_version = 1,
  render = function(ctx, canvas)
    assert(ctx.text_layouts.headline)
    canvas.text("headline", 7, 24, ctx.theme.colors.on_surface)
  end,
}
)lua"));
  CHECK(write_script(replacement_script, R"lua(
return {
  api_version = 1,
  render = function(ctx, canvas)
    canvas.rect(5, 6, ctx.data.level + ctx.frame,
                ctx.area.height * 0.5, ctx.theme.colors.accent)
  end,
}
)lua"));
  CHECK(write_script(invalid_script,
                     "return {api_version=2, render=function() end}"));
  CHECK(write_script(path_script, R"lua(
return {
  api_version = 1,
  render = function(ctx, canvas)
    canvas.path({
      {type = "move", x = 4, y = 5},
      {type = "line", x = 32, y = 5},
      {type = "line", x = 18, y = 27},
      {type = "close"},
    }, {fill = ctx.theme.colors.primary, fill_rule = "evenodd"})
    canvas.path({
      {type = "move", x = 8, y = 40},
      {type = "line", x = 40, y = 40},
    }, {stroke = ctx.theme.colors.accent, stroke_width = 3,
        cap = "round", join = "bevel"})
  end,
}
)lua"));

  FrameData frame;
  plainroot_toolkit_lua_canvas_view *raw_view = nullptr;
  char error[512]{};
  CHECK(plainroot_toolkit_lua_canvas_view_create_v1(
            nullptr, nullptr, provide_frame, &frame, &raw_view, error,
            sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT);
  CHECK(raw_view == nullptr);
  plainroot_canvas_lua_options_v1 invalid_options{};
  invalid_options.struct_size = sizeof(invalid_options);
  invalid_options.max_memory_bytes = 64U * 1024U * 1024U + 1U;
  raw_view = reinterpret_cast<plainroot_toolkit_lua_canvas_view *>(1);
  CHECK(plainroot_toolkit_lua_canvas_view_create_v1(
            initial_script.c_str(), &invalid_options, provide_frame, &frame,
            &raw_view, error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT);
  CHECK(raw_view == nullptr);
  CHECK(plainroot_toolkit_lua_canvas_view_create_v1(
            initial_script.c_str(), nullptr, provide_frame, &frame, &raw_view,
            error, sizeof(error)) == PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CanvasView view(raw_view);
  CHECK(view != nullptr);
  CHECK(error[0] == '\0');
  uint32_t requested_bars = 0;
  CHECK(plainroot_toolkit_lua_canvas_view_get_bar_count_v1(view.get(),
                                                           &requested_bars) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CHECK(requested_bars == 23);

  plainroot_ui_context_options_v1 context_options{};
  context_options.struct_size = sizeof(context_options);
  const auto font = load_test_font();
  CHECK(!font.empty());
  if (font.empty())
    return EXIT_FAILURE;
  plainroot_render_text_context_options_v1 text_context_options{};
  text_context_options.struct_size = sizeof(text_context_options);
  text_context_options.font_data = font.data();
  text_context_options.font_data_size = font.size();
  TextContext text_context(
      plainroot_render_text_context_create_v1(&text_context_options));
  CHECK(text_context != nullptr);
  if (text_context == nullptr)
    return EXIT_FAILURE;
  static constexpr char headline[] = "Canvas adapter text";
  plainroot_render_text_layout_options_v1 text_layout_options{};
  text_layout_options.struct_size = sizeof(text_layout_options);
  text_layout_options.utf8 = headline;
  text_layout_options.utf8_length = sizeof(headline) - 1;
  text_layout_options.font_size = 16.0F;
  text_layout_options.direction = PLAINROOT_RENDER_TEXT_LTR;
  text_layout_options.language = "en";
  TextLayout text_layout(plainroot_render_text_layout_create_v1(
      text_context.get(), &text_layout_options));
  CHECK(text_layout != nullptr);
  if (text_layout == nullptr)
    return EXIT_FAILURE;
  static constexpr char text_name[] = "headline";
  frame.text_resource = {
      sizeof(plainroot_canvas_lua_text_layout_resource_v1), text_name,
      sizeof(text_name) - 1, text_layout.get()};
  context_options.font_data = font.data();
  context_options.font_data_size = font.size();
  context_options.text_direction = PLAINROOT_UI_TEXT_LTR;
  Context context(plainroot_ui_context_create_v1(&context_options));
  CHECK(context != nullptr);
  auto *root = plainroot_ui_box_create_v1(
      context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  CHECK(root != nullptr);
  CHECK(plainroot_ui_widget_set_render_callback_v1(
            root, plainroot_toolkit_lua_canvas_view_render_callback_v1,
            view.get()) == PLAINROOT_UI_RESULT_OK);
  CHECK(plainroot_ui_context_set_root_v1(context.get(), root) ==
        PLAINROOT_UI_RESULT_OK);
  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0.0F, 0.0F, 120.0F, 80.0F};
  CHECK(plainroot_ui_context_layout_v1(context.get(), &bounds) ==
        PLAINROOT_UI_RESULT_OK);
  Commands commands(plainroot_render_command_list_v2_create());
  CHECK(commands != nullptr);
  CHECK(emit(context.get(), commands.get()));
  CHECK(frame.calls == 1);
  CHECK(frame.last_width == 120.0F);
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 2);
  // UI emits the root surface first; the Canvas command follows it.
  const auto first = get_command(commands.get(), 1);
  CHECK(first.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE);
  CHECK(first.base.x == 2.0F);
  CHECK(first.base.y == 3.0F);
  CHECK(first.base.width == 29.0F);
  CHECK(first.base.height == 20.0F);
  CHECK(first.base.has_clip == 1);
  CHECK(first.base.clip_x == 0.0F);
  CHECK(first.base.clip_y == 0.0F);
  CHECK(first.base.clip_width == 120.0F);
  CHECK(first.base.clip_height == 80.0F);
  for (size_t index = 0; index < 4; ++index)
    CHECK(std::abs(first.base.color[index] - frame.primary[index]) < 0.001F);

  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), replacement_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CHECK(error[0] == '\0');
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 2);
  const auto replacement = get_command(commands.get(), 1);
  CHECK(replacement.base.x == 5.0F);
  CHECK(replacement.base.y == 6.0F);
  CHECK(replacement.base.width == 104.0F);
  CHECK(replacement.base.height == 40.0F);

  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), invalid_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR);
  CHECK(error[0] != '\0');
  char last_error[512]{};
  CHECK(plainroot_toolkit_lua_canvas_view_get_error_v1(view.get(), last_error,
                                                       sizeof(last_error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CHECK(last_error[0] != '\0');
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 2);
  CHECK(get_command(commands.get(), 1).base.width == 104.0F);

  // New path commands cross the optional adapter and the UI callback's
  // temporary command list with their owned payload and widget clip intact.
  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), path_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CHECK(error[0] == '\0');
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 3);
  const auto path_fill = get_command(commands.get(), 1);
  const auto path_stroke = get_command(commands.get(), 2);
  CHECK(path_fill.base.type == PLAINROOT_RENDER_COMMAND_PATH_FILL);
  CHECK(path_fill.base.bar_count == 4);
  CHECK(path_fill.base.bar_channel == PLAINROOT_RENDER_PATH_FILL_EVEN_ODD);
  CHECK(path_fill.base.spectrum != nullptr);
  CHECK(path_fill.base.spectrum_count == 28);
  CHECK(path_fill.base.has_clip == 1);
  CHECK(path_fill.base.clip_x == 0.0F);
  CHECK(path_fill.base.clip_y == 0.0F);
  CHECK(path_fill.base.clip_width == 120.0F);
  CHECK(path_fill.base.clip_height == 80.0F);
  CHECK(path_stroke.base.type == PLAINROOT_RENDER_COMMAND_PATH_STROKE);
  CHECK(path_stroke.base.bar_channel == PLAINROOT_RENDER_PATH_JOIN_BEVEL);
  CHECK(path_stroke.base.bar_gap ==
        static_cast<float>(PLAINROOT_RENDER_PATH_CAP_ROUND));
  CHECK(path_stroke.base.has_clip == 1);
  CHECK(plainroot_render_command_v2_validate(&path_fill));
  CHECK(plainroot_render_command_v2_validate(&path_stroke));

  // Affine transform scopes are preserved alongside draw commands and keep
  // the UI callback's widget clip attached to the geometry.
  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), transform_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  plainroot_render_command_list_v2_clear(commands.get());
  const bool transform_emitted = emit(context.get(), commands.get());
  if (!transform_emitted) {
    char canvas_error[512]{};
    plainroot_toolkit_lua_canvas_view_get_error_v1(
        view.get(), canvas_error, sizeof(canvas_error));
    std::fprintf(stderr, "toolkit transform adapter failed: %s\n",
                 canvas_error);
  }
  CHECK(transform_emitted);
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 4);
  const auto transform_push = get_command(commands.get(), 1);
  const auto transformed_rect = get_command(commands.get(), 2);
  const auto transform_pop = get_command(commands.get(), 3);
  CHECK(transform_push.base.type == PLAINROOT_RENDER_COMMAND_PUSH_TRANSFORM);
  CHECK(transform_push.base.x == 6.0F && transform_push.base.y == 9.0F);
  CHECK(transform_pop.base.type == PLAINROOT_RENDER_COMMAND_POP_TRANSFORM);
  CHECK(transformed_rect.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE);
  CHECK(transformed_rect.base.has_clip == 1);
  CHECK(transformed_rect.base.clip_x == 0.0F);
  CHECK(transformed_rect.base.clip_y == 0.0F);
  CHECK(transformed_rect.base.clip_width == 120.0F);
  CHECK(transformed_rect.base.clip_height == 80.0F);

  // Host-provided image descriptors from the frame callback survive both
  // adapter rendering and UI command-list copying.
  static constexpr char image_name[] = "logo";
  frame.image_resource = {
      sizeof(plainroot_canvas_lua_image_resource_v1), image_name,
      sizeof(image_name) - 1, 777};
  frame.provide_image = true;
  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), resource_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 2);
  const auto image_command = get_command(commands.get(), 1);
  CHECK(image_command.base.type == PLAINROOT_RENDER_COMMAND_IMAGE);
  CHECK(image_command.image_id == 777);
  CHECK(image_command.base.x == 7.0F && image_command.base.y == 8.0F);
  CHECK(image_command.base.width == 20.0F &&
        image_command.base.height == 16.0F);
  CHECK(image_command.base.has_clip == 1);
  CHECK(plainroot_render_command_v2_validate(&image_command) != 0);

  // Named text layouts pass through the frame provider and survive the UI's
  // temporary command-list copy after the provider releases its handle.
  frame.provide_text = true;
  CHECK(plainroot_toolkit_lua_canvas_view_load_v1(
            view.get(), text_script.c_str(), error, sizeof(error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 2);
  const auto text_command = get_command(commands.get(), 1);
  CHECK(text_command.base.type == PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT);
  CHECK(text_command.base.x == 7.0F && text_command.base.y == 24.0F);
  CHECK(text_command.base.has_clip == 1);
  CHECK(text_command.layout == text_layout.get());
  const auto *retained_layout = text_command.layout;
  text_layout.reset();
  plainroot_render_text_metrics_v1 text_metrics{};
  text_metrics.struct_size = sizeof(text_metrics);
  CHECK(plainroot_render_text_layout_metrics_v1(retained_layout,
                                                &text_metrics) != 0);
  CHECK(text_metrics.advance_x > 0.0F);

  frame.decline = true;
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(!emit(context.get(), commands.get()));
  CHECK(plainroot_toolkit_lua_canvas_view_get_error_v1(view.get(), last_error,
                                                       sizeof(last_error)) ==
        PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK);
  CHECK(std::string_view(last_error).find("declined") !=
        std::string_view::npos);

  // Detach the callback before destroying its caller-owned adapter handle.
  frame.decline = false;
  CHECK(plainroot_ui_widget_set_render_callback_v1(root, nullptr, nullptr) ==
        PLAINROOT_UI_RESULT_OK);
  view.reset();
  CHECK(plainroot_ui_context_layout_v1(context.get(), &bounds) ==
        PLAINROOT_UI_RESULT_OK);
  plainroot_render_command_list_v2_clear(commands.get());
  CHECK(emit(context.get(), commands.get()));
  CHECK(plainroot_render_command_list_v2_count(commands.get()) == 1);

  if (failures != 0) {
    std::fprintf(stderr, "%d toolkit Canvas adapter check(s) failed\n",
                 failures);
    return EXIT_FAILURE;
  }
  std::puts("Toolkit Lua Canvas adapter tests passed");
  return EXIT_SUCCESS;
}

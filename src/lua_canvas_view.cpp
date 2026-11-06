#include <plainroot/toolkit_lua/canvas_view.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <new>

struct plainroot_toolkit_lua_canvas_view {
  plainroot_canvas_lua_view *canvas = nullptr;
  plainroot_toolkit_lua_canvas_frame_fn frame_callback = nullptr;
  void *user_data = nullptr;
  std::array<char, 512> error{};
  std::chrono::steady_clock::time_point started_at =
      std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point previous_frame{};
  uint64_t frame_index = 0;

  ~plainroot_toolkit_lua_canvas_view() {
    plainroot_canvas_lua_view_destroy(canvas);
  }
};

namespace {

void set_error(char *buffer, size_t capacity, const char *message) {
  if (buffer == nullptr || capacity == 0)
    return;
  std::snprintf(buffer, capacity, "%s", message == nullptr ? "" : message);
}

void set_view_error(plainroot_toolkit_lua_canvas_view *view,
                    const char *message) noexcept {
  if (view == nullptr)
    return;
  std::snprintf(view->error.data(), view->error.size(), "%s",
                message == nullptr ? "" : message);
}

bool valid_options(const plainroot_canvas_lua_options_v1 *options) {
  constexpr size_t maximum_memory = 64U * 1024U * 1024U;
  constexpr uint64_t maximum_instructions = 10000000U;
  constexpr uint32_t maximum_commands = 65536U;
  return options != nullptr && options->struct_size >= sizeof(*options) &&
         (options->max_memory_bytes == 0 ||
          options->max_memory_bytes <= maximum_memory) &&
         (options->max_instructions_per_call == 0 ||
          options->max_instructions_per_call <= maximum_instructions) &&
         (options->max_commands_per_call == 0 ||
          options->max_commands_per_call <= maximum_commands);
}

plainroot_toolkit_lua_canvas_result_v1
map_result(plainroot_canvas_lua_result_v1 result) {
  switch (result) {
  case PLAINROOT_CANVAS_LUA_RESULT_OK:
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK;
  case PLAINROOT_CANVAS_LUA_RESULT_INVALID_ARGUMENT:
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  case PLAINROOT_CANVAS_LUA_RESULT_OUT_OF_MEMORY:
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY;
  case PLAINROOT_CANVAS_LUA_RESULT_LIMIT_EXCEEDED:
  case PLAINROOT_CANVAS_LUA_RESULT_SCRIPT_ERROR:
  case PLAINROOT_CANVAS_LUA_RESULT_RENDER_ERROR:
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_RENDER_ERROR;
  }
  return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_RENDER_ERROR;
}

void make_canvas_theme(const plainroot_ui_theme_v1 &source,
                       plainroot_canvas_lua_theme_v1 *destination) {
  destination->struct_size = sizeof(*destination);
  destination->flags = 0;
  for (uint32_t role = 0; role < PLAINROOT_CANVAS_LUA_THEME_COLOR_COUNT; ++role)
    std::copy(source.colors[role], source.colors[role] + 4,
              destination->colors[role]);
  const float luminance =
      0.2126F * source.colors[PLAINROOT_UI_COLOR_CANVAS][0] +
      0.7152F * source.colors[PLAINROOT_UI_COLOR_CANVAS][1] +
      0.0722F * source.colors[PLAINROOT_UI_COLOR_CANVAS][2];
  if (luminance < 0.5F)
    destination->flags |= PLAINROOT_CANVAS_LUA_THEME_DARK;
}

} // namespace

extern "C" uint32_t plainroot_toolkit_lua_canvas_abi_version(void) {
  return PLAINROOT_TOOLKIT_LUA_CANVAS_ABI_VERSION;
}

extern "C" plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_create_v1(
    const char *source_path_utf8,
    const plainroot_canvas_lua_options_v1 *options,
    plainroot_toolkit_lua_canvas_frame_fn frame_callback, void *user_data,
    plainroot_toolkit_lua_canvas_view **output, char *error_buffer,
    size_t error_buffer_size) {
  if (output == nullptr) {
    set_error(error_buffer, error_buffer_size, "invalid Canvas view output");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  }
  *output = nullptr;
  if (source_path_utf8 == nullptr || source_path_utf8[0] == '\0') {
    set_error(error_buffer, error_buffer_size, "invalid Canvas view arguments");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  }
  plainroot_canvas_lua_options_v1 resolved_options{};
  if (options == nullptr) {
    if (plainroot_canvas_lua_options_default_v1(&resolved_options) !=
        PLAINROOT_CANVAS_LUA_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to initialize Canvas Lua defaults");
      return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
    }
    options = &resolved_options;
  }
  if (!valid_options(options)) {
    set_error(error_buffer, error_buffer_size,
              "invalid Canvas Lua execution limits");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  }
  try {
    auto view = std::make_unique<plainroot_toolkit_lua_canvas_view>();
    view->frame_callback = frame_callback;
    view->user_data = user_data;
    view->canvas = plainroot_canvas_lua_view_create_v1(options);
    if (view->canvas == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "unable to create the Canvas Lua view");
      return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY;
    }
    char canvas_error[512]{};
    const auto result = plainroot_canvas_lua_view_load_v1(
        view->canvas, source_path_utf8, canvas_error, sizeof(canvas_error));
    if (result != PLAINROOT_CANVAS_LUA_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, canvas_error);
      return map_result(result) ==
                     PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY
                 ? PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY
                 : PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR;
    }
    *output = view.release();
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory creating the Canvas Lua view");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error creating the Canvas Lua view");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR;
  }
}

extern "C" void plainroot_toolkit_lua_canvas_view_destroy(
    plainroot_toolkit_lua_canvas_view *view) {
  if (view == nullptr)
    return;
  delete view;
}

extern "C" plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_load_v1(
    plainroot_toolkit_lua_canvas_view *view, const char *source_path_utf8,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr || source_path_utf8 == nullptr ||
      source_path_utf8[0] == '\0') {
    set_error(error_buffer, error_buffer_size, "invalid Canvas source path");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  }
  try {
    char canvas_error[512]{};
    const auto result = plainroot_canvas_lua_view_load_v1(
        view->canvas, source_path_utf8, canvas_error, sizeof(canvas_error));
    if (result != PLAINROOT_CANVAS_LUA_RESULT_OK) {
      set_view_error(view, canvas_error);
      set_error(error_buffer, error_buffer_size, canvas_error);
      return result == PLAINROOT_CANVAS_LUA_RESULT_OUT_OF_MEMORY
                 ? PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY
                 : PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR;
    }
    set_view_error(view, "");
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_view_error(view, "out of memory loading the Canvas Lua view");
    set_error(error_buffer, error_buffer_size, view->error.data());
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_view_error(view, "unexpected error loading the Canvas Lua view");
    set_error(error_buffer, error_buffer_size, view->error.data());
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_LOAD_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_get_bar_count_v1(
    const plainroot_toolkit_lua_canvas_view *view, uint32_t *bar_count) {
  if (view == nullptr || bar_count == nullptr)
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  return map_result(
      plainroot_canvas_lua_view_get_bar_count_v1(view->canvas, bar_count));
}

extern "C" int plainroot_toolkit_lua_canvas_view_render_callback_v1(
    void *user_data, const plainroot_ui_rect_v1 *bounds,
    const plainroot_ui_theme_v1 *theme,
    plainroot_render_command_list_v2 *commands) {
  auto *view = static_cast<plainroot_toolkit_lua_canvas_view *>(user_data);
  if (view == nullptr || bounds == nullptr || theme == nullptr ||
      commands == nullptr || bounds->struct_size < sizeof(*bounds) ||
      theme->struct_size < sizeof(*theme))
    return 0;
  try {
    const auto now = std::chrono::steady_clock::now();
    plainroot_canvas_lua_context_v1 context{};
    context.struct_size = sizeof(context);
    context.area.struct_size = sizeof(context.area);
    context.area.x = bounds->x;
    context.area.y = bounds->y;
    context.area.width = bounds->width;
    context.area.height = bounds->height;
    context.area.scale = 1.0F;
    make_canvas_theme(*theme, &context.theme);
    context.time_seconds =
        std::chrono::duration<double>(now - view->started_at).count();
    context.delta_seconds =
        view->previous_frame.time_since_epoch().count() == 0
            ? 0.0
            : std::chrono::duration<double>(now - view->previous_frame).count();
    context.frame_index = view->frame_index++;
    view->previous_frame = now;
    if (view->frame_callback != nullptr &&
        view->frame_callback(view->user_data, bounds, theme, &context) == 0) {
      set_view_error(view, "Canvas frame provider declined the frame");
      return 0;
    }
    // The provider may set scale and application values, but geometry and
    // theme always come from the current UI callback.
    context.struct_size = sizeof(context);
    context.area.struct_size = sizeof(context.area);
    context.area.x = bounds->x;
    context.area.y = bounds->y;
    context.area.width = bounds->width;
    context.area.height = bounds->height;
    make_canvas_theme(*theme, &context.theme);
    char canvas_error[512]{};
    const auto result = plainroot_canvas_lua_view_render_v1(
        view->canvas, &context, commands, canvas_error, sizeof(canvas_error));
    if (result != PLAINROOT_CANVAS_LUA_RESULT_OK) {
      set_view_error(view, canvas_error);
      return 0;
    }
    set_view_error(view, "");
    return 1;
  } catch (const std::bad_alloc &) {
    set_view_error(view, "out of memory rendering the Canvas Lua view");
    return 0;
  } catch (...) {
    set_view_error(view, "unexpected error rendering the Canvas Lua view");
    return 0;
  }
}

extern "C" plainroot_toolkit_lua_canvas_result_v1
plainroot_toolkit_lua_canvas_view_get_error_v1(
    const plainroot_toolkit_lua_canvas_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || (error_buffer == nullptr && error_buffer_size != 0))
    return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_INVALID_ARGUMENT;
  set_error(error_buffer, error_buffer_size, view->error.data());
  return PLAINROOT_TOOLKIT_LUA_CANVAS_RESULT_OK;
}

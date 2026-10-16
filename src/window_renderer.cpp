#include "internal.hpp"

#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan_wayland.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {

enum class ProfileStage : std::size_t { layout, emit, compare, submit, render, count };

struct ProfileMetrics {
  bool enabled = [] {
    const char* value = std::getenv("PLAINROOT_PROFILE_RENDER");
    return value != nullptr && value[0] != '\0' && value[0] != '0';
  }();
  std::chrono::steady_clock::time_point started =
      std::chrono::steady_clock::now();
  std::array<double, static_cast<std::size_t>(ProfileStage::count)> milliseconds{};
  std::array<std::uint64_t, static_cast<std::size_t>(ProfileStage::count)> counts{};
};

void record_profile(ProfileStage stage, double milliseconds) {
  static ProfileMetrics metrics;
  if (!metrics.enabled) return;
  const auto index = static_cast<std::size_t>(stage);
  metrics.milliseconds[index] += milliseconds;
  ++metrics.counts[index];
  const auto now = std::chrono::steady_clock::now();
  const double elapsed = std::chrono::duration<double>(now - metrics.started).count();
  if (elapsed < 1.0) return;
  std::fprintf(stderr,
      "plainroot-toolkit-profile interval_s=%.2f layout_ms=%.3f emit_ms=%.3f compare_ms=%.3f submit_cpu_ms=%.3f render_cpu_ms=%.3f\n",
      elapsed,
      metrics.counts[0] ? metrics.milliseconds[0] / metrics.counts[0] : 0.0,
      metrics.counts[1] ? metrics.milliseconds[1] / metrics.counts[1] : 0.0,
      metrics.counts[2] ? metrics.milliseconds[2] / metrics.counts[2] : 0.0,
      metrics.counts[3] ? metrics.milliseconds[3] / metrics.counts[3] : 0.0,
      metrics.counts[4] ? metrics.milliseconds[4] / metrics.counts[4] : 0.0);
  metrics.started = now;
  metrics.milliseconds.fill(0.0);
  metrics.counts.fill(0);
}

double elapsed_ms(std::chrono::steady_clock::time_point started) {
  return std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - started).count();
}

bool same_optional_string(const char *left, const char *right) {
  if (left == nullptr || right == nullptr) return left == right;
  return std::strcmp(left, right) == 0;
}

bool same_command(const plainroot_render_command_v2 &left,
                  const plainroot_render_command_v2 &right) {
  const auto &a = left.base;
  const auto &b = right.base;
  if (a.type != b.type || a.target_id != b.target_id ||
      a.user_tag != b.user_tag ||
      !std::equal(std::begin(a.color), std::end(a.color), std::begin(b.color)) ||
      a.x != b.x || a.y != b.y || a.width != b.width ||
      a.height != b.height || !same_optional_string(a.text, b.text) ||
      a.font_size != b.font_size || a.has_clip != b.has_clip ||
      a.clip_x != b.clip_x || a.clip_y != b.clip_y ||
      a.clip_width != b.clip_width || a.clip_height != b.clip_height ||
      a.bar_count != b.bar_count || a.bar_channel != b.bar_channel ||
      a.bar_gap != b.bar_gap || a.corner_radius != b.corner_radius ||
      a.spectrum_count != b.spectrum_count || left.image_id != right.image_id ||
      !std::equal(std::begin(left.uv), std::end(left.uv),
                  std::begin(right.uv)) ||
      left.layout != right.layout)
    return false;
  for (uint32_t index = 0; index < a.spectrum_count; ++index)
    if (a.spectrum[index] != b.spectrum[index]) return false;
  return true;
}

bool same_commands(const plainroot_render_command_list_v2 *left,
                   const plainroot_render_command_list_v2 *right) {
  const auto count = plainroot_render_command_list_v2_count(left);
  if (count != plainroot_render_command_list_v2_count(right)) return false;
  for (size_t index = 0; index < count; ++index) {
    plainroot_render_command_v2 a{};
    a.struct_size = sizeof(a);
    plainroot_render_command_v2 b{};
    b.struct_size = sizeof(b);
    if (!plainroot_render_command_list_v2_get(left, index, &a) ||
        !plainroot_render_command_list_v2_get(right, index, &b) ||
        !same_command(a, b))
      return false;
  }
  return true;
}

int target_count(void *, size_t *count) {
  if (count == nullptr)
    return 0;
  *count = 1;
  return 1;
}

int get_target(void *data, size_t index, plainroot_gfx_vulkan_target_v1 *target) {
  if (data == nullptr || index != 0 || target == nullptr ||
      target->struct_size < sizeof(*target))
    return 0;
  const auto &window = *static_cast<plainroot_toolkit_window *>(data);
  if (!window.configured || window.closed)
    return 0;
  target->target_id = window.id;
  target->user_tag = const_cast<plainroot_toolkit_window *>(&window);
  target->target_name = window.app_id.c_str();
  target->width =
      static_cast<uint32_t>(std::lround(window.width * window.scale));
  target->height =
      static_cast<uint32_t>(std::lround(window.height * window.scale));
  target->generation = window.generation;
  target->flags = PLAINROOT_GFX_VULKAN_TARGET_CONFIGURED;
  return target->width > 0 && target->height > 0;
}

int create_surface(void *data, VkInstance instance,
                   const plainroot_gfx_vulkan_target_v1 *,
                   VkSurfaceKHR *surface) {
  if (data == nullptr || surface == nullptr)
    return 0;
  auto &window = *static_cast<plainroot_toolkit_window *>(data);
  if (window.application == nullptr || window.wayland_window == nullptr)
    return 0;
  VkWaylandSurfaceCreateInfoKHR info{};
  info.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
  info.display = static_cast<wl_display *>(
      plainroot_wayland_display_native_handle(window.application->display));
  info.surface = static_cast<wl_surface *>(
      plainroot_wayland_window_native_surface(window.wayland_window));
  return vkCreateWaylandSurfaceKHR(instance, &info, nullptr, surface) ==
         VK_SUCCESS;
}

} // namespace

namespace plainroot::toolkit {

void close_window_backend(plainroot_toolkit_window *window) {
  if (window == nullptr)
    return;
  dismiss_active_dialog(window, true);
  dismiss_active_sheet(window, true);
  if (window->renderer != nullptr) {
    plainroot_gfx_vulkan_renderer_shutdown(window->renderer);
    plainroot_gfx_vulkan_renderer_destroy(window->renderer);
    window->renderer = nullptr;
  }
  if (window->commands != nullptr) {
    plainroot_render_command_list_v2_destroy(window->commands);
    window->commands = nullptr;
  }
  if (window->wayland_window != nullptr) {
    plainroot_wayland_window_destroy(window->wayland_window);
    window->wayland_window = nullptr;
  }
  window->frame_pending = false;
}

void finalize_deferred_closes(plainroot_toolkit_application *application) {
  for (const auto &window : application->windows) {
    if (!window->close_deferred)
      continue;
    window->close_deferred = false;
    close_window_backend(window.get());
  }
}

plainroot_toolkit_result_v1
initialize_window_renderer(plainroot_toolkit_window *window, char *error_buffer,
                           size_t error_buffer_size) {
  plainroot_gfx_vulkan_settings_v1 settings{};
  settings.struct_size = sizeof(settings);
  std::copy(window->clear_color, window->clear_color + 4, settings.clear_color);
  const std::array<const char *, 2> extensions = {
      VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
  plainroot_gfx_vulkan_options_v1 options{};
  options.struct_size = sizeof(options);
  options.default_settings = settings;
  options.instance_extensions = extensions.data();
  options.instance_extension_count = extensions.size();

  plainroot_gfx_vulkan_surface_provider_v1 provider{};
  provider.struct_size = sizeof(provider);
  provider.user_data = window;
  provider.target_count = target_count;
  provider.get_target = get_target;
  provider.create_surface = create_surface;
  std::array<char, 512> message{};
  window->renderer = plainroot_gfx_vulkan_renderer_create(
      &options, &provider, message.data(), message.size());
  if (window->renderer == nullptr) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  if (!plainroot_gfx_vulkan_renderer_initialize(window->renderer, message.data(),
                                              message.size())) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  window->commands = plainroot_render_command_list_v2_create();
  if (window->commands == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate the window's render command list");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 refresh_window_ui(plainroot_toolkit_window *window,
                                            char *error_buffer,
                                            size_t error_buffer_size) {
  if (window == nullptr || window->commands == nullptr || !window->configured)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->ui_context == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  const plainroot_ui_rect_v1 bounds = window_content_bounds(window);
  auto stage_started = std::chrono::steady_clock::now();
  if (plainroot_ui_context_layout_v1(window->ui_context, &bounds) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error_buffer, error_buffer_size,
              "unable to lay out the window's UI tree");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  record_profile(ProfileStage::layout, elapsed_ms(stage_started));
  auto *next_commands = plainroot_render_command_list_v2_create();
  if (next_commands == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate updated window UI commands");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  stage_started = std::chrono::steady_clock::now();
  if (plainroot_ui_context_emit_v1(window->ui_context, next_commands) !=
      PLAINROOT_UI_RESULT_OK) {
    plainroot_render_command_list_v2_destroy(next_commands);
    set_error(error_buffer, error_buffer_size,
              "unable to emit the window's UI commands");
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  record_profile(ProfileStage::emit, elapsed_ms(stage_started));
  stage_started = std::chrono::steady_clock::now();
  if (same_commands(window->commands, next_commands)) {
    plainroot_render_command_list_v2_destroy(next_commands);
    record_profile(ProfileStage::compare, elapsed_ms(stage_started));
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  record_profile(ProfileStage::compare, elapsed_ms(stage_started));
  auto *previous_commands = window->commands;
  window->commands = next_commands;
  plainroot_render_command_list_v2_destroy(previous_commands);
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window *window, char *error_buffer,
    size_t error_buffer_size) {
  if (window == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->closed) return PLAINROOT_TOOLKIT_RESULT_OK;
  if (window->application != nullptr && window->application->dispatching) {
    window->ui_refresh_pending = true;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  return refresh_window_ui(window, error_buffer, error_buffer_size);
}

plainroot_toolkit_result_v1 draw_window(plainroot_toolkit_window *window,
                                      char *error_buffer,
                                      size_t error_buffer_size) {
  if (window == nullptr || window->closed || window->renderer == nullptr ||
      window->commands == nullptr || !window->configured)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!window->frame_callback_armed) {
    if (!plainroot_wayland_window_request_frame(window->wayland_window)) {
      set_error(error_buffer, error_buffer_size,
                "unable to request a compositor paced frame");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->frame_callback_armed = true;
  }
  plainroot_gfx_vulkan_frame_v2 frame{};
  frame.struct_size = sizeof(frame);
  frame.target_id = window->id;
  frame.target_generation = window->generation;
  frame.user_tag = window;
  frame.scale = window->scale;
  frame.commands = window->commands;
  std::array<char, 512> message{};
  plainroot_gfx_vulkan_frame_result_v1 frame_result{};
  frame_result.struct_size = sizeof(frame_result);
  auto stage_started = std::chrono::steady_clock::now();
  const bool submitted = plainroot_gfx_vulkan_renderer_submit_frame_v2(
      window->renderer, &frame, message.data(), message.size());
  record_profile(ProfileStage::submit, elapsed_ms(stage_started));
  stage_started = std::chrono::steady_clock::now();
  const bool rendered = submitted &&
      plainroot_gfx_vulkan_renderer_render_frame_with_result_v1(
          window->renderer, &frame_result, message.data(), message.size());
  record_profile(ProfileStage::render, elapsed_ms(stage_started));
  if (!submitted || !rendered) {
    set_error(error_buffer, error_buffer_size, message.data());
    return PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
  }
  const bool presented =
      (frame_result.flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_PRESENTED) != 0;
  const bool retry_required =
      (frame_result.flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_RETRY_REQUIRED) != 0;
  const bool recreate_required =
      (frame_result.flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_RECREATE_REQUIRED) != 0;
  window->frame_pending = presented;
  window->dirty = retry_required || recreate_required;
  if (recreate_required) {
    message.fill('\0');
    if (!plainroot_gfx_vulkan_renderer_reconcile(
            window->renderer, message.data(), message.size())) {
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
    }
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace plainroot::toolkit

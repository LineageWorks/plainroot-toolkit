#include "internal.hpp"
#include "window_clear_color.hpp"
#include "accessibility.hpp"

#include <plainroot/render/text.h>
#include <plainroot/ui/accessibility.h>

#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan_wayland.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string_view>
#include <unistd.h>

namespace {

enum class ProfileStage : std::size_t {
  layout, emit, compare, submit, render, loop, count
};

struct ProfileMetrics {
  bool enabled = [] {
    const char* value = std::getenv("PLAINROOT_PROFILE_RENDER");
    return value != nullptr && value[0] != '\0' && value[0] != '0';
  }();
  std::chrono::steady_clock::time_point started =
      std::chrono::steady_clock::now();
  std::array<double, static_cast<std::size_t>(ProfileStage::count)> milliseconds{};
  std::array<double, static_cast<std::size_t>(ProfileStage::count)> maximum_ms{};
  std::array<std::uint64_t, static_cast<std::size_t>(ProfileStage::count)> counts{};
  std::uint64_t refresh_count = 0;
  std::uint64_t last_command_count = 0;
  std::uint64_t peak_command_count = 0;
};

ProfileMetrics& profile_metrics() {
  static ProfileMetrics metrics;
  return metrics;
}

void record_profile(ProfileStage stage, double milliseconds) {
  auto& metrics = profile_metrics();
  if (!metrics.enabled) return;
  const auto index = static_cast<std::size_t>(stage);
  metrics.milliseconds[index] += milliseconds;
  metrics.maximum_ms[index] = std::max(metrics.maximum_ms[index], milliseconds);
  ++metrics.counts[index];
  const auto now = std::chrono::steady_clock::now();
  const double elapsed = std::chrono::duration<double>(now - metrics.started).count();
  if (elapsed < 1.0) return;
  std::fprintf(stderr,
      "plainroot-toolkit-profile interval_s=%.2f "
      "loop_n=%llu loop_avg_ms=%.3f loop_max_ms=%.3f "
      "layout_n=%llu layout_avg_ms=%.3f layout_max_ms=%.3f "
      "emit_n=%llu emit_avg_ms=%.3f emit_max_ms=%.3f "
      "compare_n=%llu compare_avg_ms=%.3f compare_max_ms=%.3f "
      "submit_n=%llu submit_avg_ms=%.3f submit_max_ms=%.3f "
      "render_n=%llu render_avg_ms=%.3f render_max_ms=%.3f "
      "refresh_n=%llu commands_last=%llu commands_peak=%llu\n",
      elapsed,
      static_cast<unsigned long long>(metrics.counts[5]),
      metrics.counts[5] ? metrics.milliseconds[5] / metrics.counts[5] : 0.0,
      metrics.maximum_ms[5],
      static_cast<unsigned long long>(metrics.counts[0]),
      metrics.counts[0] ? metrics.milliseconds[0] / metrics.counts[0] : 0.0,
      metrics.maximum_ms[0],
      static_cast<unsigned long long>(metrics.counts[1]),
      metrics.counts[1] ? metrics.milliseconds[1] / metrics.counts[1] : 0.0,
      metrics.maximum_ms[1],
      static_cast<unsigned long long>(metrics.counts[2]),
      metrics.counts[2] ? metrics.milliseconds[2] / metrics.counts[2] : 0.0,
      metrics.maximum_ms[2],
      static_cast<unsigned long long>(metrics.counts[3]),
      metrics.counts[3] ? metrics.milliseconds[3] / metrics.counts[3] : 0.0,
      metrics.maximum_ms[3],
      static_cast<unsigned long long>(metrics.counts[4]),
      metrics.counts[4] ? metrics.milliseconds[4] / metrics.counts[4] : 0.0,
      metrics.maximum_ms[4],
      static_cast<unsigned long long>(metrics.refresh_count),
      static_cast<unsigned long long>(metrics.last_command_count),
      static_cast<unsigned long long>(metrics.peak_command_count));
  metrics.started = now;
  metrics.milliseconds.fill(0.0);
  metrics.maximum_ms.fill(0.0);
  metrics.counts.fill(0);
  metrics.refresh_count = 0;
  metrics.peak_command_count = metrics.last_command_count;
}

void record_profile_commands(std::size_t count) {
  auto& metrics = profile_metrics();
  if (!metrics.enabled) return;
  metrics.last_command_count = static_cast<std::uint64_t>(count);
  metrics.peak_command_count =
      std::max(metrics.peak_command_count, metrics.last_command_count);
  ++metrics.refresh_count;
}

double elapsed_ms(std::chrono::steady_clock::time_point started) {
  return std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - started).count();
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
        !plainroot_render_command_v2_equal(&a, &b))
      return false;
  }
  return true;
}

void trace_command_changes(
    uint64_t target, uint64_t revision,
    const plainroot_render_command_list_v2 *previous,
    const plainroot_render_command_list_v2 *next) {
  static const bool enabled = [] {
    const char *value = std::getenv("PLAINROOT_PROFILE_RENDER_COMMAND_DIFF");
    return value != nullptr && std::strcmp(value, "1") == 0;
  }();
  if (!enabled) return;

  const auto previous_count = plainroot_render_command_list_v2_count(previous);
  const auto next_count = plainroot_render_command_list_v2_count(next);
  for (size_t index = 0; index < next_count; ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(next, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT)
      continue;
    uint32_t length = 0;
    const char *text = plainroot_render_text_layout_utf8(command.layout, &length);
    if (text == nullptr || length < 4096) continue;
    const auto fingerprint = std::hash<std::string_view>{}({text, length});
    std::fprintf(stderr,
                 "plainroot-toolkit-layout-fingerprint target=%llu "
                 "revision=%llu bytes=%u fingerprint=%zx\n",
                 static_cast<unsigned long long>(target),
                 static_cast<unsigned long long>(revision), length, fingerprint);
  }
  if (previous_count != next_count) {
    std::fprintf(stderr,
                 "plainroot-toolkit-command-diff target=%llu revision=%llu "
                 "previous_count=%zu next_count=%zu\n",
                 static_cast<unsigned long long>(target),
                 static_cast<unsigned long long>(revision),
                 previous_count, next_count);
    return;
  }
  for (size_t index = 0; index < next_count; ++index) {
    plainroot_render_command_v2 before{};
    plainroot_render_command_v2 after{};
    before.struct_size = sizeof(before);
    after.struct_size = sizeof(after);
    if (!plainroot_render_command_list_v2_get(previous, index, &before) ||
        !plainroot_render_command_list_v2_get(next, index, &after) ||
        plainroot_render_command_v2_equal(&before, &after))
      continue;
    std::fprintf(stderr,
                 "plainroot-toolkit-command-diff target=%llu revision=%llu "
                 "index=%zu types=%u,%u xy=%.2f,%.2f:%.2f,%.2f layout_changed=%u\n",
                 static_cast<unsigned long long>(target),
                 static_cast<unsigned long long>(revision), index,
                 before.base.type, after.base.type, before.base.x,
                 before.base.y, after.base.x, after.base.y,
                 before.layout != after.layout ? 1U : 0U);
  }
}

bool profile_requests_mailbox_presentation() {
  const char *stages = std::getenv("PLAINROOT_PROFILE_RENDER_STAGES");
  const char *present_mode =
      std::getenv("PLAINROOT_PROFILE_RENDER_PRESENT_MODE");
  return stages != nullptr && stages[0] != '\0' && stages[0] != '0' &&
         present_mode != nullptr && std::strcmp(present_mode, "mailbox") == 0;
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
  target->target_id = window.id;
  target->user_tag = const_cast<plainroot_toolkit_window *>(&window);
  target->target_name = window.app_id.c_str();
  target->width = window.buffer_width;
  target->height = window.buffer_height;
  target->generation = window.generation;
  target->flags = window.closed ? PLAINROOT_GFX_VULKAN_TARGET_CLOSED : 0;
  if (window.transparent_layer)
    target->flags |= PLAINROOT_GFX_VULKAN_TARGET_TRANSPARENT;
  if (window.configured && target->width > 0 && target->height > 0)
    target->flags |= PLAINROOT_GFX_VULKAN_TARGET_CONFIGURED;
  return 1;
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

bool a01_trace_enabled() noexcept {
  static const int descriptor = [] {
    const char *value = std::getenv("PLAINROOT_A01_TRACE_FD");
    if (value == nullptr || value[0] == '\0') return -1;
    char *end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    return end != value && *end == '\0' && parsed >= 3 && parsed <= 1024
               ? static_cast<int>(parsed)
               : -1;
  }();
  if (descriptor < 0) return false;
  const char *run = std::getenv("PLAINROOT_A01_RUN_ID");
  if (run == nullptr || run[0] == '\0' || std::strlen(run) > 64) return false;
  for (const char *value = run; *value; ++value) {
    const char c = *value;
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
      return false;
  }
  return true;
}

const char *a01_trace_run_id() noexcept {
  const char *value = std::getenv("PLAINROOT_A01_RUN_ID");
  return value != nullptr ? value : "";
}

void a01_trace_event(const char *format, ...) noexcept {
  if (!a01_trace_enabled() || format == nullptr) return;
  static const int descriptor = [] {
    const char *value = std::getenv("PLAINROOT_A01_TRACE_FD");
    return value != nullptr ? static_cast<int>(std::strtol(value, nullptr, 10))
                            : -1;
  }();
  if (descriptor < 0) return;
  std::array<char, 1536> line{};
  va_list arguments;
  va_start(arguments, format);
  const int count = std::vsnprintf(line.data(), line.size(), format, arguments);
  va_end(arguments);
  if (count <= 0 || static_cast<std::size_t>(count) >= line.size()) return;
  const auto written =
      ::write(descriptor, line.data(), static_cast<std::size_t>(count));
  (void)written;
}

bool profile_enabled() { return profile_metrics().enabled; }

void record_profile_loop(double milliseconds) {
  record_profile(ProfileStage::loop, milliseconds);
}

void record_profile_render(double milliseconds) {
  record_profile(ProfileStage::render, milliseconds);
}

namespace {

uint64_t profile_steady_nanoseconds() {
  return static_cast<uint64_t>(std::chrono::duration_cast<
      std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

}  // namespace

void record_profile_frame_submitted(plainroot_toolkit_window *window,
                                    uint32_t frame_flags,
                                    uint64_t presentation_sequence) {
  if (window == nullptr || !profile_enabled()) return;
  if (++window->profile_frame_sequence == 0)
    ++window->profile_frame_sequence;
  if (window->profile_frame_callback_sequence == 0)
    window->profile_frame_callback_sequence = window->profile_frame_sequence;
  std::fprintf(stderr,
      "plainroot-toolkit-frame event=submit steady_ns=%llu target=%llu "
      "sequence=%llu presentation_sequence=%llu presented=%u\n",
      static_cast<unsigned long long>(profile_steady_nanoseconds()),
      static_cast<unsigned long long>(window->id),
      static_cast<unsigned long long>(window->profile_frame_sequence),
      static_cast<unsigned long long>(presentation_sequence),
      (frame_flags & PLAINROOT_GFX_VULKAN_FRAME_RESULT_PRESENTED) != 0 ? 1U : 0U);
}

void record_profile_refresh_completed(plainroot_toolkit_window *window,
                                      uint64_t command_count, bool changed) {
  if (window == nullptr || !profile_enabled()) return;
  std::fprintf(stderr,
      "plainroot-toolkit-frame event=refresh steady_ns=%llu target=%llu "
      "commands=%llu changed=%u\n",
      static_cast<unsigned long long>(profile_steady_nanoseconds()),
      static_cast<unsigned long long>(window->id),
      static_cast<unsigned long long>(command_count), changed ? 1U : 0U);
}

void close_window_backend(plainroot_toolkit_window *window) {
  if (window == nullptr)
    return;
  window->closed = true;
  if (auto *child = window->modal_child_window) {
    // A parent going away cannot receive focus back from its descendants.
    window->modal_child_window = nullptr;
    child->modal_parent_window = nullptr;
    child->closed = true;
    child->dirty = false;
    close_window_backend(child);
  }
  detach_modal_dialog(window);
  forget_accessible_window(window);
  if (window->popup_child != nullptr) {
    auto *child = window->popup_child;
    child->closed = true;
    close_window_backend(child);
  }
  if (window->popup_parent != nullptr) {
    window->popup_parent->popup_child = nullptr;
    window->popup_parent = nullptr;
  }
  stop_window_renderer_worker(window);
  window->renderer_instance_ready = false;
  window->renderer_surfaces_prepared = false;
  window->renderer_initializing = false;
  window->renderer_ready = false;
  close_navigation_drawer(window->navigation_host);
  dismiss_active_file_chooser(window, true);
  dismiss_active_dialog(window, true);
  dismiss_active_sheet(window, true);
  if (window->renderer != nullptr) {
    std::lock_guard api_lock(window->renderer_api_mutex);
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
  window->frame_callback_armed = false;
  window->frame_pending = false;
  window->renderer_reconcile_pending = false;
  window->render_retry_at.reset();
  window->unavailable_frame_retry_delay = {};
}

void finalize_deferred_closes(plainroot_toolkit_application *application) {
  auto &windows = application->windows;
  while (true) {
    auto found = std::ranges::find_if(windows, [](const auto &window) {
      return window->close_deferred || window->destroy_deferred;
    });
    if (found == windows.end()) return;
    auto *window = found->get();
    if (window->destroy_deferred) {
      auto removed = std::move(*found);
      windows.erase(found);
      removed.reset();
    } else {
      window->close_deferred = false;
      close_window_backend(window);
    }
  }
}

plainroot_toolkit_result_v1
initialize_window_renderer(plainroot_toolkit_window *window, char *error_buffer,
                           size_t error_buffer_size) {
  if (window == nullptr || window->renderer != nullptr ||
      window->commands != nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const auto renderer_init_started = std::chrono::steady_clock::now();
  window->renderer_init_profiled = profile_enabled();
  window->renderer_init_started = renderer_init_started;
  if (window->renderer_init_profiled) {
    const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                               renderer_init_started.time_since_epoch())
                               .count();
    std::fprintf(stderr,
                 "plainroot-toolkit-frame event=renderer-init "
                 "phase=start steady_ns=%llu target=%llu\n",
                 static_cast<unsigned long long>(steady_ns),
                 static_cast<unsigned long long>(window->id));
  }
  plainroot_gfx_vulkan_settings_v1 settings{};
  settings.struct_size = sizeof(settings);
  std::copy(window->clear_color, window->clear_color + 4, settings.clear_color);
  const std::array<const char *, 2> extensions = {
      VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
  plainroot_gfx_vulkan_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base.struct_size = sizeof(options.base);
  options.base.default_settings = settings;
  options.base.instance_extensions = extensions.data();
  options.base.instance_extension_count = extensions.size();
  options.presentation_policy = profile_requests_mailbox_presentation()
      ? PLAINROOT_GFX_VULKAN_PRESENTATION_POLICY_LOW_LATENCY
      : PLAINROOT_GFX_VULKAN_PRESENTATION_POLICY_FIFO;

  plainroot_gfx_vulkan_surface_provider_v1 provider{};
  provider.struct_size = sizeof(provider);
  provider.user_data = window;
  provider.target_count = target_count;
  provider.get_target = get_target;
  provider.create_surface = create_surface;
  std::array<char, 512> message{};
  window->renderer = plainroot_gfx_vulkan_renderer_create_v2(
      &options, &provider, message.data(), message.size());
  if (window->renderer == nullptr) {
    set_error(error_buffer, error_buffer_size, message.data());
    return renderer_failure_result(window);
  }
  window->commands = plainroot_render_command_list_v2_create();
  if (window->commands == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate the window's render command list");
    plainroot_gfx_vulkan_renderer_destroy(window->renderer);
    window->renderer = nullptr;
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  if (!start_window_renderer_worker(window, error_buffer,
                                    error_buffer_size)) {
    plainroot_render_command_list_v2_destroy(window->commands);
    window->commands = nullptr;
    plainroot_gfx_vulkan_renderer_shutdown(window->renderer);
    plainroot_gfx_vulkan_renderer_destroy(window->renderer);
    window->renderer = nullptr;
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 prepare_window_renderer_surfaces(
    plainroot_toolkit_window *window, char *error_buffer,
    size_t error_buffer_size) {
  if (window == nullptr || window->renderer == nullptr ||
      window->application == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!window->configured || !window->renderer_instance_ready ||
      window->renderer_surfaces_prepared)
    return PLAINROOT_TOOLKIT_RESULT_OK;

  std::array<char, 512> message{};
  {
    std::lock_guard api_lock(window->renderer_api_mutex);
    if (!plainroot_gfx_vulkan_renderer_prepare_surfaces_v1(
            window->renderer, message.data(), message.size())) {
      set_error(error_buffer, error_buffer_size, message.data());
      return PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
    }
  }
  window->renderer_surfaces_prepared = true;
  if (!queue_window_renderer_initialization(window, error_buffer,
                                            error_buffer_size)) {
    window->renderer_surfaces_prepared = false;
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
  if (profile_enabled()) {
    const auto steady_ns = profile_steady_nanoseconds();
    std::fprintf(stderr,
                 "plainroot-toolkit-frame event=renderer-device-init "
                 "phase=start steady_ns=%llu target=%llu generation=%llu\n",
                 static_cast<unsigned long long>(steady_ns),
                 static_cast<unsigned long long>(window->id),
                 static_cast<unsigned long long>(window->generation));
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 refresh_window_ui(plainroot_toolkit_window *window,
                                            char *error_buffer,
                                            size_t error_buffer_size) {
  if (window == nullptr || window->commands == nullptr || !window->configured)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->ui_context == nullptr) return PLAINROOT_TOOLKIT_RESULT_OK;
  if (window->suspended) {
    sync_accessible_window(window);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  if (a01_trace_enabled()) {
    if (++window->a01_refresh_ordinal == 0)
      ++window->a01_refresh_ordinal;
    a01_trace_event(
        "{\"kind\":\"refresh_begin\",\"run\":\"%s\",\"refresh\":%llu,"
        "\"target\":%llu,\"generation\":%llu}\n",
        a01_trace_run_id(),
        static_cast<unsigned long long>(window->a01_refresh_ordinal),
        static_cast<unsigned long long>(window->id),
        static_cast<unsigned long long>(window->generation));
  }
  const plainroot_ui_rect_v1 bounds = window_content_bounds(window);
  auto stage_started = std::chrono::steady_clock::now();
  const plainroot_ui_result_v1 layout_result =
      plainroot_ui_context_layout_v1(window->ui_context, &bounds);
  if (layout_result != PLAINROOT_UI_RESULT_OK) {
    char message[160]{};
    std::snprintf(message, sizeof(message),
                  "unable to lay out the window's UI tree "
                  "(UI result %u, bounds %.1f x %.1f)",
                  static_cast<unsigned>(layout_result), bounds.width,
                  bounds.height);
    set_error(error_buffer, error_buffer_size, message);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (window->popup_parent != nullptr) window->popup_has_layout = true;
  record_profile(ProfileStage::layout, elapsed_ms(stage_started));
  sync_accessible_window(window);
  const auto accessibility_revision = plainroot_ui_context_accessibility_revision_v1(window->ui_context);
  auto *next_commands = plainroot_render_command_list_v2_create();
  if (next_commands == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate updated window UI commands");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  if (!append_window_clear_color(next_commands, window->clear_color)) {
    plainroot_render_command_list_v2_destroy(next_commands);
    set_error(error_buffer, error_buffer_size,
              "unable to add the current window background color");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  stage_started = std::chrono::steady_clock::now();
  const auto emit_result = plainroot_ui_context_emit_v2(
      window->ui_context, next_commands,
      window->transparent_layer ? PLAINROOT_UI_EMIT_NO_SURFACE : 0);
  if (emit_result != PLAINROOT_UI_RESULT_OK) {
    plainroot_render_command_list_v2_destroy(next_commands);
    char message[128]{};
    std::snprintf(message, sizeof(message),
                  "unable to emit the window's UI commands (UI result %u)",
                  static_cast<unsigned>(emit_result));
    set_error(error_buffer, error_buffer_size, message);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (plainroot_ui_context_accessibility_revision_v1(window->ui_context) != accessibility_revision)
    sync_accessible_window(window);
  sync_text_input(window);
  record_profile(ProfileStage::emit, elapsed_ms(stage_started));
  record_profile_commands(
      plainroot_render_command_list_v2_count(next_commands));
  stage_started = std::chrono::steady_clock::now();
  if (same_commands(window->commands, next_commands)) {
    plainroot_render_command_list_v2_destroy(next_commands);
    record_profile(ProfileStage::compare, elapsed_ms(stage_started));
    record_profile_refresh_completed(
        window, plainroot_render_command_list_v2_count(window->commands), false);
    if (a01_trace_enabled())
      a01_trace_event(
          "{\"kind\":\"refresh_end\",\"run\":\"%s\",\"refresh\":%llu,"
          "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
          "\"changed\":false}\n",
          a01_trace_run_id(),
          static_cast<unsigned long long>(window->a01_refresh_ordinal),
          static_cast<unsigned long long>(window->id),
          static_cast<unsigned long long>(window->generation),
          static_cast<unsigned long long>(window->command_revision));
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  record_profile(ProfileStage::compare, elapsed_ms(stage_started));
  auto *previous_commands = window->commands;
  window->commands = next_commands;
  if (++window->command_revision == 0) ++window->command_revision;
  if (a01_trace_enabled())
    window->a01_command_refresh_ordinal = window->a01_refresh_ordinal;
  trace_command_changes(window->id, window->command_revision, previous_commands,
                        next_commands);
  plainroot_render_command_list_v2_destroy(previous_commands);
  window->dirty = true;
  record_profile_refresh_completed(
      window, plainroot_render_command_list_v2_count(window->commands), true);
  if (a01_trace_enabled())
    a01_trace_event(
        "{\"kind\":\"refresh_end\",\"run\":\"%s\",\"refresh\":%llu,"
        "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
        "\"changed\":true}\n",
        a01_trace_run_id(),
        static_cast<unsigned long long>(window->a01_refresh_ordinal),
        static_cast<unsigned long long>(window->id),
        static_cast<unsigned long long>(window->generation),
        static_cast<unsigned long long>(window->command_revision));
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
  if (window == nullptr || window->closed)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->renderer_initializing || !window->renderer_ready)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  if (window->renderer == nullptr || window->commands == nullptr ||
      !window->configured)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->render_retry_at &&
      std::chrono::steady_clock::now() < *window->render_retry_at)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  window->render_retry_at.reset();
  if (window->render_in_flight)
    return PLAINROOT_TOOLKIT_RESULT_OK;
  if (profile_enabled()) {
    const auto steady_ns = profile_steady_nanoseconds();
    std::fprintf(stderr,
        "plainroot-toolkit-frame event=draw-start steady_ns=%llu target=%llu "
        "dirty=%u pending=%u callback_armed=%u\n",
        static_cast<unsigned long long>(steady_ns),
        static_cast<unsigned long long>(window->id), window->dirty ? 1U : 0U,
        window->frame_pending ? 1U : 0U,
        window->frame_callback_armed ? 1U : 0U);
  }
  const auto draw_started = std::chrono::steady_clock::now();
  const auto profile_draw_phase = [&](const char* phase,
                                      std::chrono::steady_clock::time_point started) {
    if (!profile_enabled()) return;
    const auto ended = std::chrono::steady_clock::now();
    const auto steady_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        ended.time_since_epoch()).count();
    const double elapsed_ms = std::chrono::duration<double, std::milli>(
        ended - started).count();
    std::fprintf(stderr,
        "plainroot-toolkit-frame event=draw-phase steady_ns=%llu target=%llu "
        "phase=%s elapsed_ms=%.3f\n",
        static_cast<unsigned long long>(steady_ns),
        static_cast<unsigned long long>(window->id), phase, elapsed_ms);
  };
  bool needs_recreate = false;
  {
    std::lock_guard api_lock(window->renderer_api_mutex);
    needs_recreate =
        plainroot_gfx_vulkan_renderer_needs_recreate(window->renderer) != 0;
  }
  if (window->renderer_reconcile_pending || needs_recreate) {
    const auto reconcile_started = std::chrono::steady_clock::now();
    std::array<char, 512> message{};
    {
      std::lock_guard api_lock(window->renderer_api_mutex);
      if (!plainroot_gfx_vulkan_renderer_reconcile(
              window->renderer, message.data(), message.size())) {
        set_error(error_buffer, error_buffer_size, message.data());
        return renderer_failure_result(window);
      }
      window->renderer_reconcile_pending =
          plainroot_gfx_vulkan_renderer_needs_recreate(window->renderer) != 0;
    }
    window->dirty = true;
    // Success can mean that old draw/present fences are still pending.
    // Retry through the event loop before submitting a new target generation.
    if (window->renderer_reconcile_pending) {
      // GPU fence completion has no descriptor in the Wayland event loop.
      window->render_retry_at =
          std::chrono::steady_clock::now() + std::chrono::milliseconds(8);
      profile_draw_phase("reconcile-pending", reconcile_started);
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    profile_draw_phase("reconcile", reconcile_started);
  }
  uint64_t frame_sequence = 0;
  if (!window->frame_callback_armed) {
    const auto request_frame_started = std::chrono::steady_clock::now();
    if (!plainroot_wayland_window_request_frame(window->wayland_window)) {
      set_error(error_buffer, error_buffer_size,
                "unable to request a compositor paced frame");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    window->frame_callback_armed = true;
    frame_sequence = plainroot_wayland_window_last_frame_sequence_v1(
        window->wayland_window);
    profile_draw_phase("request-frame", request_frame_started);
  } else if (plainroot_wayland_display_has_presentation_feedback_v1(
                 window->application->display)) {
    const auto feedback_started = std::chrono::steady_clock::now();
    if (!plainroot_wayland_window_request_presentation_feedback_v1(
            window->wayland_window, &frame_sequence)) {
      set_error(error_buffer, error_buffer_size,
                "unable to request presentation feedback for an unpaced frame");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    profile_draw_phase("request-presentation-feedback", feedback_started);
  }
  plainroot_gfx_vulkan_frame_v2 frame{};
  frame.struct_size = sizeof(frame);
  frame.target_id = window->id;
  frame.target_generation = window->generation;
  frame.user_tag = window;
  frame.scale = window->scale;
  frame.commands = window->commands;
  std::array<char, 512> message{};
  auto stage_started = std::chrono::steady_clock::now();
  const auto queued = queue_window_renderer_frame(
      window, frame, frame_sequence, message.data(), message.size());
  record_profile(ProfileStage::submit, elapsed_ms(stage_started));
  profile_draw_phase("queue-frame", stage_started);
  if (queued != PLAINROOT_TOOLKIT_RESULT_OK)
    return queued;
  profile_draw_phase("draw-total", draw_started);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

} // namespace plainroot::toolkit

#include "internal.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <sys/eventfd.h>
#include <unistd.h>

extern "C" void plainroot_a01_vulkan_scope_begin(
    const char *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
    uint64_t) __attribute__((weak, visibility("default")));
extern "C" void plainroot_a01_vulkan_scope_end(void)
    __attribute__((weak, visibility("default")));

using plainroot::toolkit::a01_trace_enabled;
using plainroot::toolkit::a01_trace_event;
using plainroot::toolkit::a01_trace_run_id;

namespace {

constexpr auto kUnavailableRetryInitialDelay = std::chrono::milliseconds(2);
constexpr auto kUnavailableRetryMaximumDelay = std::chrono::milliseconds(1000);

std::chrono::milliseconds next_unavailable_retry_delay(
    std::chrono::milliseconds current) {
  if (current.count() == 0) return kUnavailableRetryInitialDelay;
  return std::min(current * 2, kUnavailableRetryMaximumDelay);
}

uint64_t steady_nanoseconds() {
  return static_cast<uint64_t>(std::chrono::duration_cast<
      std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

plainroot_render_command_list_v2 *copy_commands(
    const plainroot_render_command_list_v2 *source) {
  if (source == nullptr || !plainroot_render_command_list_v2_validate(source))
    return nullptr;
  auto *copy = plainroot_render_command_list_v2_create();
  if (copy == nullptr) return nullptr;
  const auto count = plainroot_render_command_list_v2_count(source);
  for (size_t index = 0; index < count; ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    if (!plainroot_render_command_list_v2_get(source, index, &command) ||
        !plainroot_render_command_list_v2_emit(copy, &command)) {
      plainroot_render_command_list_v2_destroy(copy);
      return nullptr;
    }
  }
  return copy;
}

void wake_owner(plainroot_toolkit_application *application) noexcept {
  if (application == nullptr || application->wake_fd < 0) return;
  const uint64_t increment = 1;
  ssize_t written;
  do {
    written = write(application->wake_fd, &increment, sizeof(increment));
  } while (written < 0 && errno == EINTR);
  if (written != static_cast<ssize_t>(sizeof(increment)) &&
      !(written < 0 && errno == EAGAIN))
    std::fprintf(stderr,
                 "plainroot-toolkit: unable to wake the event loop for a render completion\n");
}

void render_worker_main(plainroot_toolkit_window *window) noexcept {
  for (;;) {
    plainroot_toolkit_renderer_frame_job job;
    {
      std::unique_lock lock(window->renderer_worker_mutex);
      window->renderer_worker_condition.wait(lock, [&] {
        return window->renderer_worker_stop ||
               window->pending_renderer_job.has_value();
      });
      if (window->renderer_worker_stop) return;
      job = std::move(*window->pending_renderer_job);
      window->pending_renderer_job.reset();
    }

    plainroot_toolkit_renderer_completion completion{};
    completion.sequence = job.sequence;
    completion.target_generation = job.target_generation;
    completion.command_revision = job.command_revision;
    completion.presentation_sequence = job.presentation_sequence;
    completion.frame_ready_sequence = job.frame_ready_sequence;
    const auto render_started = std::chrono::steady_clock::now();
    completion.worker_queue_wait_ms = std::chrono::duration<double, std::milli>(
        render_started - job.queued_at).count();

    if (job.initialize_instance) {
      std::lock_guard api_lock(window->renderer_api_mutex);
      std::array<char, 512> message{};
      const bool initialized =
          plainroot_gfx_vulkan_renderer_initialize_instance_v1(
              window->renderer, message.data(), message.size()) != 0;
      completion.instance_initialization_completed = true;
      completion.render_duration_ms = std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - render_started).count();
      if (!initialized) {
        completion.result =
            plainroot_gfx_vulkan_renderer_device_lost(window->renderer)
                ? PLAINROOT_TOOLKIT_RESULT_DEVICE_LOST
                : PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
        std::snprintf(completion.error.data(), completion.error.size(), "%s",
                      message[0] == '\0'
                          ? "asynchronous Vulkan instance initialization failed"
                          : message.data());
      }
    } else if (job.initialize_renderer) {
      std::lock_guard api_lock(window->renderer_api_mutex);
      std::array<char, 512> message{};
      const bool initialized =
          plainroot_gfx_vulkan_renderer_initialize_prepared_v1(
              window->renderer, message.data(), message.size()) != 0;
      completion.initialization_completed = true;
      completion.render_duration_ms = std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - render_started).count();
      if (!initialized) {
        completion.result =
            plainroot_gfx_vulkan_renderer_device_lost(window->renderer)
                ? PLAINROOT_TOOLKIT_RESULT_DEVICE_LOST
                : PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
        std::snprintf(completion.error.data(), completion.error.size(), "%s",
                      message[0] == '\0'
                          ? "asynchronous Vulkan renderer initialization failed"
                          : message.data());
      }
    } else {
      const bool a01_worker_scope = a01_trace_enabled();
      if (a01_worker_scope)
        a01_trace_event(
            "{\"kind\":\"worker\",\"phase\":\"begin\",\"run\":\"%s\","
            "\"target\":%llu,\"generation\":%llu,\"job\":%llu,"
            "\"worker_sequence\":%llu,\"refresh\":%llu,"
            "\"command_revision\":%llu,\"presentation_sequence\":%llu,"
            "\"thread\":%d}\n",
            a01_trace_run_id(),
            static_cast<unsigned long long>(job.target_id),
            static_cast<unsigned long long>(job.target_generation),
            static_cast<unsigned long long>(job.sequence),
            static_cast<unsigned long long>(job.sequence),
            static_cast<unsigned long long>(job.a01_refresh_ordinal),
            static_cast<unsigned long long>(job.command_revision),
            static_cast<unsigned long long>(job.presentation_sequence),
            gettid());
      const auto api_lock_started = std::chrono::steady_clock::now();
      std::lock_guard api_lock(window->renderer_api_mutex);
      completion.renderer_api_lock_wait_ms =
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - api_lock_started).count();
      plainroot_gfx_vulkan_frame_v2 frame{};
      frame.struct_size = sizeof(frame);
      frame.target_id = job.target_id;
      frame.target_generation = job.target_generation;
      frame.user_tag = job.user_tag;
      frame.scale = job.scale;
      frame.commands = job.commands;

      std::array<char, 512> message{};
      if (a01_worker_scope && plainroot_a01_vulkan_scope_begin != nullptr)
        plainroot_a01_vulkan_scope_begin(
            a01_trace_run_id(), job.target_id, job.target_generation,
            job.sequence, job.command_revision, job.a01_refresh_ordinal,
            job.presentation_sequence);
      const auto submit_started = std::chrono::steady_clock::now();
      const bool submitted = plainroot_gfx_vulkan_renderer_submit_frame_v2(
          window->renderer, &frame, message.data(), message.size());
      completion.renderer_submit_call_ms =
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - submit_started).count();
      plainroot_gfx_vulkan_frame_result_v1 frame_result{};
      frame_result.struct_size = sizeof(frame_result);
      bool rendered = false;
      if (submitted) {
        const auto render_call_started = std::chrono::steady_clock::now();
        rendered = plainroot_gfx_vulkan_renderer_render_frame_with_result_v1(
            window->renderer, &frame_result, message.data(), message.size());
        completion.renderer_render_call_ms =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - render_call_started).count();
      }
      completion.render_duration_ms = std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - render_started).count();
      if (!submitted || !rendered) {
        completion.result =
            plainroot_gfx_vulkan_renderer_device_lost(window->renderer)
                ? PLAINROOT_TOOLKIT_RESULT_DEVICE_LOST
                : PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
        std::snprintf(completion.error.data(), completion.error.size(), "%s",
                      message[0] == '\0'
                          ? "asynchronous Vulkan frame rendering failed"
                          : message.data());
      } else {
        completion.frame_flags = frame_result.flags;
        completion.recreate_required =
            (frame_result.flags &
             PLAINROOT_GFX_VULKAN_FRAME_RESULT_RECREATE_REQUIRED) != 0 ||
            plainroot_gfx_vulkan_renderer_needs_recreate(window->renderer) != 0;
      }
      if (a01_worker_scope && plainroot_a01_vulkan_scope_end != nullptr)
        plainroot_a01_vulkan_scope_end();
      if (a01_worker_scope)
        a01_trace_event(
            "{\"kind\":\"worker\",\"phase\":\"end\",\"run\":\"%s\","
            "\"target\":%llu,\"generation\":%llu,\"job\":%llu,"
            "\"worker_sequence\":%llu,\"refresh\":%llu,"
            "\"command_revision\":%llu,\"presentation_sequence\":%llu,"
            "\"success\":%s,\"frame_flags\":%u,\"thread\":%d}\n",
            a01_trace_run_id(),
            static_cast<unsigned long long>(job.target_id),
            static_cast<unsigned long long>(job.target_generation),
            static_cast<unsigned long long>(job.sequence),
            static_cast<unsigned long long>(job.sequence),
            static_cast<unsigned long long>(job.a01_refresh_ordinal),
            static_cast<unsigned long long>(job.command_revision),
            static_cast<unsigned long long>(job.presentation_sequence),
            completion.result == PLAINROOT_TOOLKIT_RESULT_OK ? "true" : "false",
            completion.frame_flags, gettid());
    }

    job.reset();
    auto *application = window->application;
    if (application == nullptr ||
        application->shutting_down.load(std::memory_order_acquire))
      continue;

    bool publish_completion = false;
    {
      std::lock_guard lock(window->renderer_worker_mutex);
      if (!window->renderer_worker_stop &&
          !application->shutting_down.load(std::memory_order_acquire)) {
        window->renderer_completion.emplace(std::move(completion));
        publish_completion = true;
      }
    }
    if (publish_completion) wake_owner(application);
  }
}

}  // namespace

namespace plainroot::toolkit {

bool start_window_renderer_worker(plainroot_toolkit_window *window,
                                  char *error_buffer,
                                  size_t error_buffer_size) {
  if (window == nullptr || window->renderer == nullptr ||
      window->commands == nullptr ||
      window->renderer_worker.joinable()) {
    set_error(error_buffer, error_buffer_size,
              "renderer worker requires a prepared renderer and command list");
    return false;
  }
  try {
    {
      std::lock_guard lock(window->renderer_worker_mutex);
      window->renderer_worker_stop = false;
      plainroot_toolkit_renderer_frame_job initialization;
      initialization.initialize_instance = true;
      initialization.queued_at = std::chrono::steady_clock::now();
      window->pending_renderer_job.emplace(std::move(initialization));
    }
    window->renderer_initializing = true;
    window->renderer_ready = false;
    window->renderer_worker = std::thread(render_worker_main, window);
    window->renderer_worker_condition.notify_one();
    return true;
  } catch (const std::exception &exception) {
    {
      std::lock_guard lock(window->renderer_worker_mutex);
      window->pending_renderer_job.reset();
    }
    window->renderer_initializing = false;
    set_error(error_buffer, error_buffer_size, exception.what());
  } catch (...) {
    {
      std::lock_guard lock(window->renderer_worker_mutex);
      window->pending_renderer_job.reset();
    }
    window->renderer_initializing = false;
    set_error(error_buffer, error_buffer_size,
              "unable to start the renderer worker");
  }
  return false;
}

bool queue_window_renderer_initialization(plainroot_toolkit_window *window,
                                          char *error_buffer,
                                          size_t error_buffer_size) {
  if (window == nullptr || window->renderer == nullptr ||
      !window->renderer_instance_ready ||
      !window->renderer_surfaces_prepared ||
      !window->renderer_worker.joinable()) {
    set_error(error_buffer, error_buffer_size,
              "renderer device initialization requires prepared surfaces");
    return false;
  }
  plainroot_toolkit_renderer_frame_job initialization;
  initialization.initialize_renderer = true;
  initialization.target_generation = window->generation;
  initialization.queued_at = std::chrono::steady_clock::now();
  {
    std::lock_guard lock(window->renderer_worker_mutex);
    if (window->renderer_worker_stop ||
        window->pending_renderer_job.has_value() ||
        window->renderer_completion.has_value()) {
      set_error(error_buffer, error_buffer_size,
                "renderer worker is still completing instance initialization");
      return false;
    }
    window->renderer_initializing = true;
    window->renderer_ready = false;
    window->pending_renderer_job.emplace(std::move(initialization));
  }
  window->renderer_worker_condition.notify_one();
  return true;
}

void stop_window_renderer_worker(plainroot_toolkit_window *window) noexcept {
  if (window == nullptr) return;
  {
    std::lock_guard lock(window->renderer_worker_mutex);
    window->renderer_worker_stop = true;
    window->pending_renderer_job.reset();
  }
  window->renderer_worker_condition.notify_all();
  if (window->renderer_worker.joinable())
    window->renderer_worker.join();
  {
    std::lock_guard lock(window->renderer_worker_mutex);
    window->renderer_completion.reset();
  }
  window->render_in_flight = false;
  window->renderer_initializing = false;
  window->renderer_ready = false;
}

plainroot_toolkit_result_v1 queue_window_renderer_frame(
    plainroot_toolkit_window *window,
    const plainroot_gfx_vulkan_frame_v2 &frame,
    uint64_t presentation_sequence, char *error_buffer,
    size_t error_buffer_size) {
  uint64_t a01_attempt = 0;
  if (window != nullptr && a01_trace_enabled()) {
    if (++window->a01_queue_attempt_ordinal == 0)
      ++window->a01_queue_attempt_ordinal;
    a01_attempt = window->a01_queue_attempt_ordinal;
  }
  if (window == nullptr || window->renderer == nullptr ||
      window->application == nullptr || frame.commands == nullptr ||
      !window->renderer_ready || !window->renderer_worker.joinable() ||
      window->render_in_flight) {
    if (window != nullptr && a01_trace_enabled())
      a01_trace_event(
          "{\"kind\":\"queue\",\"run\":\"%s\",\"refresh\":%llu,"
          "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
          "\"presentation_sequence\":%llu,\"job\":\"rejected-%llu\","
          "\"worker_sequence\":%llu,\"accepted\":false}\n",
          a01_trace_run_id(),
          static_cast<unsigned long long>(window->a01_command_refresh_ordinal),
          static_cast<unsigned long long>(frame.target_id),
          static_cast<unsigned long long>(frame.target_generation),
          static_cast<unsigned long long>(window->command_revision),
          static_cast<unsigned long long>(presentation_sequence),
          static_cast<unsigned long long>(a01_attempt),
          static_cast<unsigned long long>(a01_attempt));
    set_error(error_buffer, error_buffer_size,
              "renderer worker is not ready for another frame");
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }

  plainroot_toolkit_renderer_frame_job job;
  job.commands = copy_commands(frame.commands);
  if (job.commands == nullptr) {
    if (a01_trace_enabled())
      a01_trace_event(
          "{\"kind\":\"queue\",\"run\":\"%s\",\"refresh\":%llu,"
          "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
          "\"presentation_sequence\":%llu,\"job\":\"rejected-%llu\","
          "\"worker_sequence\":%llu,\"accepted\":false}\n",
          a01_trace_run_id(),
          static_cast<unsigned long long>(window->a01_command_refresh_ordinal),
          static_cast<unsigned long long>(frame.target_id),
          static_cast<unsigned long long>(frame.target_generation),
          static_cast<unsigned long long>(window->command_revision),
          static_cast<unsigned long long>(presentation_sequence),
          static_cast<unsigned long long>(a01_attempt),
          static_cast<unsigned long long>(a01_attempt));
    set_error(error_buffer, error_buffer_size,
              "unable to snapshot commands for asynchronous rendering");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  job.target_id = frame.target_id;
  job.user_tag = frame.user_tag;
  job.target_generation = frame.target_generation;
  job.scale = frame.scale;
  job.command_revision = window->command_revision;
  job.presentation_sequence = presentation_sequence;
  job.frame_ready_sequence = window->frame_ready_sequence;
  job.a01_refresh_ordinal = window->a01_command_refresh_ordinal;
  job.queued_at = std::chrono::steady_clock::now();
  if (++window->render_sequence == 0) ++window->render_sequence;
  job.sequence = window->render_sequence;
  const auto a01_job_sequence = job.sequence;

  if (profile_enabled()) {
    std::fprintf(stderr,
        "plainroot-toolkit-frame event=job-queued steady_ns=%llu "
        "target=%llu sequence=%llu presentation_sequence=%llu "
        "generation=%llu command_revision=%llu "
        "frame_ready_sequence=%llu dirty=%u callback_armed=%u pending=%u\n",
        static_cast<unsigned long long>(steady_nanoseconds()),
        static_cast<unsigned long long>(window->id),
        static_cast<unsigned long long>(job.sequence),
        static_cast<unsigned long long>(job.presentation_sequence),
        static_cast<unsigned long long>(job.target_generation),
        static_cast<unsigned long long>(job.command_revision),
        static_cast<unsigned long long>(job.frame_ready_sequence),
        window->dirty ? 1U : 0U,
        window->frame_callback_armed ? 1U : 0U,
        window->frame_pending ? 1U : 0U);
  }

  {
    std::lock_guard lock(window->renderer_worker_mutex);
    if (window->renderer_worker_stop ||
        window->pending_renderer_job.has_value() ||
        window->renderer_completion.has_value()) {
      if (a01_trace_enabled())
        a01_trace_event(
            "{\"kind\":\"queue\",\"run\":\"%s\",\"refresh\":%llu,"
            "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
            "\"presentation_sequence\":%llu,\"job\":\"rejected-%llu\","
            "\"worker_sequence\":%llu,\"accepted\":false}\n",
            a01_trace_run_id(),
            static_cast<unsigned long long>(window->a01_command_refresh_ordinal),
            static_cast<unsigned long long>(frame.target_id),
            static_cast<unsigned long long>(frame.target_generation),
            static_cast<unsigned long long>(window->command_revision),
            static_cast<unsigned long long>(presentation_sequence),
            static_cast<unsigned long long>(a01_attempt),
            static_cast<unsigned long long>(a01_attempt));
      set_error(error_buffer, error_buffer_size,
                "renderer worker already has a frame awaiting completion");
      return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
    }
    window->render_in_flight = true;
    window->dirty = false;
    window->pending_renderer_job.emplace(std::move(job));
  }
  if (a01_trace_enabled())
    a01_trace_event(
        "{\"kind\":\"queue\",\"run\":\"%s\",\"refresh\":%llu,"
        "\"target\":%llu,\"generation\":%llu,\"command_revision\":%llu,"
        "\"presentation_sequence\":%llu,\"job\":%llu,"
        "\"worker_sequence\":%llu,\"accepted\":true}\n",
        a01_trace_run_id(),
        static_cast<unsigned long long>(window->a01_command_refresh_ordinal),
        static_cast<unsigned long long>(frame.target_id),
        static_cast<unsigned long long>(frame.target_generation),
        static_cast<unsigned long long>(window->command_revision),
        static_cast<unsigned long long>(presentation_sequence),
        static_cast<unsigned long long>(a01_job_sequence),
        static_cast<unsigned long long>(a01_job_sequence));
  window->renderer_worker_condition.notify_one();
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 dispatch_renderer_completions(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) noexcept {
  if (application == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (const auto &owned_window : application->windows) {
    auto *window = owned_window.get();
    std::optional<plainroot_toolkit_renderer_completion> completed;
    {
      std::lock_guard lock(window->renderer_worker_mutex);
      if (!window->renderer_completion.has_value()) continue;
      completed.emplace(std::move(*window->renderer_completion));
      window->renderer_completion.reset();
    }

    window->render_in_flight = false;
    if (window->closed) continue;
    if (completed->result != PLAINROOT_TOOLKIT_RESULT_OK) {
      if ((completed->initialization_completed ||
           completed->instance_initialization_completed) &&
          window->renderer_init_profiled) {
        const auto ended = std::chrono::steady_clock::now();
        const auto steady_ns = std::chrono::duration_cast<
            std::chrono::nanoseconds>(ended.time_since_epoch()).count();
        const auto elapsed_ms = std::chrono::duration<double, std::milli>(
            ended - window->renderer_init_started);
        std::fprintf(stderr,
            "plainroot-toolkit-frame event=renderer-init phase=end "
            "steady_ns=%llu target=%llu elapsed_ms=%.3f success=0\n",
            static_cast<unsigned long long>(steady_ns),
            static_cast<unsigned long long>(window->id), elapsed_ms.count());
        window->renderer_init_profiled = false;
      }
      set_error(error_buffer, error_buffer_size,
                completed->error.data());
      return completed->result;
    }
    if (completed->instance_initialization_completed) {
      window->renderer_initializing = false;
      window->renderer_instance_ready = true;
      if (profile_enabled()) {
        std::fprintf(stderr,
            "plainroot-toolkit-frame event=renderer-instance-ready "
            "steady_ns=%llu target=%llu elapsed_ms=%.3f\n",
            static_cast<unsigned long long>(steady_nanoseconds()),
            static_cast<unsigned long long>(window->id),
            completed->render_duration_ms);
      }
      if (window->configured) {
        const auto prepare_result = prepare_window_renderer_surfaces(
            window, error_buffer, error_buffer_size);
        if (prepare_result != PLAINROOT_TOOLKIT_RESULT_OK)
          return prepare_result;
      }
      continue;
    }
    if (completed->initialization_completed) {
      window->renderer_initializing = false;
      window->renderer_ready = true;
      window->renderer_reconcile_pending =
          window->generation != completed->target_generation;
      window->dirty = true;
      if (window->renderer_init_profiled) {
        const auto ended = std::chrono::steady_clock::now();
        const auto steady_ns = std::chrono::duration_cast<
            std::chrono::nanoseconds>(ended.time_since_epoch()).count();
        const auto elapsed_ms = std::chrono::duration<double, std::milli>(
            ended - window->renderer_init_started);
        std::fprintf(stderr,
            "plainroot-toolkit-frame event=renderer-init phase=end "
            "steady_ns=%llu target=%llu elapsed_ms=%.3f success=1\n",
            static_cast<unsigned long long>(steady_ns),
            static_cast<unsigned long long>(window->id), elapsed_ms.count());
        window->renderer_init_profiled = false;
      }
      window->ready_callback_called = true;
      if (window->ready_callback != nullptr)
        window->ready_callback(window->ready_user_data, window);
      if (window->closed) continue;
      notify_window_resize(window);
      window->ui_refresh_pending = true;
      continue;
    }
    record_profile_render(completed->render_duration_ms);

    const bool target_changed =
        window->generation != completed->target_generation;
    const bool command_revision_changed =
        window->command_revision != completed->command_revision;
    window->renderer_reconcile_pending = completed->recreate_required ||
                                         target_changed;
    const bool presented =
        (completed->frame_flags &
         PLAINROOT_GFX_VULKAN_FRAME_RESULT_PRESENTED) != 0;
    if (presented && completed->presentation_sequence != 0 &&
        !plainroot_wayland_window_mark_frame_committed_v1(
            window->wayland_window, completed->presentation_sequence)) {
      set_error(error_buffer, error_buffer_size,
                "Wayland presentation feedback sequence did not match the submitted frame");
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    }
    const bool callback_already_arrived =
        window->frame_ready_sequence != completed->frame_ready_sequence;
    window->frame_pending = presented && !callback_already_arrived;
    window->has_presented_frame |= presented;
    const bool retry_required =
        (completed->frame_flags &
         PLAINROOT_GFX_VULKAN_FRAME_RESULT_RETRY_REQUIRED) != 0;
    const bool temporarily_unavailable =
        (completed->frame_flags &
         PLAINROOT_GFX_VULKAN_FRAME_RESULT_TEMPORARILY_UNAVAILABLE) != 0;
    if (retry_required && temporarily_unavailable && !presented &&
        !target_changed && !callback_already_arrived &&
        !window->renderer_reconcile_pending) {
      // Hidden surfaces may withhold both swapchain images and frame callbacks.
      // Keep a bounded recovery probe without preparing jobs while waiting.
      const auto delay = next_unavailable_retry_delay(
          window->unavailable_frame_retry_delay);
      window->unavailable_frame_retry_delay = delay;
      window->render_retry_at = std::chrono::steady_clock::now() + delay;
    } else {
      window->reset_unavailable_frame_retry();
    }
    const bool dirty_before_completion = window->dirty;
    window->dirty = window->dirty ||
                    command_revision_changed ||
                    retry_required || window->renderer_reconcile_pending;
    record_profile_frame_submitted(window, completed->frame_flags,
                                   completed->presentation_sequence);
    if (profile_enabled()) {
      std::fprintf(stderr,
          "plainroot-toolkit-frame event=render-complete steady_ns=%llu "
          "target=%llu sequence=%llu presentation_sequence=%llu "
          "generation=%llu presented=%u retry=%u "
          "worker_queue_ms=%.3f api_lock_wait_ms=%.3f submit_api_ms=%.3f "
          "render_api_ms=%.3f render_ms=%.3f target_changed=%u "
          "command_revision=%llu current_command_revision=%llu "
          "dirty_before=%u reconcile=%u\n",
          static_cast<unsigned long long>(steady_nanoseconds()),
          static_cast<unsigned long long>(window->id),
          static_cast<unsigned long long>(completed->sequence),
          static_cast<unsigned long long>(completed->presentation_sequence),
          static_cast<unsigned long long>(completed->target_generation),
          presented ? 1U : 0U, retry_required ? 1U : 0U,
          completed->worker_queue_wait_ms,
          completed->renderer_api_lock_wait_ms,
          completed->renderer_submit_call_ms,
          completed->renderer_render_call_ms,
          completed->render_duration_ms,
          target_changed ? 1U : 0U,
          static_cast<unsigned long long>(completed->command_revision),
          static_cast<unsigned long long>(window->command_revision),
          dirty_before_completion ? 1U : 0U,
          window->renderer_reconcile_pending ? 1U : 0U);
    }
    if (presented) notify_first_frame(window);
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace plainroot::toolkit

#include "internal.hpp"

#include <glib.h>
#include <plainroot/settings/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <new>
#include <sys/eventfd.h>
#include <unistd.h>
#include <utility>

namespace plainroot::toolkit {

void set_error(char *buffer, size_t size, const char *message) {
  if (buffer == nullptr || size == 0)
    return;
  std::snprintf(buffer, size, "%s",
                message == nullptr ? "unknown error" : message);
}

bool on_owner_thread(const plainroot_toolkit_application *application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}

} // namespace plainroot::toolkit

plainroot_toolkit_window::~plainroot_toolkit_window() {
  plainroot::toolkit::navigation_host_detach_window(navigation_host, this);
  plainroot::toolkit::dismiss_active_file_chooser(this, false);
  plainroot::toolkit::dismiss_active_dialog(this, false);
  plainroot::toolkit::dismiss_active_sheet(this, false);
  plainroot::toolkit::close_window_backend(this);
}

plainroot_toolkit_application::~plainroot_toolkit_application() {
  shutting_down.store(true, std::memory_order_release);
  plainroot::toolkit::detach_application_state_stores(this);
  for (const auto &window : windows)
    plainroot::toolkit::stop_window_renderer_worker(window.get());
  if (settings_client != nullptr) {
    plainroot_settings_client_destroy(settings_client);
    settings_client = nullptr;
  }
  std::deque<plainroot_toolkit_posted_task> pending;
  {
    std::lock_guard lock(posted_tasks_mutex);
    pending.swap(posted_tasks);
  }
  for (const auto &task : pending) {
    if (task.destroy == nullptr) continue;
    try {
      task.destroy(task.user_data);
    } catch (...) {
    }
  }
  if (wake_fd >= 0) {
    close(wake_fd);
    wake_fd = -1;
  }
  windows.clear();
  if (main_context != nullptr) {
    g_main_context_unref(main_context);
    main_context = nullptr;
  }
  if (display != nullptr) {
    plainroot_wayland_display_destroy(display);
    display = nullptr;
  }
}

extern "C" uint32_t plainroot_toolkit_abi_version(void) {
  return PLAINROOT_TOOLKIT_ABI_VERSION;
}

extern "C" plainroot_toolkit_application *plainroot_toolkit_application_create_v1(
    const plainroot_toolkit_application_options_v1 *options, char *error_buffer,
    size_t error_buffer_size) {
  constexpr auto legacy_options_size =
      offsetof(plainroot_toolkit_application_options_v1, flags);
  if (options == nullptr || options->struct_size < legacy_options_size) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "invalid application options");
    return nullptr;
  }
  try {
    auto application = std::make_unique<plainroot_toolkit_application>();
    application->owner_thread = std::this_thread::get_id();
    application->main_context =
        g_main_context_ref(g_main_context_default());
    application->wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (application->main_context == nullptr || application->wake_fd < 0) {
      const std::string message =
          application->wake_fd < 0
              ? std::string("unable to create the event-loop wake descriptor: ") +
                    std::strerror(errno)
              : "unable to acquire the application's GLib main context";
      plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                    message.c_str());
      return nullptr;
    }
    if (options->struct_size >= sizeof(*options)) {
      constexpr uint32_t supported_flags =
          PLAINROOT_TOOLKIT_APPLICATION_MANUAL_THEME |
          PLAINROOT_TOOLKIT_APPLICATION_KEEP_ALIVE;
      if ((options->flags & ~supported_flags) != 0) {
        plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                      "invalid application flags");
        return nullptr;
      }
      application->follows_active_theme =
          (options->flags & PLAINROOT_TOOLKIT_APPLICATION_MANUAL_THEME) == 0;
      application->keep_alive =
          (options->flags & PLAINROOT_TOOLKIT_APPLICATION_KEEP_ALIVE) != 0;
    }
    plainroot_wayland_display_options_v1 display_options{};
    display_options.struct_size = sizeof(display_options);
    display_options.display_name = options->display_name;
    display_options.enable_fractional_scale = 1;
    std::array<char, 512> message{};
    if (!plainroot_wayland_display_create(&display_options, &application->display,
                                        message.data(), message.size())) {
      plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  message.data());
      return nullptr;
    }
    return application.release();
  } catch (const std::bad_alloc &) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "out of memory creating the application");
    return nullptr;
  } catch (...) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                "unexpected error creating the application");
    return nullptr;
  }
}

extern "C" void
plainroot_toolkit_application_destroy(plainroot_toolkit_application *application) {
  if (application == nullptr || application->running ||
      application->dispatching ||
      !plainroot::toolkit::on_owner_thread(application))
    return;
  delete application;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_run_v1(plainroot_toolkit_application *application,
                                   char *error_buffer,
                                   size_t error_buffer_size) {
  if (!plainroot::toolkit::on_owner_thread(application) || application->running)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  application->running = true;
  struct RunningGuard {
    plainroot_toolkit_application *application;
    ~RunningGuard() { application->running = false; }
  } guard{application};

  // Start Vulkan instance creation before waiting for the compositor's first
  // configure. Instance setup has no Wayland surface callbacks, so it can run
  // on the renderer worker and overlap application startup and file opening.
  for (const auto &window : application->windows) {
    if (window->closed || window->renderer != nullptr)
      continue;
    const auto renderer_result = plainroot::toolkit::initialize_window_renderer(
        window.get(), error_buffer, error_buffer_size);
    if (renderer_result != PLAINROOT_TOOLKIT_RESULT_OK)
      return renderer_result;
  }

  while (!application->quit_requested) {
    bool any_open = false;
    bool any_active_animations = false;
    std::optional<std::chrono::steady_clock::time_point>
        next_animation_deadline;
    const auto now = std::chrono::steady_clock::now();
    for (const auto &window : application->windows) {
      if (window->closed)
        continue;
      any_open = true;
      const auto snackbar_result =
          plainroot::toolkit::expire_window_snackbar_if_due(
              window.get(), now, nullptr, error_buffer,
              error_buffer_size);
      if (snackbar_result != PLAINROOT_TOOLKIT_RESULT_OK)
        return snackbar_result;
      if (window->suspended) continue;
      if (window->external_animation_active && window->configured) {
        any_active_animations = true;
        if (now >= window->external_animation_deadline) {
          window->external_animation_deadline =
              now + std::chrono::milliseconds(16);
          const auto refresh_result = plainroot::toolkit::refresh_window_ui(
              window.get(), error_buffer, error_buffer_size);
          if (refresh_result != PLAINROOT_TOOLKIT_RESULT_OK)
            return refresh_result;
        }
        if (!next_animation_deadline ||
            window->external_animation_deadline < *next_animation_deadline)
          next_animation_deadline = window->external_animation_deadline;
      }
      if (window->ui_context != nullptr) {
        float delta_seconds = 0.0F;
        if (window->animation_tick_initialized) {
          delta_seconds = std::chrono::duration<float>(
              now - window->last_animation_tick).count();
        }
        window->last_animation_tick = now;
        window->animation_tick_initialized = true;
        uint32_t needs_redraw = 0;
        uint32_t has_active_animations = 0;
        const auto motion_result = plainroot_ui_context_advance_animations_v1(
            window->ui_context, std::clamp(delta_seconds, 0.0F, 1.0F),
            &needs_redraw, &has_active_animations);
        if (motion_result != PLAINROOT_UI_RESULT_OK) {
          plainroot::toolkit::set_error(
              error_buffer, error_buffer_size,
              "unable to advance UI motion animations");
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
        }
        any_active_animations =
            any_active_animations || has_active_animations != 0U;
        if (has_active_animations != 0U) {
          const auto ui_animation_deadline =
              now + std::chrono::milliseconds(16);
          if (!next_animation_deadline ||
              ui_animation_deadline < *next_animation_deadline)
            next_animation_deadline = ui_animation_deadline;
        }
        if (needs_redraw != 0U && window->configured) {
          const auto refresh_result = plainroot::toolkit::refresh_window_ui(
              window.get(), error_buffer, error_buffer_size);
          if (refresh_result != PLAINROOT_TOOLKIT_RESULT_OK)
            return refresh_result;
        }
      }
      if (plainroot::toolkit::profile_enabled()) {
        const auto profile_now = std::chrono::steady_clock::now();
        const auto steady_ns = std::chrono::duration_cast<
            std::chrono::nanoseconds>(profile_now.time_since_epoch()).count();
        std::fprintf(stderr,
                     "plainroot-toolkit-frame event=draw-check "
                     "steady_ns=%llu target=%llu dirty=%u pending=%u "
                     "callback_armed=%u configured=%u\n",
                     static_cast<unsigned long long>(steady_ns),
                     static_cast<unsigned long long>(window->id),
                     window->dirty ? 1U : 0U, window->frame_pending ? 1U : 0U,
                     window->frame_callback_armed ? 1U : 0U,
                     window->configured ? 1U : 0U);
      }
      if (window->dirty && window->configured) {
        const auto result = plainroot::toolkit::draw_window(
            window.get(), error_buffer, error_buffer_size);
        if (result != PLAINROOT_TOOLKIT_RESULT_OK)
          return result;
      }
    }
    if (!any_open && !application->keep_alive)
      break;
    application->animations_active = any_active_animations;
    application->animation_deadline_active = any_active_animations;
    if (any_active_animations) {
      application->animation_deadline = next_animation_deadline.value_or(
          std::chrono::steady_clock::now() + std::chrono::milliseconds(16));
    }
    const auto result = plainroot::toolkit::dispatch_events(
        application, -1, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK)
      return result;
    if (std::exchange(application->outputs_changed, false) &&
        application->outputs_changed_callback != nullptr &&
        !application->quit_requested) {
      application->notifying_outputs_changed = true;
      try {
        application->outputs_changed_callback(
            application->outputs_changed_user_data, application);
      } catch (...) {
        application->notifying_outputs_changed = false;
        plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                    "output change callback failed");
        return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
      }
      application->notifying_outputs_changed = false;
    }
    if (plainroot::toolkit::profile_enabled()) {
      const double loop_ms = std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - now).count();
      plainroot::toolkit::record_profile_loop(loop_ms);
    }
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" void
plainroot_toolkit_application_quit(plainroot_toolkit_application *application) {
  if (plainroot::toolkit::on_owner_thread(application))
    application->quit_requested = true;
}

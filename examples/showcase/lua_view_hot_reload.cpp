#include "lua_view_hot_reload.hpp"

#include "demo_ui.hpp"

#include <plainroot/config/config.hpp>
#include <plainroot/toolkit_lua/toolkit_lua.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <exception>
#include <future>
#include <new>
#include <poll.h>
#include <string>
#include <utility>

namespace showcase {
namespace {

struct ReloadTask {
  DemoUi *ui = nullptr;
};

void reload_on_application_thread(void *user_data) {
  auto *task = static_cast<ReloadTask *>(user_data);
  if (task == nullptr || task->ui == nullptr)
    return;

  std::string error;
  if (!task->ui->reload_lua_view(&error)) {
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: Lua UI reload failed: %s\n",
                 error.c_str());
    return;
  }
  std::fprintf(stderr, "plainroot-toolkit-showcase: Lua UI reloaded\n");
}

void destroy_reload_task(void *user_data) {
  delete static_cast<ReloadTask *>(user_data);
}

void watch_source(std::stop_token stop_token,
                  plainroot_toolkit_application *application,
                  std::string source_path, DemoUi *ui,
                  std::promise<std::string> started) {
  bool startup_reported = false;
  auto report_startup = [&](std::string message) {
    if (startup_reported)
      return;
    started.set_value(std::move(message));
    startup_reported = true;
  };

  try {
    plainroot::config::ReloadableDocument document;
    std::string error;
    if (!plainroot::config::ReloadableDocument::create(source_path, document,
                                                       150, {}, &error)) {
      report_startup(error.empty() ? "unable to watch the Lua UI source"
                                   : std::move(error));
      return;
    }
    const int notification_fd = document.notification_fd();
    if (notification_fd < 0) {
      report_startup("Lua UI watcher has no notification fd");
      return;
    }
    report_startup({});
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: watching Lua UI source: %s\n",
                 source_path.c_str());

    while (!stop_token.stop_requested()) {
      int timeout_ms = document.next_timeout_ms();
      if (timeout_ms < 0 || timeout_ms > 250)
        timeout_ms = 250;
      pollfd descriptor{notification_fd, POLLIN, 0};
      const int poll_result = ::poll(&descriptor, 1, timeout_ms);
      if (poll_result < 0) {
        if (errno == EINTR)
          continue;
        std::fprintf(
            stderr,
            "plainroot-toolkit-showcase: Lua UI watcher poll failed (%d)\n",
            errno);
        return;
      }
      if (poll_result > 0 &&
          (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        std::fprintf(stderr, "plainroot-toolkit-showcase: Lua UI watcher "
                             "notification fd failed\n");
        return;
      }

      bool reloaded = false;
      error.clear();
      const auto result = document.dispatch(0, nullptr, &reloaded, &error);
      if (result != PLAINROOT_CONFIG_RESULT_OK) {
        std::fprintf(
            stderr,
            "plainroot-toolkit-showcase: Lua UI source reload rejected: %s\n",
            error.empty() ? "configuration reload failed" : error.c_str());
        if (error.find("watch root is unavailable") != std::string::npos)
          return;
        continue;
      }
      if (!reloaded)
        continue;

      auto *task = new (std::nothrow) ReloadTask{ui};
      if (task == nullptr) {
        std::fprintf(
            stderr,
            "plainroot-toolkit-showcase: unable to queue Lua UI reload\n");
        continue;
      }
      const auto post_result = plainroot_toolkit_application_post_v1(
          application, reload_on_application_thread, task, destroy_reload_task);
      if (post_result != PLAINROOT_TOOLKIT_RESULT_OK) {
        delete task;
        std::fprintf(stderr,
                     "plainroot-toolkit-showcase: unable to queue Lua UI "
                     "reload (toolkit result %d)\n",
                     static_cast<int>(post_result));
      }
    }
  } catch (const std::exception &exception) {
    if (!startup_reported) {
      report_startup(exception.what());
      return;
    }
    std::fprintf(stderr,
                 "plainroot-toolkit-showcase: Lua UI watcher failed: %s\n",
                 exception.what());
  } catch (...) {
    if (!startup_reported) {
      report_startup("unexpected error starting the Lua UI watcher");
      return;
    }
    std::fprintf(
        stderr,
        "plainroot-toolkit-showcase: Lua UI watcher stopped unexpectedly\n");
  }
}

} // namespace

LuaViewHotReload::~LuaViewHotReload() { stop(); }

bool LuaViewHotReload::start(plainroot_toolkit_application *application,
                             std::string_view source_path, DemoUi *ui,
                             std::string *error) {
  if (application == nullptr || source_path.empty() || ui == nullptr ||
      worker_.joinable()) {
    if (error != nullptr)
      *error = "invalid Lua UI watcher arguments";
    return false;
  }

  try {
    std::promise<std::string> started;
    auto startup_result = started.get_future();
    worker_ = std::jthread(
        [application, source_path = std::string(source_path), ui,
         started = std::move(started)](std::stop_token stop_token) mutable {
          watch_source(stop_token, application, source_path, ui,
                       std::move(started));
        });
    auto startup_error = startup_result.get();
    if (!startup_error.empty()) {
      stop();
      if (error != nullptr)
        *error = std::move(startup_error);
      return false;
    }
    if (error != nullptr)
      error->clear();
    return true;
  } catch (const std::exception &exception) {
    stop();
    if (error != nullptr)
      *error = exception.what();
    return false;
  } catch (...) {
    stop();
    if (error != nullptr)
      *error = "unable to start the Lua UI watcher";
    return false;
  }
}

void LuaViewHotReload::stop() noexcept {
  if (!worker_.joinable())
    return;
  worker_.request_stop();
  worker_.join();
}

} // namespace showcase

#include "system_info_poller.hpp"

#include "demo_ui.hpp"
#include "i18n.hpp"

#include <chrono>
#include <cstdio>
#include <new>
#include <system_error>

namespace showcase {
namespace {

struct UpdateTask {
  DemoUi *ui;
  plainroot_system_info_snapshot_v1 snapshot;
};

void apply_update(void *data) {
  const auto *update = static_cast<const UpdateTask *>(data);
  update->ui->update_system_info(update->snapshot);
}

void destroy_update(void *data) { delete static_cast<UpdateTask *>(data); }

} // namespace

SystemInfoPoller::~SystemInfoPoller() { stop(); }

bool SystemInfoPoller::start(plainroot_toolkit_application *application,
                             DemoUi *ui) {
  if (application == nullptr || ui == nullptr || !sampler_.valid() ||
      thread_.joinable())
    return false;
  application_ = application;
  ui_ = ui;
  try {
    thread_ = std::jthread([this](std::stop_token token) { run(token); });
    return true;
  } catch (const std::system_error &) {
    application_ = nullptr;
    ui_ = nullptr;
    return false;
  }
}

void SystemInfoPoller::stop() {
  if (!thread_.joinable())
    return;
  thread_.request_stop();
  wake_.notify_all();
  thread_.join();
  application_ = nullptr;
  ui_ = nullptr;
}

void SystemInfoPoller::run(std::stop_token stop_token) {
  while (!stop_token.stop_requested()) {
    std::string error;
    const auto snapshot = sampler_.sample(&error);
    if (snapshot.has_value()) {
      auto *update = new (std::nothrow) UpdateTask{ui_, *snapshot};
      if (update == nullptr)
        break;
      const auto result = plainroot_toolkit_application_post_v1(
          application_, apply_update, update, destroy_update);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
        delete update;
        if (!stop_token.stop_requested())
          std::fprintf(stderr, "plainroot-toolkit-showcase: %s (%u)\n",
                       _("unable to post system information update"),
                       static_cast<unsigned>(result));
        break;
      }
    } else if (!error.empty()) {
      std::fprintf(stderr, "plainroot-toolkit-showcase: %s\n", error.c_str());
    }

    std::unique_lock lock(mutex_);
    wake_.wait_for(lock, stop_token, std::chrono::seconds(1),
                   [] { return false; });
  }
}

} // namespace showcase

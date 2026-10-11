#pragma once

#include <plainroot/system_info/system_info.hpp>
#include <plainroot/toolkit/toolkit.h>

#include <condition_variable>
#include <mutex>
#include <thread>

namespace showcase {

class DemoUi;

class SystemInfoPoller final {
public:
  SystemInfoPoller() = default;
  ~SystemInfoPoller();
  SystemInfoPoller(const SystemInfoPoller&) = delete;
  SystemInfoPoller& operator=(const SystemInfoPoller&) = delete;

  bool start(plainroot_toolkit_application* application, DemoUi* ui);
  void stop();

private:
  void run(std::stop_token stop_token);

  plainroot_toolkit_application* application_ = nullptr;
  DemoUi* ui_ = nullptr;
  plainroot::system_info::Sampler sampler_;
  std::mutex mutex_;
  std::condition_variable_any wake_;
  std::jthread thread_;
};

} // namespace showcase

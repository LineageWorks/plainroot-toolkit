#pragma once

#include <lattice/system_info/system_info.hpp>
#include <lattice/toolkit/toolkit.h>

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

  bool start(lattice_toolkit_application* application, DemoUi* ui);
  void stop();

private:
  void run(std::stop_token stop_token);

  lattice_toolkit_application* application_ = nullptr;
  DemoUi* ui_ = nullptr;
  lattice::system_info::Sampler sampler_;
  std::mutex mutex_;
  std::condition_variable_any wake_;
  std::jthread thread_;
};

} // namespace showcase

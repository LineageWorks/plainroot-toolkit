#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace showcase {

struct AudioSource {
  std::string label;
  std::string node_name;
  bool sink_monitor = false;
};

class AudioSourceMonitor final {
 public:
  static constexpr std::size_t kBarCount = 1024;
  using BarsChangedFn = void (*)(
      void*, const std::array<double, kBarCount>&);

  AudioSourceMonitor();
  ~AudioSourceMonitor();
  AudioSourceMonitor(const AudioSourceMonitor&) = delete;
  AudioSourceMonitor& operator=(const AudioSourceMonitor&) = delete;

  bool start(plainroot_toolkit_application* application,
             BarsChangedFn callback, void* user_data,
             std::string* error);
  void stop();
  const std::vector<AudioSource>& sources() const noexcept;
  bool select_source(std::size_t index);
  void set_bar_count(uint32_t bar_count) noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace showcase

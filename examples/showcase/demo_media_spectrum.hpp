#pragma once

#include "demo_media_audio.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <string>

struct plainroot_audio_visualizer;

namespace showcase {

class AudioSpectrumProcessor final {
 public:
  AudioSpectrumProcessor() = default;
  ~AudioSpectrumProcessor();
  AudioSpectrumProcessor(const AudioSpectrumProcessor&) = delete;
  AudioSpectrumProcessor& operator=(const AudioSpectrumProcessor&) = delete;

  bool initialize(std::string* error);
  void reset() noexcept;
  void set_bar_count(uint32_t bar_count) noexcept;
  void process_snapshot(const double* spectrum, std::size_t spectrum_bins,
                       int spectrum_channels, const float* waveform,
                       std::size_t waveform_frames);
  std::array<double, AudioSourceMonitor::kBarCount> snapshot() const;

 private:
  plainroot_audio_visualizer* visualizer_ = nullptr;
  std::array<double, AudioSourceMonitor::kBarCount> visual_bars_{};
  std::array<std::atomic<double>, AudioSourceMonitor::kBarCount> bars_{};
  std::atomic<uint32_t> requested_bar_count_{
      static_cast<uint32_t>(AudioSourceMonitor::kBarCount)};
  uint32_t active_bar_count_ =
      static_cast<uint32_t>(AudioSourceMonitor::kBarCount);
};

}  // namespace showcase

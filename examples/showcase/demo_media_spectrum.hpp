#pragma once

#include "demo_media_audio.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <string>

struct cava_plan;
struct lattice_audio_visualizer;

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
  void process(const float* interleaved, std::size_t frame_count,
               int input_channels);
  std::array<double, AudioSourceMonitor::kBarCount> snapshot() const;

 private:
  // cava_init() takes output bars per channel, not FFT input bins. Keep a
  // high-resolution spectrum and let the active view choose output bar count.
  static constexpr std::size_t kAnalyzerBarsPerChannel =
      AudioSourceMonitor::kBarCount;
  static constexpr std::size_t kAnalyzerChannels = 2;
  static constexpr std::size_t kMaxFramesPerCall = 4096;

  cava_plan* analyzer_ = nullptr;
  lattice_audio_visualizer* visualizer_ = nullptr;
  std::array<double, kMaxFramesPerCall * kAnalyzerChannels> analyzer_input_{};
  std::array<double, kAnalyzerBarsPerChannel * kAnalyzerChannels> spectrum_{};
  std::array<double, AudioSourceMonitor::kBarCount> visual_bars_{};
  std::array<std::atomic<double>, AudioSourceMonitor::kBarCount> bars_{};
  std::atomic<uint32_t> requested_bar_count_{
      static_cast<uint32_t>(AudioSourceMonitor::kBarCount)};
  uint32_t active_bar_count_ =
      static_cast<uint32_t>(AudioSourceMonitor::kBarCount);
};

}  // namespace showcase

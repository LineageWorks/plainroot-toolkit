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
  void process(const float* interleaved, std::size_t frame_count,
               int input_channels);
  std::array<double, AudioSourceMonitor::kBarCount> snapshot() const;

 private:
  // cava_init() takes output bars per channel, not FFT input bins. Keep its
  // output close to the number of bars the showcase displays.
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
};

}  // namespace showcase

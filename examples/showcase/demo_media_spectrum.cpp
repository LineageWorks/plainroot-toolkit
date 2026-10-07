#include "demo_media_spectrum.hpp"

#include <cava/cavacore.h>
#include <lattice/audio_visualizer/visualizer.h>

#include <algorithm>
#include <cmath>

namespace showcase {

AudioSpectrumProcessor::~AudioSpectrumProcessor() {
  if (visualizer_ != nullptr)
    lattice_audio_visualizer_destroy(visualizer_);
  if (analyzer_ != nullptr) cava_destroy(analyzer_);
}

bool AudioSpectrumProcessor::initialize(std::string* error) {
  analyzer_ = cava_init(static_cast<int>(kAnalyzerBarsPerChannel), 48000,
                        static_cast<int>(kAnalyzerChannels), 1, 0.35, 50,
                        10000);
  if (analyzer_ == nullptr) {
    if (error != nullptr) *error = "unable to initialize Cava analyzer";
    return false;
  }
  lattice_audio_visualizer_options_v1 options{};
  if (lattice_audio_visualizer_options_default_v1(&options) !=
      LATTICE_AUDIO_VISUALIZER_RESULT_OK) {
    if (error != nullptr) *error = "unable to initialize visualizer options";
    return false;
  }
  options.bar_count = static_cast<uint32_t>(AudioSourceMonitor::kBarCount);
  visualizer_ = lattice_audio_visualizer_create_v1(&options);
  if (visualizer_ == nullptr) {
    if (error != nullptr) *error = "unable to create audio visualizer";
    return false;
  }
  return true;
}

void AudioSpectrumProcessor::reset() noexcept {
  for (auto& bar : bars_) bar.store(0.0, std::memory_order_release);
}

void AudioSpectrumProcessor::process(const float* interleaved,
                                     std::size_t frame_count,
                                     int input_channels) {
  if (analyzer_ == nullptr || visualizer_ == nullptr || interleaved == nullptr ||
      frame_count == 0 || input_channels <= 0)
    return;
  for (std::size_t offset = 0; offset < frame_count;
       offset += kMaxFramesPerCall) {
    const std::size_t count =
        std::min(kMaxFramesPerCall, frame_count - offset);
    double energy = 0.0;
    for (std::size_t frame = 0; frame < count; ++frame) {
      const float left = interleaved[(offset + frame) *
          static_cast<std::size_t>(input_channels)];
      const float right = input_channels > 1
          ? interleaved[(offset + frame) *
                static_cast<std::size_t>(input_channels) + 1]
          : left;
      analyzer_input_[frame * 2] = static_cast<double>(left) * 32767.0;
      analyzer_input_[frame * 2 + 1] = static_cast<double>(right) * 32767.0;
      energy += static_cast<double>(left) * left +
                static_cast<double>(right) * right;
    }
    cava_execute(analyzer_input_.data(), static_cast<int>(count * 2),
                 spectrum_.data(), analyzer_);
    lattice_audio_visualizer_frame_v1 audio_frame{
        sizeof(lattice_audio_visualizer_frame_v1), spectrum_.data(),
        static_cast<uint32_t>(spectrum_.size()),
        static_cast<uint32_t>(kAnalyzerChannels),
        std::clamp(std::sqrt(energy / static_cast<double>(count * 2)),
                   0.0, 1.0)};
    uint32_t required_bars = 0;
    if (lattice_audio_visualizer_process_v1(
            visualizer_, &audio_frame, visual_bars_.data(),
            static_cast<uint32_t>(visual_bars_.size()), &required_bars) ==
        LATTICE_AUDIO_VISUALIZER_RESULT_OK) {
      for (std::size_t index = 0; index < visual_bars_.size(); ++index)
        bars_[index].store(visual_bars_[index], std::memory_order_release);
    }
  }
}

std::array<double, AudioSourceMonitor::kBarCount>
AudioSpectrumProcessor::snapshot() const {
  std::array<double, AudioSourceMonitor::kBarCount> current{};
  for (std::size_t index = 0; index < current.size(); ++index)
    current[index] = bars_[index].load(std::memory_order_acquire);
  return current;
}

}  // namespace showcase

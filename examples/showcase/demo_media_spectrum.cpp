#include "demo_media_spectrum.hpp"
#include "i18n.hpp"

#include <plainroot/audio_visualizer/visualizer.h>

#include <algorithm>
#include <cmath>

namespace showcase {

AudioSpectrumProcessor::~AudioSpectrumProcessor() {
  if (visualizer_ != nullptr)
    plainroot_audio_visualizer_destroy(visualizer_);
}

bool AudioSpectrumProcessor::initialize(std::string *error) {
  plainroot_audio_visualizer_options_v1 options{};
  if (plainroot_audio_visualizer_options_default_v1(&options) !=
      PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
    if (error != nullptr)
      *error = _("unable to initialize visualizer options");
    return false;
  }
  options.bar_count = static_cast<uint32_t>(AudioSourceMonitor::kBarCount);
  visualizer_ = plainroot_audio_visualizer_create_v1(&options);
  if (visualizer_ == nullptr) {
    if (error != nullptr)
      *error = _("unable to create audio visualizer");
    return false;
  }
  return true;
}

void AudioSpectrumProcessor::reset() noexcept {
  for (auto &bar : bars_)
    bar.store(0.0, std::memory_order_release);
}

void AudioSpectrumProcessor::set_bar_count(uint32_t bar_count) noexcept {
  if (bar_count == 0)
    bar_count = 1;
  bar_count = std::min<uint32_t>(
      bar_count, static_cast<uint32_t>(AudioSourceMonitor::kBarCount));
  requested_bar_count_.store(bar_count, std::memory_order_release);
}

void AudioSpectrumProcessor::process_snapshot(const double *spectrum,
                                              std::size_t spectrum_bins,
                                              int spectrum_channels,
                                              const float *waveform,
                                              std::size_t waveform_frames) {
  if (visualizer_ == nullptr || spectrum == nullptr || spectrum_bins == 0 ||
      spectrum_channels <= 0 || waveform == nullptr || waveform_frames == 0)
    return;
  const uint32_t requested_bar_count =
      requested_bar_count_.load(std::memory_order_acquire);
  if (requested_bar_count != active_bar_count_) {
    plainroot_audio_visualizer_options_v1 options{};
    if (plainroot_audio_visualizer_options_default_v1(&options) ==
        PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
      options.bar_count = requested_bar_count;
      if (plainroot_audio_visualizer_set_options_v1(visualizer_, &options) ==
          PLAINROOT_AUDIO_VISUALIZER_RESULT_OK)
        active_bar_count_ = requested_bar_count;
    }
  }
  double energy = 0.0;
  for (std::size_t frame = 0; frame < waveform_frames; ++frame) {
    const double sample =
        std::clamp(static_cast<double>(waveform[frame]), -1.0, 1.0);
    energy += sample * sample;
  }
  plainroot_audio_visualizer_frame_v1 audio_frame{
      sizeof(plainroot_audio_visualizer_frame_v1), spectrum,
      static_cast<uint32_t>(spectrum_bins *
                            static_cast<std::size_t>(spectrum_channels)),
      static_cast<uint32_t>(spectrum_channels),
      std::clamp(std::sqrt(energy / static_cast<double>(waveform_frames)), 0.0,
                 1.0)};
  uint32_t required_bars = 0;
  if (plainroot_audio_visualizer_process_v1(
          visualizer_, &audio_frame, visual_bars_.data(),
          static_cast<uint32_t>(visual_bars_.size()),
          &required_bars) == PLAINROOT_AUDIO_VISUALIZER_RESULT_OK) {
    for (std::size_t index = 0; index < visual_bars_.size(); ++index) {
      const double value = index < required_bars ? visual_bars_[index] : 0.0;
      bars_[index].store(value, std::memory_order_release);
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

} // namespace showcase

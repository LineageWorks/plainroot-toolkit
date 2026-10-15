#include "demo_media_audio.hpp"
#include "demo_media_spectrum.hpp"
#include "i18n.hpp"

#include <plainroot/audio/audio.h>

#include <pipewire/context.h>
#include <pipewire/core.h>
#include <pipewire/keys.h>
#include <pipewire/pipewire.h>
#include <pipewire/thread-loop.h>
#include <spa/utils/hook.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

namespace showcase {

struct AudioSourceMonitor::Impl {
  BarsChangedFn callback = nullptr;
  void *callback_data = nullptr;
  pw_thread_loop *loop = nullptr;
  pw_context *context = nullptr;
  pw_core *core = nullptr;
  pw_registry *registry = nullptr;
  plainroot_audio_capture *capture = nullptr;
  spa_hook core_listener{};
  spa_hook registry_listener{};
  std::vector<AudioSource> sources;
  AudioSpectrumProcessor spectrum_processor;
  std::mutex capture_mutex;
  std::atomic<std::uint64_t> source_generation{0};
  std::jthread meter_thread;
  std::jthread source_thread;
  std::mutex source_request_mutex;
  std::condition_variable_any source_request_wake;
  std::optional<std::size_t> pending_source;
  uint32_t sync_sequence = SPA_ID_INVALID;
  uint32_t completed_sequence = SPA_ID_INVALID;
  bool loop_started = false;
  bool pipewire_initialized = false;
  bool discovery_complete = false;

  bool connect_source_locked(std::size_t index) {
    if (index >= sources.size())
      return false;
    std::lock_guard lock(capture_mutex);
    source_generation.fetch_add(1, std::memory_order_release);
    spectrum_processor.reset();
    if (capture != nullptr) {
      plainroot_audio_capture_stop_v1(capture);
      plainroot_audio_capture_destroy_v1(capture);
      capture = nullptr;
    }
    const auto &source = sources[index];
    plainroot_audio_options_v1 options{};
    if (plainroot_audio_options_default_v1(&options) !=
        PLAINROOT_AUDIO_RESULT_OK)
      return false;
    options.source_kind = source.sink_monitor
                              ? PLAINROOT_AUDIO_SOURCE_OUTPUT_MONITOR_NODE
                              : PLAINROOT_AUDIO_SOURCE_INPUT_NODE;
    options.source_node_name = source.node_name.c_str();
    options.spectrum_bins = AudioSourceMonitor::kBarCount;
    std::array<char, 512> error{};
    if (plainroot_audio_capture_create_v1(&options, &capture, error.data(),
                                          error.size()) !=
        PLAINROOT_AUDIO_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-showcase: %s: %s\n",
                   _("audio capture creation failed"), error.data());
      return false;
    }
    if (plainroot_audio_capture_start_v1(capture, error.data(), error.size()) !=
        PLAINROOT_AUDIO_RESULT_OK) {
      std::fprintf(stderr, "plainroot-toolkit-showcase: %s: %s\n",
                   _("audio capture startup failed"), error.data());
      plainroot_audio_capture_destroy_v1(capture);
      capture = nullptr;
      return false;
    }
    return true;
  }

  static void core_done(void *data, uint32_t id, int seq) {
    auto *self = static_cast<Impl *>(data);
    if (id == PW_ID_CORE && static_cast<uint32_t>(seq) == self->sync_sequence) {
      self->completed_sequence = static_cast<uint32_t>(seq);
      pw_thread_loop_signal(self->loop, false);
    }
  }

  static void registry_global(void *data, uint32_t, uint32_t, const char *type,
                              uint32_t, const spa_dict *properties) {
    if (type == nullptr || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0 ||
        properties == nullptr)
      return;
    auto *self = static_cast<Impl *>(data);
    if (self->discovery_complete)
      return;
    const char *media_class = spa_dict_lookup(properties, PW_KEY_MEDIA_CLASS);
    const bool is_sink =
        media_class != nullptr && std::strcmp(media_class, "Audio/Sink") == 0;
    if (!is_sink && (media_class == nullptr ||
                     std::strcmp(media_class, "Audio/Source") != 0))
      return;
    const char *node_name = spa_dict_lookup(properties, PW_KEY_NODE_NAME);
    if (node_name == nullptr || node_name[0] == '\0')
      return;
    const char *description =
        spa_dict_lookup(properties, PW_KEY_NODE_DESCRIPTION);
    if (description == nullptr || description[0] == '\0')
      description = node_name;
    AudioSource source;
    source.node_name = node_name;
    source.sink_monitor = is_sink;
    source.label = is_sink ? _("Output monitor — ") : _("Input — ");
    source.label += description;
    source.label += " [";
    source.label += node_name;
    source.label += "]";
    self->sources.push_back(std::move(source));
  }

  bool discover(std::string *error) {
    static const pw_core_events core_events = [] {
      pw_core_events events{};
      events.version = PW_VERSION_CORE_EVENTS;
      events.done = core_done;
      return events;
    }();
    static const pw_registry_events registry_events = [] {
      pw_registry_events events{};
      events.version = PW_VERSION_REGISTRY_EVENTS;
      events.global = registry_global;
      return events;
    }();
    spa_zero(core_listener);
    spa_zero(registry_listener);
    loop = pw_thread_loop_new("plainroot-toolkit-media", nullptr);
    if (loop == nullptr) {
      if (error != nullptr)
        *error = _("unable to create PipeWire thread loop");
      return false;
    }
    context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
    if (context == nullptr) {
      if (error != nullptr)
        *error = _("unable to create PipeWire context");
      return false;
    }
    core = pw_context_connect(context, nullptr, 0);
    if (core == nullptr) {
      if (error != nullptr)
        *error = _("unable to connect to PipeWire");
      return false;
    }
    pw_core_add_listener(core, &core_listener, &core_events, this);
    registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
    if (registry == nullptr) {
      if (error != nullptr)
        *error = _("unable to enumerate PipeWire sources");
      return false;
    }
    pw_registry_add_listener(registry, &registry_listener, &registry_events,
                             this);
    if (pw_thread_loop_start(loop) < 0) {
      if (error != nullptr)
        *error = _("unable to start PipeWire thread loop");
      return false;
    }
    loop_started = true;
    pw_thread_loop_lock(loop);
    const int sequence = pw_core_sync(core, PW_ID_CORE, 0);
    if (sequence < 0) {
      pw_thread_loop_unlock(loop);
      if (error != nullptr)
        *error = _("unable to enumerate PipeWire nodes");
      return false;
    }
    sync_sequence = static_cast<uint32_t>(sequence);
    while (sync_sequence != completed_sequence)
      pw_thread_loop_wait(loop);
    std::sort(sources.begin(), sources.end(),
              [](const AudioSource &a, const AudioSource &b) {
                if (a.sink_monitor != b.sink_monitor)
                  return a.sink_monitor;
                return a.label < b.label;
              });
    discovery_complete = true;
    pw_thread_loop_unlock(loop);
    return true;
  }

  bool connect_source(std::size_t index) {
    return index < sources.size() && connect_source_locked(index);
  }

  bool queue_source_change(std::size_t index) {
    if (index >= sources.size() || loop == nullptr || core == nullptr)
      return false;
    {
      std::lock_guard lock(source_request_mutex);
      pending_source = index;
    }
    source_request_wake.notify_one();
    return true;
  }

  bool start(BarsChangedFn changed, void *user_data, std::string *error) {
    callback = changed;
    callback_data = user_data;
    pw_init(nullptr, nullptr);
    pipewire_initialized = true;
    if (!spectrum_processor.initialize(error))
      return false;
    if (!discover(error))
      return false;
    if (sources.empty())
      return true;
    source_thread = std::jthread([this](std::stop_token token) {
      std::unique_lock lock(source_request_mutex);
      while (!token.stop_requested()) {
        source_request_wake.wait(lock, token,
                                 [this] { return pending_source.has_value(); });
        if (token.stop_requested())
          break;
        const std::size_t index = *pending_source;
        pending_source.reset();
        lock.unlock();
        (void)connect_source(index);
        lock.lock();
      }
    });
    meter_thread = std::jthread([this](std::stop_token token) {
      std::mutex wait_mutex;
      std::condition_variable_any wake;
      std::unique_lock lock(wait_mutex);
      std::array<double, AudioSourceMonitor::kBarCount> previous{};
      previous.fill(-1.0);
      auto previous_publish = std::chrono::steady_clock::now();
      std::uint64_t audio_sequence = 0;
      std::uint64_t observed_generation = 0;
      std::array<float, PLAINROOT_AUDIO_WAVEFORM_FRAMES> waveform{};
      std::array<double, PLAINROOT_AUDIO_MAX_SPECTRUM_BINS * 2u> spectrum{};
      while (!token.stop_requested()) {
        const auto generation =
            source_generation.load(std::memory_order_acquire);
        if (generation != observed_generation) {
          audio_sequence = 0;
          observed_generation = generation;
        }
        {
          std::lock_guard capture_lock(capture_mutex);
          if (capture != nullptr) {
            plainroot_audio_snapshot_v1 snapshot{};
            snapshot.struct_size = sizeof(snapshot);
            if (plainroot_audio_capture_read_v1(
                    capture, nullptr, 0, waveform.data(), waveform.size(),
                    spectrum.data(), spectrum.size(),
                    &snapshot) == PLAINROOT_AUDIO_RESULT_OK &&
                snapshot.sequence != 0 && snapshot.sequence != audio_sequence) {
              spectrum_processor.process_snapshot(
                  spectrum.data(), snapshot.spectrum_bins,
                  static_cast<int>(snapshot.spectrum_channels), waveform.data(),
                  snapshot.waveform_frames);
              audio_sequence = snapshot.sequence;
            }
          }
        }
        const auto current = spectrum_processor.snapshot();
        bool changed = false;
        for (size_t index = 0; index < current.size(); ++index) {
          changed =
              changed || std::abs(current[index] - previous[index]) > 0.002;
        }
        const auto now = std::chrono::steady_clock::now();
        if (callback != nullptr &&
            (changed ||
             now - previous_publish >= std::chrono::milliseconds(500))) {
          callback(callback_data, current);
          previous = current;
          previous_publish = now;
        }
        wake.wait_for(lock, token, std::chrono::milliseconds(50),
                      [] { return false; });
      }
    });
    return true;
  }

  void stop() {
    if (source_thread.joinable()) {
      source_thread.request_stop();
      source_request_wake.notify_all();
      source_thread.join();
    }
    if (meter_thread.joinable()) {
      meter_thread.request_stop();
      meter_thread.join();
    }
    {
      std::lock_guard capture_lock(capture_mutex);
      if (capture != nullptr) {
        plainroot_audio_capture_stop_v1(capture);
        plainroot_audio_capture_destroy_v1(capture);
        capture = nullptr;
      }
    }
    if (loop != nullptr) {
      if (loop_started)
        pw_thread_loop_stop(loop);
      if (registry != nullptr) {
        spa_hook_remove(&registry_listener);
        pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
        registry = nullptr;
      }
      if (core != nullptr) {
        spa_hook_remove(&core_listener);
        pw_core_disconnect(core);
        core = nullptr;
      }
      if (context != nullptr) {
        pw_context_destroy(context);
        context = nullptr;
      }
      pw_thread_loop_destroy(loop);
      loop = nullptr;
      loop_started = false;
    }
    if (pipewire_initialized) {
      pw_deinit();
      pipewire_initialized = false;
    }
    callback = nullptr;
    callback_data = nullptr;
  }
};

AudioSourceMonitor::AudioSourceMonitor() : impl_(std::make_unique<Impl>()) {}
AudioSourceMonitor::~AudioSourceMonitor() { stop(); }

bool AudioSourceMonitor::start(plainroot_toolkit_application *application,
                               BarsChangedFn callback, void *user_data,
                               std::string *error) {
  return impl_ != nullptr && application != nullptr &&
         impl_->start(callback, user_data, error);
}

void AudioSourceMonitor::stop() {
  if (impl_ != nullptr)
    impl_->stop();
}

const std::vector<AudioSource> &AudioSourceMonitor::sources() const noexcept {
  static const std::vector<AudioSource> empty;
  return impl_ == nullptr ? empty : impl_->sources;
}

bool AudioSourceMonitor::select_source(std::size_t index) {
  return impl_ != nullptr && impl_->queue_source_change(index);
}

void AudioSourceMonitor::set_bar_count(uint32_t bar_count) noexcept {
  if (impl_ != nullptr)
    impl_->spectrum_processor.set_bar_count(bar_count);
}

} // namespace showcase

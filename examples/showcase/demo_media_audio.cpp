#include "demo_media_audio.hpp"
#include "demo_media_spectrum.hpp"

#include <pipewire/context.h>
#include <pipewire/core.h>
#include <pipewire/keys.h>
#include <pipewire/pipewire.h>
#include <pipewire/stream.h>
#include <pipewire/thread-loop.h>
#include <spa/param/audio/raw-utils.h>
#include <spa/param/audio/raw.h>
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
  static constexpr std::size_t kMaxPipeWireFramesPerChunk = 4096;

  BarsChangedFn callback = nullptr;
  void* callback_data = nullptr;
  pw_thread_loop* loop = nullptr;
  pw_context* context = nullptr;
  pw_core* core = nullptr;
  pw_registry* registry = nullptr;
  pw_stream* stream = nullptr;
  spa_hook core_listener{};
  spa_hook registry_listener{};
  spa_hook stream_listener{};
  std::vector<AudioSource> sources;
  AudioSpectrumProcessor spectrum_processor;
  std::atomic<int> channels{2};
  std::jthread meter_thread;
  std::jthread source_thread;
  std::mutex source_request_mutex;
  std::condition_variable_any source_request_wake;
  std::optional<std::size_t> pending_source;
  uint32_t sync_sequence = SPA_ID_INVALID;
  uint32_t completed_sequence = SPA_ID_INVALID;
  bool loop_started = false;
  bool discovery_complete = false;

  bool connect_source_locked(std::size_t index) {
    if (index >= sources.size() || loop == nullptr || core == nullptr)
      return false;
    spectrum_processor.reset();
    if (stream != nullptr) {
      spa_hook_remove(&stream_listener);
      pw_stream_destroy(stream);
      stream = nullptr;
    }
    const auto& source = sources[index];
    pw_properties* properties = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio",
        PW_KEY_MEDIA_CATEGORY, "Capture",
        PW_KEY_MEDIA_ROLE, "DSP",
        PW_KEY_NODE_NAME, "lattice-toolkit-showcase-audio",
        PW_KEY_TARGET_OBJECT, source.node_name.c_str(),
        nullptr);
    if (properties != nullptr && source.sink_monitor) {
      pw_properties_set(properties, PW_KEY_STREAM_CAPTURE_SINK, "true");
      pw_properties_set(properties, PW_KEY_STREAM_MONITOR, "true");
    }
    stream = properties == nullptr
        ? nullptr
        : pw_stream_new(core, "Lattice Toolkit Showcase audio", properties);
    if (stream == nullptr) return false;
    static const pw_stream_events events = [] {
      pw_stream_events value{};
      value.version = PW_VERSION_STREAM_EVENTS;
      value.state_changed = stream_state_changed;
      value.param_changed = stream_param_changed;
      value.process = stream_process;
      return value;
    }();
    spa_zero(stream_listener);
    pw_stream_add_listener(stream, &stream_listener, &events, this);
    spa_audio_info_raw format{};
    format.format = SPA_AUDIO_FORMAT_F32;
    format.rate = 48000;
    format.channels = 2;
    format.position[0] = SPA_AUDIO_CHANNEL_FL;
    format.position[1] = SPA_AUDIO_CHANNEL_FR;
    uint8_t pod_buffer[1024];
    spa_pod_builder builder = SPA_POD_BUILDER_INIT(pod_buffer,
                                                   sizeof(pod_buffer));
    const spa_pod* params[] = {
      spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &format),
    };
    const int result = pw_stream_connect(
        stream, PW_DIRECTION_INPUT, PW_ID_ANY,
        static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT |
                                     PW_STREAM_FLAG_MAP_BUFFERS),
        params, 1);
    return result >= 0;
  }

  static void core_done(void* data, uint32_t id, int seq) {
    auto* self = static_cast<Impl*>(data);
    if (id == PW_ID_CORE && static_cast<uint32_t>(seq) == self->sync_sequence) {
      self->completed_sequence = static_cast<uint32_t>(seq);
      pw_thread_loop_signal(self->loop, false);
    }
  }

  static void registry_global(void* data, uint32_t, uint32_t,
                              const char* type, uint32_t,
                              const spa_dict* properties) {
    if (type == nullptr || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0 ||
        properties == nullptr)
      return;
    auto* self = static_cast<Impl*>(data);
    if (self->discovery_complete) return;
    const char* media_class = spa_dict_lookup(properties, PW_KEY_MEDIA_CLASS);
    const bool is_sink = media_class != nullptr &&
        std::strcmp(media_class, "Audio/Sink") == 0;
    if (!is_sink && (media_class == nullptr ||
        std::strcmp(media_class, "Audio/Source") != 0))
      return;
    const char* node_name = spa_dict_lookup(properties, PW_KEY_NODE_NAME);
    if (node_name == nullptr || node_name[0] == '\0') return;
    const char* description =
        spa_dict_lookup(properties, PW_KEY_NODE_DESCRIPTION);
    if (description == nullptr || description[0] == '\0') description = node_name;
    AudioSource source;
    source.node_name = node_name;
    source.sink_monitor = is_sink;
    source.label = is_sink ? "Output monitor — " : "Input — ";
    source.label += description;
    source.label += " [";
    source.label += node_name;
    source.label += "]";
    self->sources.push_back(std::move(source));
  }

  static void stream_state_changed(void*, enum pw_stream_state,
                                   enum pw_stream_state, const char*) {}

  static void stream_param_changed(void* data, uint32_t id,
                                   const spa_pod* param) {
    if (id != SPA_PARAM_Format || param == nullptr) return;
    spa_audio_info_raw format{};
    if (spa_format_audio_raw_parse(param, &format) == 0 &&
        format.format == SPA_AUDIO_FORMAT_F32 && format.channels > 0)
      static_cast<Impl*>(data)->channels.store(
          static_cast<int>(format.channels), std::memory_order_release);
  }

  static void stream_process(void* data) {
    auto* self = static_cast<Impl*>(data);
    pw_buffer* buffer = pw_stream_dequeue_buffer(self->stream);
    if (buffer == nullptr || buffer->buffer == nullptr) return;
    spa_buffer* audio = buffer->buffer;
    const int channels = self->channels.load(std::memory_order_acquire);
    if (audio->n_datas > 0 && audio->datas[0].data != nullptr &&
        audio->datas[0].chunk != nullptr && channels > 0) {
      const auto& chunk = *audio->datas[0].chunk;
      const auto* bytes = static_cast<const uint8_t*>(audio->datas[0].data);
      const size_t data_offset = std::min(
          static_cast<size_t>(chunk.offset),
          static_cast<size_t>(audio->datas[0].maxsize));
      const size_t frame_stride = chunk.stride > 0
          ? static_cast<size_t>(chunk.stride)
          : sizeof(float) * static_cast<size_t>(channels);
      const size_t available = std::min(
          static_cast<size_t>(chunk.size),
          static_cast<size_t>(audio->datas[0].maxsize) - data_offset);
      const size_t frame_count = frame_stride >= sizeof(float) *
              static_cast<size_t>(channels)
          ? available / frame_stride
          : 0;
      if (frame_count > 0 && frame_stride == sizeof(float) *
              static_cast<size_t>(channels)) {
        const auto* samples = reinterpret_cast<const float*>(bytes + data_offset);
        self->spectrum_processor.process(samples, frame_count, channels);
      } else if (frame_count > 0) {
        // Repack unusual padded frame strides before passing samples to Cava.
        for (size_t offset = 0; offset < frame_count;
             offset += kMaxPipeWireFramesPerChunk) {
          const size_t count = std::min(kMaxPipeWireFramesPerChunk,
                                        frame_count - offset);
          std::array<float, kMaxPipeWireFramesPerChunk * 2> repacked{};
          for (size_t frame = 0; frame < count; ++frame) {
            const auto* values = reinterpret_cast<const float*>(bytes +
                data_offset + (offset + frame) * frame_stride);
            repacked[frame * 2] = values[0];
            repacked[frame * 2 + 1] = channels > 1 ? values[1] : values[0];
          }
          self->spectrum_processor.process(repacked.data(), count, 2);
        }
      }
    }
    pw_stream_queue_buffer(self->stream, buffer);
  }

  bool discover(std::string* error) {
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
    loop = pw_thread_loop_new("lattice-toolkit-media", nullptr);
    if (loop == nullptr) {
      if (error != nullptr) *error = "unable to create PipeWire thread loop";
      return false;
    }
    context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
    if (context == nullptr) {
      if (error != nullptr) *error = "unable to create PipeWire context";
      return false;
    }
    core = pw_context_connect(context, nullptr, 0);
    if (core == nullptr) {
      if (error != nullptr) *error = "unable to connect to PipeWire";
      return false;
    }
    pw_core_add_listener(core, &core_listener, &core_events, this);
    registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
    if (registry == nullptr) {
      if (error != nullptr) *error = "unable to enumerate PipeWire sources";
      return false;
    }
    pw_registry_add_listener(registry, &registry_listener, &registry_events,
                             this);
    if (pw_thread_loop_start(loop) < 0) {
      if (error != nullptr) *error = "unable to start PipeWire thread loop";
      return false;
    }
    loop_started = true;
    pw_thread_loop_lock(loop);
    const int sequence = pw_core_sync(core, PW_ID_CORE, 0);
    if (sequence < 0) {
      pw_thread_loop_unlock(loop);
      if (error != nullptr) *error = "unable to enumerate PipeWire nodes";
      return false;
    }
    sync_sequence = static_cast<uint32_t>(sequence);
    while (sync_sequence != completed_sequence)
      pw_thread_loop_wait(loop);
    std::sort(sources.begin(), sources.end(),
              [](const AudioSource& a, const AudioSource& b) {
                if (a.sink_monitor != b.sink_monitor)
                  return a.sink_monitor;
                return a.label < b.label;
              });
    discovery_complete = true;
    pw_thread_loop_unlock(loop);
    return true;
  }

  bool connect_source(std::size_t index) {
    if (index >= sources.size() || loop == nullptr || core == nullptr)
      return false;
    pw_thread_loop_lock(loop);
    const bool connected = connect_source_locked(index);
    pw_thread_loop_unlock(loop);
    return connected;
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

  bool start(BarsChangedFn changed, void* user_data, std::string* error) {
    callback = changed;
    callback_data = user_data;
    pw_init(nullptr, nullptr);
    if (!spectrum_processor.initialize(error)) return false;
    if (!discover(error)) return false;
    if (sources.empty()) return true;
    source_thread = std::jthread([this](std::stop_token token) {
      std::unique_lock lock(source_request_mutex);
      while (!token.stop_requested()) {
        source_request_wake.wait(lock, token,
                                 [this] { return pending_source.has_value(); });
        if (token.stop_requested()) break;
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
      while (!token.stop_requested()) {
        const auto current = spectrum_processor.snapshot();
        bool changed = false;
        for (size_t index = 0; index < current.size(); ++index) {
          changed = changed || std::abs(current[index] - previous[index]) > 0.002;
        }
        const auto now = std::chrono::steady_clock::now();
        if (callback != nullptr && (changed ||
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
    if (loop != nullptr) {
      if (loop_started) pw_thread_loop_stop(loop);
      if (stream != nullptr) {
        spa_hook_remove(&stream_listener);
        pw_stream_destroy(stream);
        stream = nullptr;
      }
      if (registry != nullptr) {
        spa_hook_remove(&registry_listener);
        pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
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
    callback = nullptr;
    callback_data = nullptr;
  }
};

AudioSourceMonitor::AudioSourceMonitor() : impl_(std::make_unique<Impl>()) {}
AudioSourceMonitor::~AudioSourceMonitor() { stop(); }

bool AudioSourceMonitor::start(lattice_toolkit_application* application,
                               BarsChangedFn callback, void* user_data,
                               std::string* error) {
  return impl_ != nullptr && application != nullptr &&
      impl_->start(callback, user_data, error);
}

void AudioSourceMonitor::stop() {
  if (impl_ != nullptr) impl_->stop();
}

const std::vector<AudioSource>& AudioSourceMonitor::sources() const noexcept {
  static const std::vector<AudioSource> empty;
  return impl_ == nullptr ? empty : impl_->sources;
}

bool AudioSourceMonitor::select_source(std::size_t index) {
  return impl_ != nullptr && impl_->queue_source_change(index);
}

void AudioSourceMonitor::set_bar_count(uint32_t bar_count) noexcept {
  if (impl_ != nullptr) impl_->spectrum_processor.set_bar_count(bar_count);
}

}  // namespace showcase

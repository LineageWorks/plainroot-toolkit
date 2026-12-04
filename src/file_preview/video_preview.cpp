#include "video_preview.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <memory>
#include <random>
#include <unistd.h>

namespace plainroot::toolkit::file_preview {
namespace {
using Clock = std::chrono::steady_clock;

struct Input {
  int fd;
  int64_t size;
  int64_t offset = 0;
  int64_t remaining = 64 * 1024 * 1024;
  Clock::time_point deadline = Clock::now() + std::chrono::seconds(2);
};

int expired(void *data) {
  return Clock::now() >= static_cast<Input *>(data)->deadline;
}

int read_video(void *data, uint8_t *buffer, int bytes) {
  auto &input = *static_cast<Input *>(data);
  if (expired(data) || input.remaining <= 0) return AVERROR_EXIT;
  const auto length = std::min<int64_t>(input.remaining, bytes);
  ssize_t n;
  do n = pread(input.fd, buffer, length, input.offset); while (n < 0 && errno == EINTR);
  if (n <= 0) return n == 0 ? AVERROR_EOF : AVERROR(errno);
  input.offset += n;
  input.remaining -= n;
  return static_cast<int>(n);
}

int64_t seek_video(void *data, int64_t offset, int whence) {
  auto &input = *static_cast<Input *>(data);
  if (whence == AVSEEK_SIZE) return input.size;
  whence &= ~AVSEEK_FORCE;
  int64_t base = 0;
  if (whence == SEEK_CUR) base = input.offset;
  else if (whence == SEEK_END) base = input.size;
  else if (whence != SEEK_SET) return AVERROR(EINVAL);
  if (offset < -base || offset > input.size - base) return AVERROR(EINVAL);
  return input.offset = base + offset;
}

struct Format {
  AVIOContext *io = nullptr;
  AVFormatContext *context = nullptr;
  ~Format() {
    avformat_close_input(&context);
    if (io) av_freep(&io->buffer);
    avio_context_free(&io);
  }
};

bool convert_frame(const AVFrame &frame, ImagePreview &output) {
  if (frame.width <= 0 || frame.height <= 0 || frame.format < 0) return false;
  const double fit = std::min({1.0, 256.0 / frame.width, 192.0 / frame.height});
  const auto width = std::max(1, static_cast<int>(frame.width * fit));
  const auto height = std::max(1, static_cast<int>(frame.height * fit));
  std::unique_ptr<SwsContext, decltype(&sws_freeContext)> scale(sws_getContext(
      frame.width, frame.height, static_cast<AVPixelFormat>(frame.format),
      width, height, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr), sws_freeContext);
  if (!scale) return false;
  // Leave SIMD edge padding on each line, then copy only the visible pixels.
  const int stride = (width * 4 + 63) / 64 * 64 + 64;
  std::vector<uint8_t> pixels(static_cast<size_t>(stride) * height + 64);
  uint8_t *planes[] = {pixels.data(), nullptr, nullptr, nullptr};
  const int strides[] = {stride, 0, 0, 0};
  if (sws_scale(scale.get(), frame.data, frame.linesize, 0, frame.height, planes, strides) != height)
    return false;
  ImagePreview image{static_cast<uint32_t>(width), static_cast<uint32_t>(height), {}};
  image.rgba.resize(static_cast<size_t>(width) * height * 4);
  for (int y = 0; y < height; ++y)
    std::copy_n(pixels.data() + static_cast<size_t>(y) * stride, width * 4,
                image.rgba.data() + static_cast<size_t>(y) * width * 4);
  output = std::move(image);
  return true;
}
}  // namespace

bool load_video_frame(int fd, int64_t size, ImagePreview &output) {
  Input input{fd, size};
  Format format;
  constexpr int buffer_size = 32768;
  auto *buffer = static_cast<uint8_t *>(av_malloc(buffer_size));
  if (!buffer) return false;
  format.io = avio_alloc_context(buffer, buffer_size, 0, &input, read_video, nullptr, seek_video);
  if (!format.io) {
    av_free(buffer);
    return false;
  }
  format.context = avformat_alloc_context();
  if (!format.context) return false;
  format.context->pb = format.io;
  format.context->flags |= AVFMT_FLAG_CUSTOM_IO;
  format.context->interrupt_callback = {expired, &input};
  format.context->io_open = [](AVFormatContext *, AVIOContext **, const char *, int, AVDictionary **) {
    return AVERROR(EACCES);
  };
  format.context->max_streams = 32;
  format.context->probesize = 1024 * 1024;
  format.context->max_analyze_duration = AV_TIME_BASE;
  AVDictionary *options = nullptr;
  av_dict_set(&options, "format_whitelist", "mov,matroska,webm,avi,mpegts,mpeg,flv,ogg,asf", 0);
  const int opened = avformat_open_input(&format.context, nullptr, nullptr, &options);
  av_dict_free(&options);
  if (opened < 0) return false;
  std::vector<AVDictionary *> decode_options(format.context->nb_streams, nullptr);
  for (auto &stream_options : decode_options) {
    av_dict_set_int(&stream_options, "max_pixels", 4096LL * 2304, 0);
    av_dict_set_int(&stream_options, "threads", 1, 0);
  }
  const int discovered = avformat_find_stream_info(format.context, decode_options.data());
  for (auto &stream_options : decode_options) av_dict_free(&stream_options);
  if (discovered < 0) return false;

  const AVCodec *decoder = nullptr;
  const int index = av_find_best_stream(format.context, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
  if (index < 0) return false;
  auto *stream = format.context->streams[index];
  if (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) return false;
  const auto free_decoder = [](AVCodecContext *p) { avcodec_free_context(&p); };
  std::unique_ptr<AVCodecContext, decltype(free_decoder)> codec(avcodec_alloc_context3(decoder), free_decoder);
  if (!codec || avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0) return false;
  codec->thread_count = 1;
  codec->max_pixels = 4096LL * 2304;
  if (avcodec_open2(codec.get(), decoder, nullptr) < 0) return false;

  const int64_t start = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
  const int64_t duration = stream->duration > 0 ? stream->duration
      : format.context->duration > 0
          ? av_rescale_q(format.context->duration, AV_TIME_BASE_Q, stream->time_base) : 0;
  int64_t target = AV_NOPTS_VALUE;
  if (duration > 1 && start <= INT64_MAX - duration) {
    std::mt19937 generator(std::random_device{}());
    target = start + std::uniform_int_distribution<int64_t>(0, duration - 1)(generator);
    if (av_seek_frame(format.context, index, target, AVSEEK_FLAG_BACKWARD) < 0) {
      target = AV_NOPTS_VALUE;
      av_seek_frame(format.context, index, start, AVSEEK_FLAG_BACKWARD);
    }
  }

  const auto free_packet = [](AVPacket *p) { av_packet_free(&p); };
  const auto free_frame = [](AVFrame *p) { av_frame_free(&p); };
  std::unique_ptr<AVPacket, decltype(free_packet)> packet(av_packet_alloc(), free_packet);
  std::unique_ptr<AVFrame, decltype(free_frame)> frame(av_frame_alloc(), free_frame);
  std::unique_ptr<AVFrame, decltype(free_frame)> fallback(av_frame_alloc(), free_frame);
  if (!packet || !frame || !fallback) return false;
  for (int i = 0; i < 512 && !expired(&input); ++i) {
    const bool eof = av_read_frame(format.context, packet.get()) < 0;
    if (!eof && packet->stream_index != index) {
      av_packet_unref(packet.get());
      continue;
    }
    const int sent = avcodec_send_packet(codec.get(), eof ? nullptr : packet.get());
    av_packet_unref(packet.get());
    if (sent < 0) break;
    while (avcodec_receive_frame(codec.get(), frame.get()) == 0) {
      if (target == AV_NOPTS_VALUE || frame->best_effort_timestamp == AV_NOPTS_VALUE ||
          frame->best_effort_timestamp >= target)
        return convert_frame(*frame, output);
      av_frame_unref(fallback.get());
      av_frame_move_ref(fallback.get(), frame.get());
    }
    if (eof) break;
  }
  return fallback->data[0] && convert_frame(*fallback, output);
}
}  // namespace plainroot::toolkit::file_preview

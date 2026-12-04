#include "preview_data.hpp"
#include "video_preview.hpp"

#include <plainroot/core/stream.h>
#include <plainroot/image/image.h>
#include <gio/gio.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace plainroot::toolkit::file_preview {
namespace {
constexpr size_t text_limit = 16 * 1024;
constexpr size_t image_limit = 16 * 1024 * 1024;
constexpr size_t line_limit = 160;
struct Fd {
  int value;
  ~Fd() {
    if (value >= 0) close(value);
  }
};

bool is_raw_extension(const std::string& ext) {
  constexpr std::string_view extensions =
      " .3fr .arw .bay .cap .crw .cr2 .cr3 .crn .dcr .dng .erf .fff"
      " .gpr .iiq .k25 .kdc .mdc .mef .mos .mrw .nef .nrw .orf .pef"
      " .ptx .raf .raw .rwl .rw2 .sr2 .srf .srw .sti .x3f ";
  return !ext.empty() && extensions.find(" " + ext + " ") != extensions.npos;
}

std::string extension(const char* path) {
  std::string_view name(path);
  const auto slash = name.find_last_of('/');
  const auto dot = name.find_last_of('.');
  if (dot == name.npos || (slash != name.npos && dot < slash)) return {};
  std::string result(name.substr(dot));
  std::transform(result.begin(), result.end(), result.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return result;
}

bool read_at(int fd, size_t limit, std::vector<uint8_t>& out) {
  out.resize(limit);
  size_t done = 0;
  while (done < limit) {
    const ssize_t n = pread(fd, out.data() + done, limit - done,
                            static_cast<off_t>(done));
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) return false;
    if (n == 0) break;
    done += static_cast<size_t>(n);
  }
  out.resize(done);
  return true;
}

// Accept a partial final scalar only when the byte budget cut the file.
bool utf8_prefix(std::string_view text, bool cut, size_t& valid) {
  const char* end = nullptr;
  if (g_utf8_validate(text.data(), static_cast<gssize>(text.size()), &end)) {
    valid = text.size();
    return true;
  }
  valid = static_cast<size_t>(end - text.data());
  return cut && g_utf8_get_char_validated(end, text.size() - valid) ==
                    static_cast<gunichar>(-2);
}

bool has_binary_controls(std::string_view text) {
  for (unsigned char ch : text) {
    if ((ch < 0x20 && ch != '\n' && ch != '\r' && ch != '\t' &&
         ch != '\f') || ch == 0x7f)
      return true;
  }
  return false;
}

bool is_binary_signature(std::string_view text) {
  return text.starts_with("%PDF-") || text.starts_with("%!PS-") ||
         text.starts_with("PK\003\004") || text.starts_with("\177ELF");
}

bool image_candidate(std::string_view text, const std::string& ext) {
  if (ext == ".svg" || ext == ".tga" || is_raw_extension(ext)) return true;
  // XML declarations, whitespace and a UTF-8 BOM may precede an SVG root.
  if (text.find("<svg") != text.npos) return true;
  gboolean uncertain = FALSE;
  gchar* type = g_content_type_guess(nullptr,
      reinterpret_cast<const guchar*>(text.data()), text.size(), &uncertain);
  const bool candidate = type && g_str_has_prefix(type, "image/");
  g_free(type);
  return candidate;
}

bool extension_decode(int fd, size_t size, plainroot_image_format_v1 format,
                      plainroot_image** image) {
  std::vector<uint8_t> bytes;
  if (!read_at(fd, size, bytes) || bytes.size() != size) return false;
  plainroot_core_stream_reader* reader = nullptr;
  if (plainroot_core_stream_reader_open_memory_v1(bytes.data(), bytes.size(),
                                                  &reader) != PLAINROOT_CORE_STREAM_OK)
    return false;
  const auto status = plainroot_image_load_seekable_reader_v1(
      reader, format, image, nullptr, 0);
  plainroot_core_stream_reader_release_v1(reader);
  return status == PLAINROOT_IMAGE_RESULT_OK;
}

bool decode_image(int fd, size_t size, const std::string& ext,
                  ImagePreview& result) {
  if (size == 0 || size > image_limit) return false;
  plainroot_image* image = nullptr;
  // The descriptor remains pinned to the regular file checked by fstat, even
  // if the original pathname is replaced while decoding.
  const std::string path = "/proc/self/fd/" + std::to_string(fd);
  const plainroot_image_decode_options_v1 options{sizeof(options), 256, 192};
  bool ok = plainroot_image_load_file_with_options_v1(
      path.c_str(), &options, &image, nullptr, 0) == PLAINROOT_IMAGE_RESULT_OK;
  if (!ok) {
    plainroot_image_format_v1 format{};
    if (ext == ".svg") format = PLAINROOT_IMAGE_FORMAT_SVG;
    else if (ext == ".tga") format = PLAINROOT_IMAGE_FORMAT_TGA;
    else if (is_raw_extension(ext)) format = PLAINROOT_IMAGE_FORMAT_CAMERA_RAW;
    if (format != 0) ok = extension_decode(fd, size, format, &image);
  }
  if (!ok || image == nullptr) return false;
  plainroot_image_data_v1 data{};
  data.struct_size = sizeof(data);
  ok = plainroot_image_get_data_v1(image, &data) == PLAINROOT_IMAGE_RESULT_OK &&
       data.row_stride == static_cast<size_t>(data.width) * 4 &&
       make_image_preview(data.width, data.height, {data.rgba, data.byte_count},
                          256, 192, &result);
  plainroot_image_destroy(image);
  return ok;
}
}  // namespace

PreviewData load_preview(const char* path) {
  PreviewData result;
  if (!path || !*path) return result;
  Fd fd{open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK)};
  struct stat st{};
  if (fd.value < 0 || fstat(fd.value, &st) != 0 || !S_ISREG(st.st_mode) ||
      st.st_size < 0)
    return result;
  const auto size = static_cast<uint64_t>(st.st_size);
  const auto ext = extension(path);
  std::vector<uint8_t> bytes;
  if (!read_at(fd.value, static_cast<size_t>(std::min<uint64_t>(size, text_limit)),
               bytes))
    return result;
  const std::string_view sample(bytes.empty() ? "" : reinterpret_cast<const char*>(bytes.data()),
                                bytes.size());
  if (!is_binary_signature(sample) && image_candidate(sample, ext) &&
      decode_image(fd.value,
                   static_cast<size_t>(std::min<uint64_t>(size, image_limit + 1)),
                   sample.find("<svg") != sample.npos ? ".svg" : ext,
                   result.image)) {
    result.kind = Kind::image;
    return result;
  }
  g_autofree char *content_type = g_content_type_guess(path,
      reinterpret_cast<const guchar*>(sample.data()), sample.size(), nullptr);
  const bool video = content_type && g_str_has_prefix(content_type, "video/");
  if (video && load_video_frame(fd.value, st.st_size, result.image)) {
    result.kind = Kind::image;
    return result;
  }
  std::string_view text = sample;
  if (text.size() >= 3 && text.substr(0, 3) == "\xef\xbb\xbf")
    text.remove_prefix(3);
  size_t valid = 0;
  result.truncated = size > bytes.size();
  if (video || is_binary_signature(text) || has_binary_controls(text) ||
      !utf8_prefix(text, result.truncated, valid)) {
    result.kind = Kind::binary;
    result.truncated = false;
    gboolean uncertain = FALSE;
    gchar* type = g_content_type_guess(path, bytes.data(), bytes.size(),
                                       &uncertain);
    if (!type || uncertain || g_content_type_is_a(type, "text/plain") ||
        g_str_has_prefix(type, "image/")) {
      g_free(type);
      type = g_strdup("application/octet-stream");
    }
    gchar* description = g_content_type_get_description(type);
    if (description) result.type_description = description;
    g_free(description);
    g_free(type);
    return result;
  }
  text = text.substr(0, valid);
  size_t lines = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n' && ++lines == line_limit && i + 1 < text.size()) {
      text = text.substr(0, i + 1);
      result.truncated = true;
      break;
    }
  }
  result.text.assign(text);
  result.language = plainroot_source_detect_language_v1(
      path, std::strlen(path), result.text.data(), result.text.size());
  if (result.language == PLAINROOT_SOURCE_MARKDOWN)
    result.kind = Kind::markdown;
  else if (result.language == PLAINROOT_SOURCE_TEXT)
    result.kind = Kind::text;
  else
    result.kind = Kind::code;
  return result;
}
}  // namespace plainroot::toolkit::file_preview

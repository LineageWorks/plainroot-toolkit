#include <plainroot/toolkit/toolkit.h>

#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct plainroot_toolkit_font_set {
  struct Face {
    std::vector<std::uint8_t> bytes;
    std::uint32_t face_index = 0;
    std::string family;
    std::string style;
  };
  std::vector<Face> faces;
};

namespace {

constexpr std::size_t kMaximumFaces = 16;
constexpr std::uintmax_t kMaximumFaceBytes = 32U * 1024U * 1024U;
constexpr std::uintmax_t kMaximumTotalBytes = 96U * 1024U * 1024U;

bool supported_font_file(const char* path) {
  if (path == nullptr) return false;
  const std::string_view value(path);
  const auto dot = value.find_last_of('.');
  if (dot == std::string_view::npos) return false;
  std::string extension(value.substr(dot));
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char character) {
                   return static_cast<char>(std::tolower(character));
                 });
  return extension == ".ttf" || extension == ".ttc" ||
         extension == ".otf" || extension == ".otc";
}

using Pattern = std::unique_ptr<FcPattern, decltype(&FcPatternDestroy)>;
using FontSet = std::unique_ptr<FcFontSet, decltype(&FcFontSetDestroy)>;

bool load_font_file(const char* path,
                    std::vector<std::uint8_t>* bytes) {
  if (!supported_font_file(path) || bytes == nullptr) return false;
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  if (!input) return false;
  const auto end = input.tellg();
  if (end <= 0 || static_cast<std::uintmax_t>(end) > kMaximumFaceBytes ||
      static_cast<std::uintmax_t>(end) >
          static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()))
    return false;
  try {
    bytes->resize(static_cast<std::size_t>(end));
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(bytes->data()),
               static_cast<std::streamsize>(bytes->size()));
    return input.good() ||
           (input.eof() &&
            static_cast<std::size_t>(input.gcount()) == bytes->size());
  } catch (...) {
    return false;
  }
}

std::string pattern_string(FcPattern* pattern, const char* object) {
  FcChar8* value = nullptr;
  if (FcPatternGetString(pattern, object, 0, &value) != FcResultMatch ||
      value == nullptr)
    return {};
  return reinterpret_cast<const char*>(value);
}

}  // namespace

extern "C" {

plainroot_toolkit_font_set* plainroot_toolkit_font_set_create_v1(
    const plainroot_toolkit_font_resolver_options_v1* options) {
  if (options == nullptr || options->struct_size != sizeof(*options))
    return nullptr;
  const char* family = options->family_utf8;
  if (family == nullptr || *family == '\0') family = "sans-serif";
  if (options->language != nullptr && *options->language != '\0' &&
      std::char_traits<char>::length(options->language) > 255)
    return nullptr;

  try {
    Pattern pattern(FcPatternCreate(), FcPatternDestroy);
    if (!pattern || FcPatternAddString(
            pattern.get(), FC_FAMILY,
            reinterpret_cast<const FcChar8*>(family)) != FcTrue)
      return nullptr;
    if (options->language != nullptr && *options->language != '\0' &&
        FcPatternAddString(
            pattern.get(), FC_LANG,
            reinterpret_cast<const FcChar8*>(options->language)) != FcTrue)
      return nullptr;
    if (FcConfigSubstitute(nullptr, pattern.get(), FcMatchPattern) != FcTrue)
      return nullptr;
    FcDefaultSubstitute(pattern.get());
    FcResult result = FcResultNoMatch;
    FontSet sorted(FcFontSort(nullptr, pattern.get(), FcTrue, nullptr, &result),
                   FcFontSetDestroy);
    if (!sorted || result != FcResultMatch) return nullptr;

    auto resolved = std::make_unique<plainroot_toolkit_font_set>();
    std::vector<std::pair<std::string, int>> seen;
    std::uintmax_t total_bytes = 0;
    if (options->font_file_utf8 != nullptr &&
        *options->font_file_utf8 != '\0') {
      std::vector<std::uint8_t> bytes;
      if (!load_font_file(options->font_file_utf8, &bytes)) return nullptr;
      plainroot_toolkit_font_set::Face face;
      face.bytes = std::move(bytes);
      face.family = "Custom";
      face.style = "";
      total_bytes = face.bytes.size();
      seen.emplace_back(options->font_file_utf8, 0);
      resolved->faces.push_back(std::move(face));
    }
    for (int index = 0; index < sorted->nfont &&
                        resolved->faces.size() < kMaximumFaces; ++index) {
      FcPattern* candidate = sorted->fonts[index];
      FcChar8* file = nullptr;
      int font_index = 0;
      if (FcPatternGetString(candidate, FC_FILE, 0, &file) != FcResultMatch ||
          file == nullptr || FcPatternGetInteger(candidate, FC_INDEX, 0,
                                                 &font_index) != FcResultMatch)
        continue;
      const std::string path(reinterpret_cast<const char*>(file));
      const int collection_index = font_index & 0xffff;
      const auto identity = std::make_pair(path, collection_index);
      if (std::find(seen.begin(), seen.end(), identity) != seen.end()) continue;
      std::vector<std::uint8_t> bytes;
      if (!load_font_file(path.c_str(), &bytes) ||
          total_bytes + bytes.size() > kMaximumTotalBytes)
        continue;
      plainroot_toolkit_font_set::Face face;
      face.bytes = std::move(bytes);
      face.face_index = static_cast<std::uint32_t>(collection_index);
      face.family = pattern_string(candidate, FC_FAMILY);
      face.style = pattern_string(candidate, FC_STYLE);
      if (face.family.empty()) face.family = family;
      total_bytes += face.bytes.size();
      seen.push_back(identity);
      resolved->faces.push_back(std::move(face));
    }
    if (resolved->faces.empty()) return nullptr;
    return resolved.release();
  } catch (...) {
    return nullptr;
  }
}

void plainroot_toolkit_font_set_destroy(
    plainroot_toolkit_font_set* font_set) {
  delete font_set;
}

size_t plainroot_toolkit_font_set_face_count(
    const plainroot_toolkit_font_set* font_set) {
  return font_set != nullptr ? font_set->faces.size() : 0;
}

int plainroot_toolkit_font_set_face_v1(
    const plainroot_toolkit_font_set* font_set, size_t index,
    plainroot_toolkit_font_face_info_v1* face) {
  if (font_set == nullptr || face == nullptr ||
      face->struct_size != sizeof(*face) || index >= font_set->faces.size())
    return 0;
  const auto& source = font_set->faces[index];
  *face = {sizeof(*face), source.bytes.data(), source.bytes.size(),
           source.face_index, source.family.c_str(), source.style.c_str()};
  return 1;
}

plainroot_ui_context* plainroot_toolkit_ui_context_create_with_fonts_v1(
    const plainroot_toolkit_font_set* font_set,
    const plainroot_ui_context_options_v5* options) {
  if (font_set == nullptr || options == nullptr ||
      font_set->faces.empty() || font_set->faces.size() > kMaximumFaces)
    return nullptr;
  try {
    std::vector<plainroot_ui_font_face_v1> faces;
    faces.reserve(font_set->faces.size());
    for (const auto& face : font_set->faces) {
      plainroot_ui_font_face_v1 item{};
      item.struct_size = sizeof(item);
      item.font_data = face.bytes.data();
      item.font_data_size = face.bytes.size();
      item.face_index = face.face_index;
      faces.push_back(item);
    }
    plainroot_ui_context_options_v6 extended{};
    extended.struct_size = sizeof(extended);
    extended.base = *options;
    extended.font_faces = faces.data();
    extended.font_face_count = faces.size();
    return plainroot_ui_context_create_v6(&extended);
  } catch (...) {
    return nullptr;
  }
}

}  // extern "C"

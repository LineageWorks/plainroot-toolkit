#include <plainroot/toolkit/toolkit.h>
#include <plainroot/core/filesystem.hpp>
#include <plainroot/ui/content.h>

#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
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
  std::array<std::vector<Face>, 3> emphasis_faces;
};

namespace {

constexpr std::size_t kMaximumGeneralFaces = 16;
constexpr std::size_t kMaximumFaces = kMaximumGeneralFaces + 1;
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
  try {
    plainroot::core::filesystem::Buffer buffer;
    const auto result = plainroot::core::filesystem::read_bytes(
        path, buffer,
        plainroot::core::filesystem::ReadOptions{
            static_cast<uint64_t>(kMaximumFaceBytes)});
    if (result != PLAINROOT_CORE_FS_OK) return false;
    const auto contents = buffer.bytes();
    if (contents.empty()) return false;
    const auto* begin =
        reinterpret_cast<const std::uint8_t*>(contents.data());
    bytes->assign(begin, begin + contents.size());
    return true;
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

FcPattern* emoji_fallback(const FcFontSet& sorted) {
  constexpr FcChar32 paperclip = 0x1f4ce;
  constexpr FcChar32 grinning_face = 0x1f600;
  for (int index = 0; index < sorted.nfont; ++index) {
    FcPattern* candidate = sorted.fonts[index];
    FcCharSet* coverage = nullptr;
    if (FcPatternGetCharSet(candidate, FC_CHARSET, 0, &coverage) == FcResultMatch &&
        coverage != nullptr && FcCharSetHasChar(coverage, paperclip) &&
        FcCharSetHasChar(coverage, grinning_face))
      return candidate;
  }
  return nullptr;
}

constexpr std::array<uint32_t, 3> emphasis_styles{
    PLAINROOT_UI_RICH_TEXT_BOLD, PLAINROOT_UI_RICH_TEXT_ITALIC,
    PLAINROOT_UI_RICH_TEXT_BOLD | PLAINROOT_UI_RICH_TEXT_ITALIC};

std::unique_ptr<plainroot_toolkit_font_set> resolve_fonts(
    const plainroot_toolkit_font_resolver_options_v1* options, uint32_t style) {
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
    // Match the spacing of the default UI family across fallback scripts.
    if (std::string_view(family) == "sans-serif" &&
        FcPatternAddInteger(pattern.get(), FC_SPACING, FC_PROPORTIONAL) != FcTrue)
      return nullptr;
    if (options->language != nullptr && *options->language != '\0' &&
        FcPatternAddString(
            pattern.get(), FC_LANG,
            reinterpret_cast<const FcChar8*>(options->language)) != FcTrue)
      return nullptr;
    if ((style & PLAINROOT_UI_RICH_TEXT_BOLD) != 0 &&
        FcPatternAddInteger(pattern.get(), FC_WEIGHT, FC_WEIGHT_BOLD) != FcTrue)
      return nullptr;
    if ((style & PLAINROOT_UI_RICH_TEXT_ITALIC) != 0 &&
        FcPatternAddInteger(pattern.get(), FC_SLANT, FC_SLANT_ITALIC) != FcTrue)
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
    if (style == 0 && options->font_file_utf8 != nullptr &&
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
    const auto add_candidate = [&](FcPattern* candidate) {
      FcChar8* file = nullptr;
      int font_index = 0;
      if (FcPatternGetString(candidate, FC_FILE, 0, &file) != FcResultMatch ||
          file == nullptr || FcPatternGetInteger(candidate, FC_INDEX, 0,
                                                 &font_index) != FcResultMatch)
        return;
      const std::string path(reinterpret_cast<const char*>(file));
      const int collection_index = font_index & 0xffff;
      const auto identity = std::make_pair(path, collection_index);
      if (std::find(seen.begin(), seen.end(), identity) != seen.end()) return;
      std::vector<std::uint8_t> bytes;
      if (!load_font_file(path.c_str(), &bytes) ||
          total_bytes + bytes.size() > kMaximumTotalBytes)
        return;
      plainroot_toolkit_font_set::Face face;
      face.bytes = std::move(bytes);
      face.face_index = static_cast<std::uint32_t>(collection_index);
      face.family = pattern_string(candidate, FC_FAMILY);
      face.style = pattern_string(candidate, FC_STYLE);
      if (face.family.empty()) face.family = family;
      total_bytes += face.bytes.size();
      seen.push_back(identity);
      resolved->faces.push_back(std::move(face));
    };
    for (int index = 0; index < sorted->nfont &&
                        resolved->faces.size() < kMaximumGeneralFaces; ++index)
      add_candidate(sorted->fonts[index]);

    // Retain an emoji-capable face when it ranks below the bounded fallback
    // list. Leave the primary face and the earlier script priorities intact.
    if (auto* emoji = emoji_fallback(*sorted))
      add_candidate(emoji);
    if (resolved->faces.empty()) return nullptr;
    return resolved;
  } catch (...) {
    return nullptr;
  }
}

std::vector<plainroot_ui_font_face_v1> ui_faces(
    const std::vector<plainroot_toolkit_font_set::Face>& faces) {
  std::vector<plainroot_ui_font_face_v1> result;
  result.reserve(faces.size());
  for (const auto& face : faces)
    result.push_back({sizeof(plainroot_ui_font_face_v1), face.bytes.data(),
                      face.bytes.size(), face.face_index, nullptr, 0});
  return result;
}

}  // namespace

extern "C" {

plainroot_toolkit_font_set* plainroot_toolkit_font_set_create_v1(
    const plainroot_toolkit_font_resolver_options_v1* options) {
  return resolve_fonts(options, 0).release();
}

plainroot_toolkit_font_set* plainroot_toolkit_font_set_create_with_emphasis_v1(
    const plainroot_toolkit_font_resolver_options_v1* options) {
  auto fonts = resolve_fonts(options, 0);
  if (!fonts) return nullptr;
  for (size_t index = 0; index < emphasis_styles.size(); ++index)
    if (auto emphasis = resolve_fonts(options, emphasis_styles[index]))
      fonts->emphasis_faces[index] = std::move(emphasis->faces);
  return fonts.release();
}

plainroot_toolkit_font_set* plainroot_toolkit_font_set_create_for_emphasis_v1(
    const plainroot_toolkit_font_resolver_options_v1* options, uint32_t style) {
  if (std::ranges::find(emphasis_styles, style) == emphasis_styles.end()) return nullptr;
  return resolve_fonts(options, style).release();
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
    const auto faces = ui_faces(font_set->faces);
    plainroot_ui_context_options_v6 extended{};
    extended.struct_size = sizeof(extended);
    extended.base = *options;
    extended.font_faces = faces.data();
    extended.font_face_count = faces.size();
    std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
        context(plainroot_ui_context_create_v6(&extended), plainroot_ui_context_destroy);
    if (!context) return nullptr;
    for (size_t index = 0; index < emphasis_styles.size(); ++index) {
      const auto& emphasis = font_set->emphasis_faces[index];
      if (emphasis.empty()) continue;
      const auto styled = ui_faces(emphasis);
      (void)plainroot_ui_context_set_rich_text_faces_v1(
          context.get(), emphasis_styles[index], styled.data(), styled.size());
    }
    return context.release();
  } catch (...) {
    return nullptr;
  }
}

plainroot_toolkit_result_v1 plainroot_toolkit_ui_context_load_emphasis_v1(
    plainroot_ui_context* context,
    const plainroot_toolkit_font_resolver_options_v1* options, uint32_t style) {
  if (context == nullptr || options == nullptr || options->struct_size != sizeof(*options) ||
      std::ranges::find(emphasis_styles, style) == emphasis_styles.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    const auto fonts = resolve_fonts(options, style);
    if (!fonts) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    const auto faces = ui_faces(fonts->faces);
    return plainroot_ui_context_set_rich_text_faces_v1(context, style, faces.data(), faces.size()) ==
            PLAINROOT_UI_RESULT_OK ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

}  // extern "C"

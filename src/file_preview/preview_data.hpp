#pragma once

#include "image_preview.hpp"
#include <plainroot/source/source.h>
#include <string>

namespace plainroot::toolkit::file_preview {
enum class Kind { image, text, code, markdown, binary, unavailable };
struct PreviewData {
  Kind kind = Kind::unavailable;
  ImagePreview image;
  std::string text;
  std::string type_description;
  plainroot_source_language_v1 language = PLAINROOT_SOURCE_TEXT;
  bool truncated = false;
};
PreviewData load_preview(const char* native_path);
}  // namespace plainroot::toolkit::file_preview

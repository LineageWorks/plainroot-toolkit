#pragma once
#include "image_preview.hpp"
namespace plainroot::toolkit::file_preview {
ImagePreview thumbnail(const char *path);
ImagePreview mime_icon(const char *content_type, int size);
}

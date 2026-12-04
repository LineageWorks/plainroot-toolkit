#pragma once

#include "image_preview.hpp"
#include <cstdint>

namespace plainroot::toolkit::file_preview {
bool load_video_frame(int fd, int64_t size, ImagePreview &output);
}

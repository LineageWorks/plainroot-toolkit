#pragma once

#include <plainroot/render/render.h>

namespace plainroot::toolkit {

bool append_window_clear_color(plainroot_render_command_list_v2 *commands,
                               const float color[4]);

}  // namespace plainroot::toolkit

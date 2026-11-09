#include "window_clear_color.hpp"

#include <algorithm>

namespace plainroot::toolkit {

bool append_window_clear_color(plainroot_render_command_list_v2 *commands,
                               const float color[4]) {
  if (commands == nullptr || color == nullptr) return false;

  plainroot_render_command_v2 command{};
  command.struct_size = sizeof(command);
  command.base.struct_size = sizeof(command.base);
  command.base.type = PLAINROOT_RENDER_COMMAND_CLEAR_COLOR;
  std::copy_n(color, 4, command.base.color);
  return plainroot_render_command_list_v2_emit(commands, &command) != 0;
}

}  // namespace plainroot::toolkit

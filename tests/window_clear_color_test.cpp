#include "window_clear_color.hpp"

#include <array>
#include <cmath>
#include <cstdio>

namespace {

bool require(bool condition, const char *message) {
  if (condition) return true;
  std::fprintf(stderr, "FAIL: %s\n", message);
  return false;
}

bool matches_color(const plainroot_render_command_v2 &command,
                   const std::array<float, 4> &color) {
  for (size_t index = 0; index < color.size(); ++index)
    if (std::abs(command.base.color[index] - color[index]) > 0.0001F)
      return false;
  return true;
}

bool check_color(const std::array<float, 4> &color,
                 const char *description) {
  auto *commands = plainroot_render_command_list_v2_create();
  if (!require(commands != nullptr, "allocates a render command list"))
    return false;

  const bool emitted = plainroot::toolkit::append_window_clear_color(
      commands, color.data());
  plainroot_render_command_v2 command{};
  command.struct_size = sizeof(command);
  command.base.struct_size = sizeof(command.base);
  const bool read = plainroot_render_command_list_v2_count(commands) == 1 &&
      plainroot_render_command_list_v2_get(commands, 0, &command) != 0;
  const bool valid = emitted && read &&
      command.base.type == PLAINROOT_RENDER_COMMAND_CLEAR_COLOR &&
      matches_color(command, color);
  plainroot_render_command_list_v2_destroy(commands);
  return require(valid, description);
}

}  // namespace

int main() {
  if (!require(!plainroot::toolkit::append_window_clear_color(nullptr,
                                                               nullptr),
               "rejects a missing command list and color") ||
      !check_color({0.97F, 0.95F, 0.87F, 1.0F},
                   "emits the active light surface as the frame clear color") ||
      !check_color({0.09F, 0.09F, 0.06F, 1.0F},
                   "emits the active dark surface as the frame clear color"))
    return 1;

  std::puts("Toolkit themed window clear color tests passed");
  return 0;
}

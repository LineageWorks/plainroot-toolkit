#include "internal.hpp"

namespace plainroot::toolkit {

// These unit tests compile application_tasks.cpp directly and exercise
// posted-task delivery. Renderer completions belong to the Wayland/Vulkan
// event loop and are outside their scope.
plainroot_toolkit_result_v1 dispatch_renderer_completions(
    plainroot_toolkit_application *, char *, size_t) noexcept {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace plainroot::toolkit

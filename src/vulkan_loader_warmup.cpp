#include "internal.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <mutex>
#include <vector>

namespace plainroot::toolkit {
namespace {

std::mutex warmup_mutex;
std::shared_future<void> warmup;

bool render_profile_enabled() {
  const char *value = std::getenv("PLAINROOT_PROFILE_RENDER");
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

uint64_t steady_nanoseconds() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

void enumerate_instance_extensions() {
  const bool profile = render_profile_enabled();
  const auto started = std::chrono::steady_clock::now();
  uint32_t count = 0;
  VkResult result =
      vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
  if (result == VK_SUCCESS && count != 0) {
    std::vector<VkExtensionProperties> extensions(count);
    result = vkEnumerateInstanceExtensionProperties(nullptr, &count,
                                                    extensions.data());
  }
  if (!profile)
    return;
  const double elapsed = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - started)
                             .count();
  std::fprintf(stderr,
               "plainroot-toolkit-frame event=vulkan-loader-warmup "
               "steady_ns=%llu elapsed_ms=%.3f extensions=%u success=%u\n",
               static_cast<unsigned long long>(steady_nanoseconds()), elapsed,
               count, result == VK_SUCCESS ? 1U : 0U);
}

} // namespace

void start_vulkan_loader_warmup() noexcept {
  std::lock_guard lock(warmup_mutex);
  if (warmup.valid())
    return;
  try {
    warmup =
        std::async(std::launch::async, enumerate_instance_extensions).share();
  } catch (...) {
    // Renderer initialization remains the synchronous fallback if a worker
    // cannot be started.
  }
}

void wait_vulkan_loader_warmup() noexcept {
  std::shared_future<void> pending;
  {
    std::lock_guard lock(warmup_mutex);
    pending = warmup;
  }
  if (pending.valid())
    pending.wait();
}

} // namespace plainroot::toolkit

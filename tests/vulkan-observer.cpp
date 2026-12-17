#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>

namespace {

constexpr std::size_t observation_limit = 4096;
constexpr std::size_t swapchain_limit = 64;

struct WorkerScope {
  bool active{};
  char run[65]{};
  std::uint64_t target{};
  std::uint64_t generation{};
  std::uint64_t job{};
  std::uint64_t worker_sequence{};
  std::uint64_t command_revision{};
  std::uint64_t refresh{};
  std::uint64_t presentation_sequence{};
  std::uintptr_t swapchain{};
  std::uint64_t swapchain_epoch{};
  std::uint32_t image{};
  std::uintptr_t acquire_semaphore{};
};

struct Observation {
  const char *kind{};
  std::uint64_t before{};
  std::uint64_t after{};
  std::uintptr_t queue{};
  std::uintptr_t fence{};
  std::uintptr_t acquire_semaphore{};
  std::uintptr_t wait_semaphore{};
  std::uintptr_t signal_semaphore{};
  std::uintptr_t swapchain{};
  std::uint64_t swapchain_epoch{};
  std::uint32_t image{};
  std::uint32_t count{};
  int result{};
  int thread{};
  std::uint64_t target{};
  std::uint64_t generation{};
  std::uint64_t job{};
  std::uint64_t worker_sequence{};
  std::uint64_t command_revision{};
  std::uint64_t refresh{};
  std::uint64_t presentation_sequence{};
  char run[65]{};
};

struct SwapchainEntry {
  std::atomic<std::uintptr_t> handle{};
  std::atomic<std::uint64_t> epoch{};
};

constinit std::array<Observation, observation_limit> observations{};
constinit std::atomic_size_t used{};
constinit std::array<SwapchainEntry, swapchain_limit> swapchains{};
constinit std::atomic_uint64_t next_swapchain_epoch{1};
constinit std::atomic_bool overflow{};
thread_local WorkerScope worker_scope{};

int trace_descriptor() {
  static const int descriptor = [] {
    const char *value = std::getenv("PLAINROOT_A01_TRACE_FD");
    if (value == nullptr || value[0] == '\0') return -1;
    char *end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    return end != value && *end == '\0' && parsed >= 3 && parsed <= 1024
               ? static_cast<int>(parsed)
               : -1;
  }();
  return descriptor;
}

void write_trace(const char *line, std::size_t size) {
  const int descriptor = trace_descriptor();
  if (descriptor < 0 || line == nullptr || size == 0) return;
  const auto written = ::write(descriptor, line, size);
  if (written != static_cast<ssize_t>(size))
    overflow.store(true, std::memory_order_relaxed);
}

std::uint64_t monotonic_ns() {
  timespec stamp{};
  if (clock_gettime(CLOCK_MONOTONIC, &stamp) != 0) std::abort();
  return std::uint64_t(stamp.tv_sec) * 1'000'000'000 + stamp.tv_nsec;
}

template <typename Proc>
Proc next(const char *name) {
  const auto function = reinterpret_cast<Proc>(dlsym(RTLD_NEXT, name));
  if (!function) std::abort();
  return function;
}

template <typename Handle>
std::uintptr_t id(Handle handle) {
  return reinterpret_cast<std::uintptr_t>(handle);
}

std::uint64_t register_swapchain(VkSwapchainKHR handle) {
  const auto epoch = next_swapchain_epoch.fetch_add(1, std::memory_order_relaxed);
  if (epoch == 0 || epoch > swapchains.size()) {
    overflow.store(true, std::memory_order_relaxed);
    return 0;
  }
  auto &entry = swapchains[static_cast<std::size_t>(epoch - 1)];
  entry.epoch.store(epoch, std::memory_order_relaxed);
  entry.handle.store(id(handle), std::memory_order_release);
  return epoch;
}

void retire_swapchain(VkSwapchainKHR handle) {
  const auto value = id(handle);
  for (auto &entry : swapchains) {
    if (entry.handle.load(std::memory_order_acquire) != value) continue;
    entry.handle.store(0, std::memory_order_release);
  }
}

std::uint64_t swapchain_epoch(VkSwapchainKHR handle) {
  const auto value = id(handle);
  std::uint64_t latest_epoch = 0;
  for (auto &entry : swapchains) {
    const auto epoch = entry.epoch.load(std::memory_order_relaxed);
    if (epoch > latest_epoch &&
        entry.handle.load(std::memory_order_acquire) == value)
      latest_epoch = epoch;
  }
  return latest_epoch;
}

void observe(const char *kind, std::uint64_t before, VkResult result,
             VkQueue queue = {}, VkFence fence = {},
             VkSemaphore acquire_semaphore = {},
             VkSemaphore wait_semaphore = {}, VkSemaphore signal_semaphore = {},
             VkSwapchainKHR swapchain = {}, std::uint64_t epoch = 0,
             std::uint32_t image = 0, std::uint32_t count = 1) {
  const auto after = monotonic_ns();
  const auto index = used.fetch_add(1, std::memory_order_relaxed);
  const int thread = gettid();
  if (index < observations.size()) {
    auto &entry = observations[index];
    entry.kind = kind;
    entry.before = before;
    entry.after = after;
    entry.queue = id(queue);
    entry.fence = id(fence);
    entry.acquire_semaphore = id(acquire_semaphore);
    entry.wait_semaphore = id(wait_semaphore);
    entry.signal_semaphore = id(signal_semaphore);
    entry.swapchain = id(swapchain);
    entry.swapchain_epoch = epoch;
    entry.image = image;
    entry.count = count;
    entry.result = result;
    entry.thread = thread;
    if (worker_scope.active) {
      entry.target = worker_scope.target;
      entry.generation = worker_scope.generation;
      entry.job = worker_scope.job;
      entry.worker_sequence = worker_scope.worker_sequence;
      entry.command_revision = worker_scope.command_revision;
      entry.refresh = worker_scope.refresh;
      entry.presentation_sequence = worker_scope.presentation_sequence;
      std::memcpy(entry.run, worker_scope.run, sizeof(entry.run));
    }
  } else {
    overflow.store(true, std::memory_order_relaxed);
  }

  if (!worker_scope.active ||
      (std::strcmp(kind, "acquire") != 0 &&
       std::strcmp(kind, "submit") != 0 &&
       std::strcmp(kind, "present") != 0))
    return;
  std::array<char, 1024> line{};
  const auto scope_swapchain =
      std::strcmp(kind, "submit") == 0 ? worker_scope.swapchain
                                        : id(swapchain);
  const auto scope_epoch =
      std::strcmp(kind, "submit") == 0 ? worker_scope.swapchain_epoch : epoch;
  const auto scope_image =
      std::strcmp(kind, "submit") == 0 ? worker_scope.image : image;
  const auto count_written = std::snprintf(
      line.data(), line.size(),
      "{\"kind\":\"vulkan\",\"run\":\"%s\",\"target\":%llu,"
      "\"generation\":%llu,\"job\":%llu,\"worker_sequence\":%llu,"
      "\"command_revision\":%llu,\"refresh\":%llu,"
      "\"presentation_sequence\":%llu,\"phase\":\"%s\","
      "\"swapchain_epoch\":%llu,\"swapchain_handle\":%llu,"
      "\"image\":%u,\"queue\":%llu,\"acquire_semaphore\":%llu,"
      "\"wait_semaphore\":%llu,\"signal_semaphore\":%llu,"
      "\"result\":%d,\"thread\":%d}\n",
      worker_scope.run,
      static_cast<unsigned long long>(worker_scope.target),
      static_cast<unsigned long long>(worker_scope.generation),
      static_cast<unsigned long long>(worker_scope.job),
      static_cast<unsigned long long>(worker_scope.worker_sequence),
      static_cast<unsigned long long>(worker_scope.command_revision),
      static_cast<unsigned long long>(worker_scope.refresh),
      static_cast<unsigned long long>(worker_scope.presentation_sequence),
      kind, static_cast<unsigned long long>(scope_epoch),
      static_cast<unsigned long long>(scope_swapchain), scope_image,
      static_cast<unsigned long long>(id(queue)),
      static_cast<unsigned long long>(id(acquire_semaphore)),
      static_cast<unsigned long long>(id(wait_semaphore)),
      static_cast<unsigned long long>(id(signal_semaphore)), result, thread);
  if (count_written > 0 &&
      static_cast<std::size_t>(count_written) < line.size())
    write_trace(line.data(), static_cast<std::size_t>(count_written));
  else
    overflow.store(true, std::memory_order_relaxed);
}

[[gnu::destructor]] void dump() {
  const auto *path = std::getenv("PLAINROOT_A01C_VK_TRACE");
  if (path != nullptr) {
    auto *out = std::fopen(path, "w");
    if (out != nullptr) {
      std::fprintf(
          out,
          "event,before_ns,after_ns,queue,fence,acquire_semaphore,wait_semaphore,"
          "signal_semaphore,swapchain,swapchain_epoch,image,count,result,thread,"
          "run,target,generation,job,worker_sequence,command_revision,refresh,"
          "presentation_sequence\n");
      const auto count = used.load(std::memory_order_relaxed);
      for (std::size_t index = 0;
           index < std::min(count, observations.size()); ++index) {
        const auto &entry = observations[index];
        std::fprintf(
            out,
            "%s,%" PRIu64 ",%" PRIu64 ",%" PRIuPTR ",%" PRIuPTR ","
            "%" PRIuPTR ",%" PRIuPTR ",%" PRIuPTR ",%" PRIuPTR ","
            "%" PRIu64 ",%u,%u,%d,%d,%s,%" PRIu64 ",%" PRIu64 ","
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
            "\n",
            entry.kind, entry.before, entry.after, entry.queue, entry.fence,
            entry.acquire_semaphore, entry.wait_semaphore,
            entry.signal_semaphore, entry.swapchain, entry.swapchain_epoch,
            entry.image, entry.count, entry.result, entry.thread, entry.run,
            entry.target, entry.generation, entry.job, entry.worker_sequence,
            entry.command_revision, entry.refresh,
            entry.presentation_sequence);
      }
      if (count > observations.size())
        std::fprintf(out, "overflow,%zu\n", count);
      std::fclose(out);
    }
  }
  if (used.load(std::memory_order_relaxed) > observations.size() ||
      overflow.load(std::memory_order_relaxed)) {
    const auto count = used.load(std::memory_order_relaxed);
    std::array<char, 128> line{};
    const int written = std::snprintf(
        line.data(), line.size(),
        "{\"kind\":\"overflow\",\"count\":%zu}\n", count);
    if (written > 0 && static_cast<std::size_t>(written) < line.size())
      write_trace(line.data(), static_cast<std::size_t>(written));
  }
}

}  // namespace

extern "C" __attribute__((visibility("default"))) void
plainroot_a01_vulkan_scope_begin(const char *run, std::uint64_t target,
                                std::uint64_t generation, std::uint64_t job,
                                std::uint64_t command_revision,
                                std::uint64_t refresh,
                                std::uint64_t presentation_sequence) {
  if (run == nullptr || std::strlen(run) > 64) {
    overflow.store(true, std::memory_order_relaxed);
    worker_scope = {};
    return;
  }
  worker_scope = {};
  worker_scope.active = true;
  std::memcpy(worker_scope.run, run, std::strlen(run) + 1);
  worker_scope.target = target;
  worker_scope.generation = generation;
  worker_scope.job = job;
  worker_scope.worker_sequence = job;
  worker_scope.command_revision = command_revision;
  worker_scope.refresh = refresh;
  worker_scope.presentation_sequence = presentation_sequence;
}

extern "C" __attribute__((visibility("default"))) void
plainroot_a01_vulkan_scope_end() {
  worker_scope = {};
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateSwapchainKHR(
    VkDevice device, const VkSwapchainCreateInfoKHR *info,
    const VkAllocationCallbacks *allocator, VkSwapchainKHR *swapchain) {
  static const auto call = next<PFN_vkCreateSwapchainKHR>("vkCreateSwapchainKHR");
  const auto result = call(device, info, allocator, swapchain);
  if (result == VK_SUCCESS && swapchain != nullptr && *swapchain != VK_NULL_HANDLE)
    (void)register_swapchain(*swapchain);
  return result;
}

extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroySwapchainKHR(
    VkDevice device, VkSwapchainKHR swapchain,
    const VkAllocationCallbacks *allocator) {
  static const auto call = next<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR");
  retire_swapchain(swapchain);
  call(device, swapchain, allocator);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(
    VkQueue queue, uint32_t count, const VkSubmitInfo *info, VkFence fence) {
  static const auto call = next<PFN_vkQueueSubmit>("vkQueueSubmit");
  const auto start = monotonic_ns();
  const auto result = call(queue, count, info, fence);
  const auto wait = count == 1 && info[0].waitSemaphoreCount == 1
                        ? info[0].pWaitSemaphores[0]
                        : VK_NULL_HANDLE;
  const auto signal = count == 1 && info[0].signalSemaphoreCount == 1
                          ? info[0].pSignalSemaphores[0]
                          : VK_NULL_HANDLE;
  observe("submit", start, result, queue, fence,
          worker_scope.active
              ? reinterpret_cast<VkSemaphore>(worker_scope.acquire_semaphore)
              : VkSemaphore{},
          wait, signal,
          worker_scope.active
              ? reinterpret_cast<VkSwapchainKHR>(worker_scope.swapchain)
              : VkSwapchainKHR{},
          worker_scope.swapchain_epoch, worker_scope.image, count);
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkQueuePresentKHR(
    VkQueue queue, const VkPresentInfoKHR *info) {
  static const auto call = next<PFN_vkQueuePresentKHR>("vkQueuePresentKHR");
  const auto start = monotonic_ns();
  const auto result = call(queue, info);
  const auto wait = info->waitSemaphoreCount == 1 ? info->pWaitSemaphores[0]
                                                  : VK_NULL_HANDLE;
  if (info->swapchainCount == 1) {
    const auto swapchain = info->pSwapchains[0];
    const auto epoch = swapchain_epoch(swapchain);
    observe("present", start, result, queue, {}, {}, wait, {}, swapchain,
            epoch, info->pImageIndices[0]);
  } else {
    observe("present", start, result, queue, {}, {}, wait, {}, {}, 0, 0,
            info->swapchainCount);
  }
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(
    VkDevice device, uint32_t count, const VkFence *fences) {
  static const auto call = next<PFN_vkResetFences>("vkResetFences");
  const auto start = monotonic_ns();
  const auto result = call(device, count, fences);
  observe("reset", start, result, {},
          count == 1 ? fences[0] : VK_NULL_HANDLE, {}, {}, {}, {}, 0, 0,
          count);
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkGetFenceStatus(
    VkDevice device, VkFence fence) {
  static const auto call = next<PFN_vkGetFenceStatus>("vkGetFenceStatus");
  const auto start = monotonic_ns();
  const auto result = call(device, fence);
  observe("query", start, result, {}, fence);
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(
    VkDevice device, uint32_t count, const VkFence *fences, VkBool32 all,
    uint64_t timeout) {
  static const auto call = next<PFN_vkWaitForFences>("vkWaitForFences");
  const auto start = monotonic_ns();
  const auto result = call(device, count, fences, all, timeout);
  observe("wait", start, result, {},
          count == 1 ? fences[0] : VK_NULL_HANDLE, {}, {}, {}, {}, 0, 0,
          count);
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkAcquireNextImageKHR(
    VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout,
    VkSemaphore semaphore, VkFence fence, uint32_t *image) {
  static const auto call = next<PFN_vkAcquireNextImageKHR>("vkAcquireNextImageKHR");
  const auto start = monotonic_ns();
  const auto result = call(device, swapchain, timeout, semaphore, fence, image);
  const bool acquired = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;
  const auto acquired_image = acquired && image != nullptr ? *image : 0;
  const auto epoch = swapchain_epoch(swapchain);
  if (worker_scope.active && acquired) {
    worker_scope.swapchain = id(swapchain);
    worker_scope.swapchain_epoch = epoch;
    worker_scope.image = acquired_image;
    worker_scope.acquire_semaphore = id(semaphore);
  }
  observe("acquire", start, result, {}, fence, semaphore, {}, {}, swapchain,
          epoch, acquired_image);
  return result;
}

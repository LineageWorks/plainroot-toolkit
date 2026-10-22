#include "internal.hpp"

#include <plainroot/state/state.h>

#include <algorithm>
#include <limits>
#include <new>
#include <unordered_map>

namespace plainroot::toolkit {

struct StateStoreDispatcher
    : std::enable_shared_from_this<StateStoreDispatcher> {
  plainroot_toolkit_application *application = nullptr;
  plainroot_state_store *store = nullptr;
  uint32_t attachments = 1;
  std::mutex schedule_mutex;
  bool task_pending = false;

  ~StateStoreDispatcher() {
    if (store != nullptr)
      plainroot_state_store_release_v1(store);
  }
};

namespace {

constexpr uint32_t kStateDispatchBatchBudget = 128;
std::mutex dispatcher_registry_mutex;
std::unordered_map<plainroot_state_store *,
                   plainroot_toolkit_application *> dispatcher_registry;

struct StateDispatchTask {
  std::shared_ptr<StateStoreDispatcher> dispatcher;
};

plainroot_state_result_v1 schedule_dispatch(
    const std::shared_ptr<StateStoreDispatcher> &dispatcher) noexcept;

void run_state_dispatch(void *user_data) {
  auto *task = static_cast<StateDispatchTask *>(user_data);
  auto &dispatcher = *task->dispatcher;
  {
    std::lock_guard lock(dispatcher.schedule_mutex);
    dispatcher.task_pending = false;
  }

  plainroot_state_dispatch_report_v1 report{};
  report.struct_size = sizeof(report);
  const auto result = plainroot_state_store_dispatch_v1(
      dispatcher.store, kStateDispatchBatchBudget, &report);
  if ((result == PLAINROOT_STATE_OK ||
       result == PLAINROOT_STATE_CALLBACK_FAILED) &&
      report.work_remaining != 0)
    (void)schedule_dispatch(task->dispatcher);
}

void destroy_state_dispatch_task(void *user_data) {
  delete static_cast<StateDispatchTask *>(user_data);
}

plainroot_state_result_v1 state_wakeup(void *user_data) {
  auto *dispatcher = static_cast<StateStoreDispatcher *>(user_data);
  if (dispatcher == nullptr)
    return PLAINROOT_STATE_CALLBACK_FAILED;
  try {
    return schedule_dispatch(dispatcher->shared_from_this());
  } catch (...) {
    return PLAINROOT_STATE_WAKEUP_FAILED;
  }
}

plainroot_state_result_v1 schedule_dispatch(
    const std::shared_ptr<StateStoreDispatcher> &dispatcher) noexcept {
  std::lock_guard lock(dispatcher->schedule_mutex);
  if (dispatcher->task_pending)
    return PLAINROOT_STATE_OK;

  std::unique_ptr<StateDispatchTask> task;
  try {
    task = std::make_unique<StateDispatchTask>();
    task->dispatcher = dispatcher;
  } catch (...) {
    return PLAINROOT_STATE_WAKEUP_FAILED;
  }

  dispatcher->task_pending = true;
  const auto result = plainroot_toolkit_application_post_v1(
      dispatcher->application, run_state_dispatch, task.get(),
      destroy_state_dispatch_task);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    dispatcher->task_pending = false;
    return PLAINROOT_STATE_WAKEUP_FAILED;
  }
  (void)task.release();
  return PLAINROOT_STATE_OK;
}

} // namespace

void detach_application_state_stores(
    plainroot_toolkit_application *application) noexcept {
  if (application == nullptr)
    return;
  std::lock_guard registry_lock(dispatcher_registry_mutex);
  for (const auto &dispatcher : application->state_stores) {
    if (dispatcher == nullptr || dispatcher->store == nullptr)
      continue;
    (void)plainroot_state_store_set_wakeup_v1(dispatcher->store, nullptr,
                                              nullptr);
    const auto found = dispatcher_registry.find(dispatcher->store);
    if (found != dispatcher_registry.end() && found->second == application)
      dispatcher_registry.erase(found);
  }
  application->state_stores.clear();
}

} // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_attach_state_store_v1(
    plainroot_toolkit_application *application, plainroot_state_store *store) {
  if (application == nullptr || store == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (application->owner_thread != std::this_thread::get_id())
    return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;

  try {
    for (const auto &dispatcher : application->state_stores) {
      if (dispatcher == nullptr || dispatcher->store != store)
        continue;
      if (dispatcher->attachments == std::numeric_limits<uint32_t>::max())
        return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
      ++dispatcher->attachments;
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }

    std::lock_guard registry_lock(
        plainroot::toolkit::dispatcher_registry_mutex);
    const auto owner =
        plainroot::toolkit::dispatcher_registry.find(store);
    if (owner != plainroot::toolkit::dispatcher_registry.end())
      return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;

    auto dispatcher =
        std::make_shared<plainroot::toolkit::StateStoreDispatcher>();
    dispatcher->application = application;
    const auto retain_result = plainroot_state_store_retain_v1(store);
    if (retain_result != PLAINROOT_STATE_OK)
      return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
    dispatcher->store = store;

    application->state_stores.push_back(dispatcher);
    const auto wakeup_result = plainroot_state_store_set_wakeup_v1(
        store, plainroot::toolkit::state_wakeup, dispatcher.get());
    if (wakeup_result != PLAINROOT_STATE_OK) {
      application->state_stores.pop_back();
      return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
    }
    try {
      const auto [entry, inserted] =
          plainroot::toolkit::dispatcher_registry.emplace(store, application);
      (void)entry;
      if (!inserted) {
        (void)plainroot_state_store_set_wakeup_v1(store, nullptr, nullptr);
        application->state_stores.pop_back();
        return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
      }
    } catch (...) {
      (void)plainroot_state_store_set_wakeup_v1(store, nullptr, nullptr);
      application->state_stores.pop_back();
      throw;
    }
    if (plainroot::toolkit::state_wakeup(dispatcher.get()) !=
        PLAINROOT_STATE_OK) {
      plainroot::toolkit::dispatcher_registry.erase(store);
      (void)plainroot_state_store_set_wakeup_v1(store, nullptr, nullptr);
      application->state_stores.pop_back();
      return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_detach_state_store_v1(
    plainroot_toolkit_application *application, plainroot_state_store *store) {
  if (application == nullptr || store == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (application->owner_thread != std::this_thread::get_id())
    return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;

  const auto found = std::find_if(
      application->state_stores.begin(), application->state_stores.end(),
      [store](const auto &dispatcher) {
        return dispatcher != nullptr && dispatcher->store == store;
      });
  if (found == application->state_stores.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const auto &dispatcher = *found;
  if (dispatcher->attachments > 1) {
    --dispatcher->attachments;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }

  const auto result =
      plainroot_state_store_set_wakeup_v1(store, nullptr, nullptr);
  if (result != PLAINROOT_STATE_OK)
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  {
    std::lock_guard registry_lock(
        plainroot::toolkit::dispatcher_registry_mutex);
    const auto owner = plainroot::toolkit::dispatcher_registry.find(store);
    if (owner != plainroot::toolkit::dispatcher_registry.end() &&
        owner->second == application)
      plainroot::toolkit::dispatcher_registry.erase(owner);
  }
  application->state_stores.erase(found);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

#include "internal.hpp"

#include <plainroot/state/state.h>

#include <array>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {

struct TaskData {
  plainroot_toolkit_application *application = nullptr;
  std::vector<int> *events = nullptr;
  int value = 0;
  bool post_nested = false;
  bool throw_from_callback = false;
};

struct StateReactionData {
  uint32_t calls = 0;
  std::thread::id callback_thread;
};

bool require(bool condition, const char *description) {
  if (condition)
    return true;
  std::cerr << "FAIL: " << description << '\n';
  return false;
}

void run_task(void *data) {
  auto &task = *static_cast<TaskData *>(data);
  task.events->push_back(task.value);
  if (task.post_nested) {
    static TaskData nested;
    nested = {task.application, task.events, 30, false, false};
    if (plainroot_toolkit_application_post_v1(task.application, run_task,
                                              &nested, nullptr) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      throw std::runtime_error("unable to post nested test task");
  }
  if (task.throw_from_callback)
    throw std::runtime_error("test callback exception");
}

void destroy_task(void *data) {
  auto &task = *static_cast<TaskData *>(data);
  task.events->push_back(-task.value);
}

plainroot_state_result_v1 react_to_state(const plainroot_state_change_batch *,
                                         void *context) {
  auto &data = *static_cast<StateReactionData *>(context);
  ++data.calls;
  data.callback_thread = std::this_thread::get_id();
  return PLAINROOT_STATE_OK;
}

bool commit_enabled(plainroot_state_store *store, plainroot_state_key_v1 key,
                    uint8_t enabled) {
  plainroot_state_snapshot *snapshot = nullptr;
  if (plainroot_state_store_acquire_snapshot_v1(store, &snapshot) !=
      PLAINROOT_STATE_OK)
    return false;
  plainroot_state_transaction *transaction = nullptr;
  auto result = plainroot_state_transaction_begin_v1(snapshot, &transaction);
  plainroot_state_snapshot_release_v1(snapshot);
  if (result != PLAINROOT_STATE_OK)
    return false;
  plainroot_state_value_v1 value{};
  value.struct_size = sizeof(value);
  value.type = PLAINROOT_STATE_VALUE_BOOL;
  value.as.boolean = enabled;
  result = plainroot_state_transaction_set_v1(transaction, key, &value);
  uint64_t revision = 0;
  if (result == PLAINROOT_STATE_OK)
    result = plainroot_state_transaction_commit_v1(transaction, &revision);
  else
    (void)plainroot_state_transaction_abort_v1(transaction);
  plainroot_state_transaction_release_v1(transaction);
  return result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED;
}

bool test_state_store_dispatch() {
  plainroot_toolkit_application application;
  plainroot_toolkit_application second_application;
  application.owner_thread = std::this_thread::get_id();
  second_application.owner_thread = std::this_thread::get_id();

  const char key_name[] = "enabled";
  plainroot_state_key_definition_v1 definition{};
  definition.struct_size = sizeof(definition);
  definition.name = key_name;
  definition.name_size = sizeof(key_name) - 1;
  definition.type = PLAINROOT_STATE_VALUE_BOOL;
  plainroot_state_store *store = nullptr;
  if (!require(plainroot_state_store_create_v1(&definition, 1, nullptr,
                                               &store) == PLAINROOT_STATE_OK,
               "creates a state store on the application thread"))
    return false;

  plainroot_state_key_v1 key{};
  if (!require(plainroot_state_store_get_key_v1(store, key_name,
                                                sizeof(key_name) - 1,
                                                &key) == PLAINROOT_STATE_OK &&
                   commit_enabled(store, key, 0),
               "initializes the state store")) {
    plainroot_state_store_release_v1(store);
    return false;
  }

  StateReactionData reaction;
  plainroot_state_subscription_options_v1 subscription_options{};
  subscription_options.struct_size = sizeof(subscription_options);
  subscription_options.keys = &key;
  subscription_options.key_count = 1;
  subscription_options.reaction = react_to_state;
  subscription_options.context = &reaction;
  plainroot_state_subscription *subscription = nullptr;
  if (!require(plainroot_state_store_subscribe_v1(store, &subscription_options,
                                                  &subscription) ==
                   PLAINROOT_STATE_OK,
               "subscribes to a state key") ||
      !require(plainroot_toolkit_application_attach_state_store_v1(
                   &application, store) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_application_attach_state_store_v1(
                       &application, store) == PLAINROOT_TOOLKIT_RESULT_OK,
               "attaches one store for multiple toolkit consumers")) {
    if (subscription != nullptr) {
      (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
      plainroot_state_subscription_release_v1(subscription);
    }
    (void)plainroot_state_store_close_v1(store);
    plainroot_state_store_release_v1(store);
    return false;
  }
  plainroot_toolkit_result_v1 wrong_thread_result =
      PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  std::thread wrong_thread([&] {
    wrong_thread_result = plainroot_toolkit_application_attach_state_store_v1(
        &application, store);
  });
  wrong_thread.join();
  if (!require(wrong_thread_result == PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD,
               "rejects state attachment from a non-owner thread")) {
    (void)plainroot_toolkit_application_detach_state_store_v1(&application,
                                                               store);
    (void)plainroot_toolkit_application_detach_state_store_v1(&application,
                                                               store);
    (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
    plainroot_state_subscription_release_v1(subscription);
    (void)plainroot_state_store_close_v1(store);
    plainroot_state_store_release_v1(store);
    return false;
  }
  if (!require(plainroot_toolkit_application_attach_state_store_v1(
                   &second_application, store) ==
                   PLAINROOT_TOOLKIT_RESULT_STATE_ERROR,
               "prevents a store from being owned by two applications")) {
    (void)plainroot_toolkit_application_detach_state_store_v1(&application,
                                                               store);
    (void)plainroot_toolkit_application_detach_state_store_v1(&application,
                                                               store);
    (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
    plainroot_state_subscription_release_v1(subscription);
    (void)plainroot_state_store_close_v1(store);
    plainroot_state_store_release_v1(store);
    return false;
  }

  std::thread producer([&] { (void)commit_enabled(store, key, 1); });
  producer.join();
  if (!require(reaction.calls == 0,
               "worker commits do not run state reactions inline") ||
      !require(
          plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                  PLAINROOT_TOOLKIT_RESULT_OK &&
              reaction.calls == 1 &&
              reaction.callback_thread == std::this_thread::get_id(),
          "toolkit tasks dispatch state reactions on the application thread") ||
      !require(plainroot_toolkit_application_detach_state_store_v1(
                   &application, store) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_application_detach_state_store_v1(
                       &application, store) == PLAINROOT_TOOLKIT_RESULT_OK,
               "detaches the store after the last consumer releases it")) {
    (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
    plainroot_state_subscription_release_v1(subscription);
    (void)plainroot_state_store_close_v1(store);
    plainroot_state_store_release_v1(store);
    return false;
  }

  const auto second_attach =
      plainroot_toolkit_application_attach_state_store_v1(&second_application,
                                                          store);
  std::thread second_producer([&] { (void)commit_enabled(store, key, 0); });
  second_producer.join();
  if (!require(second_attach == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot::toolkit::run_posted_tasks(&second_application,
                                                        nullptr, 0) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   reaction.calls == 2 &&
                   reaction.callback_thread == std::this_thread::get_id() &&
                   plainroot_toolkit_application_detach_state_store_v1(
                       &second_application, store) ==
                       PLAINROOT_TOOLKIT_RESULT_OK,
               "releases store ownership for a later toolkit application")) {
    (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
    plainroot_state_subscription_release_v1(subscription);
    (void)plainroot_state_store_close_v1(store);
    plainroot_state_store_release_v1(store);
    return false;
  }

  const auto unsubscribe =
      plainroot_state_subscription_unsubscribe_v1(store, subscription);
  plainroot_state_subscription_release_v1(subscription);
  const auto close_result = plainroot_state_store_close_v1(store);
  plainroot_state_store_release_v1(store);
  return require(unsubscribe == PLAINROOT_STATE_OK &&
                     close_result == PLAINROOT_STATE_OK,
                 "cleans up the subscription and store after detaching");
}

} // namespace

int main() {
  plainroot_toolkit_application application;
  if (!require(plainroot_toolkit_application_post_v1(nullptr, run_task, nullptr,
                                                     nullptr) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_application_post_v1(&application, nullptr,
                                                         nullptr, nullptr) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects missing application and callback"))
    return 1;

  std::vector<int> events;
  std::array<TaskData, 3> tasks{{
      {&application, &events, 10, false, false},
      {&application, &events, 20, true, false},
      {&application, &events, 40, false, true},
  }};
  std::thread producer([&] {
    for (auto &task : tasks)
      if (plainroot_toolkit_application_post_v1(&application, run_task, &task,
                                                destroy_task) !=
          PLAINROOT_TOOLKIT_RESULT_OK)
        events.push_back(-1000);
  });
  producer.join();

  if (!require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   events == std::vector<int>{10, -10, 20, -20, 40, -40},
               "drains cross-thread tasks in queue order and destroys each "
               "payload") ||
      !require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   events == std::vector<int>{10, -10, 20, -20, 40, -40, 30},
               "defers tasks posted by a callback until the next drain"))
    return 1;
  if (!test_state_store_dispatch())
    return 1;

  if (!require(plainroot::toolkit::run_posted_tasks(&application, nullptr, 0) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   events.size() == 7,
               "empty queue drains without repeating callbacks"))
    return 1;
  std::cout << "Toolkit posted task tests passed\n";
  return 0;
}

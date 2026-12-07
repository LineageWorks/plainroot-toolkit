#include "internal.hpp"

#include <fontconfig/fontconfig.h>
#include <glib.h>
#include <plainroot/ui/accessibility.h>
#include <systemd/sd-bus.h>

#include <atomic>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <poll.h>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr const char *kPortalName = "org.freedesktop.portal.Desktop";
constexpr const char *kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char *kChooserInterface = "org.freedesktop.portal.FileChooser";
constexpr const char *kRequestInterface = "org.freedesktop.portal.Request";
constexpr const char *kSelectedUri = "file:///tmp/plainroot-portal-test.txt";
constexpr const char *kInitialFolder = "/tmp/plainroot-portal-test-folder";

struct MockPortal {
  sd_bus *bus = nullptr;
  sd_bus_slot *chooser_slot = nullptr;
  std::vector<sd_bus_slot *> request_slots;
  std::thread thread;
  std::atomic<bool> stopping{false};
  std::mutex mutex;
  std::condition_variable changed;
  bool ready = false;
  std::string startup_error;
  unsigned int request_count = 0;
  unsigned int close_count = 0;
  std::string received_initial_folder;
  std::string received_method;
  std::vector<std::string> received_save_files;
  uint32_t received_filter_pattern_type = UINT32_MAX;
  std::string received_filter_pattern;
  std::string received_current_filter_name;
  std::string received_initial_filter_name;
  unsigned int received_filter_count = 0U;
  std::string received_choice_id;
  std::string received_choice_initial_value;
  unsigned int received_choice_count = 0U;

  ~MockPortal() { stop(); }

  void stop() {
    stopping.store(true);
    if (thread.joinable()) thread.join();
  }

  bool start() {
    thread = std::thread([this] { run(); });
    std::unique_lock lock(mutex);
    changed.wait_for(lock, std::chrono::seconds(3),
                     [this] { return ready; });
    return ready && startup_error.empty();
  }

  unsigned int requests() {
    std::lock_guard lock(mutex);
    return request_count;
  }

  unsigned int closes() {
    std::lock_guard lock(mutex);
    return close_count;
  }

  std::string initial_folder() {
    std::lock_guard lock(mutex);
    return received_initial_folder;
  }

  std::string last_method() {
    std::lock_guard lock(mutex);
    return received_method;
  }

  std::vector<std::string> save_files() {
    std::lock_guard lock(mutex);
    return received_save_files;
  }

  bool received_extended_request() {
    std::lock_guard lock(mutex);
    const bool valid = received_filter_pattern_type ==
                           PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE &&
                       received_filter_pattern == "image/png" &&
                       received_current_filter_name == "Images" &&
                       received_initial_filter_name == "Images" &&
                       received_filter_count == 1U &&
                       received_choice_count == 2U &&
                       received_choice_id == "format" &&
                       received_choice_initial_value == "png";
    if (!valid)
      std::cerr << "v2 captured: type=" << received_filter_pattern_type
                << " pattern=" << received_filter_pattern
                << " filter=" << received_current_filter_name
                << " initial=" << received_initial_filter_name
                << " filter_count=" << received_filter_count
                << " choices=" << received_choice_count
                << " last=" << received_choice_id << ':'
                << received_choice_initial_value << '\n';
    return valid;
  }

  bool wait_for_closes(unsigned int expected_count) {
    std::unique_lock lock(mutex);
    return changed.wait_for(lock, std::chrono::seconds(2), [this, expected_count] {
      return close_count >= expected_count;
    });
  }

  void run();
};

bool require(bool condition, const char *message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

struct PortalOptions {
  std::string handle_token;
  std::string current_folder;
  std::vector<std::string> save_files;
  uint32_t filter_pattern_type = UINT32_MAX;
  std::string filter_pattern;
  std::string current_filter_name;
  std::string initial_filter_name;
  unsigned int filter_count = 0U;
  std::string choice_id;
  std::string choice_initial_value;
  unsigned int choice_count = 0U;
};

bool read_filter_data(sd_bus_message *message, PortalOptions &options,
                      bool initial_filter = false) {
  const char *name = nullptr;
  if (sd_bus_message_read(message, "s", &name) <= 0 || name == nullptr ||
      sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "(us)") <= 0)
    return false;
  int result = 0;
  while ((result = sd_bus_message_enter_container(
              message, SD_BUS_TYPE_STRUCT, "us")) > 0) {
    uint32_t type = 0U;
    const char *pattern = nullptr;
    if (sd_bus_message_read(message, "us", &type, &pattern) <= 0 ||
        pattern == nullptr || sd_bus_message_exit_container(message) < 0)
      return false;
    options.filter_pattern_type = type;
    options.filter_pattern = pattern;
  }
  if (result < 0 || sd_bus_message_exit_container(message) < 0) return false;
  if (initial_filter) {
    options.initial_filter_name = name;
  } else {
    options.current_filter_name = name;
    ++options.filter_count;
  }
  return true;
}

PortalOptions read_options(sd_bus_message *message) {
  int result = sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY,
                                               "{sv}");
  if (result <= 0) return {};

  PortalOptions options;
  while ((result = sd_bus_message_enter_container(
              message, SD_BUS_TYPE_DICT_ENTRY, "sv")) > 0) {
    const char *key = nullptr;
    if (sd_bus_message_read(message, "s", &key) <= 0 || key == nullptr)
      return {};
    char type = 0;
    const char *contents = nullptr;
    if (sd_bus_message_peek_type(message, &type, &contents) <= 0 ||
        type != SD_BUS_TYPE_VARIANT || contents == nullptr ||
        sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT,
                                       contents) <= 0)
      return {};
    if (std::strcmp(key, "handle_token") == 0) {
      const char *value = nullptr;
      if (std::strcmp(contents, "s") != 0 ||
          sd_bus_message_read(message, "s", &value) <= 0 || value == nullptr)
        return {};
      options.handle_token = value;
    } else if (std::strcmp(key, "current_folder") == 0) {
      if (std::strcmp(contents, "ay") != 0) return {};
      const void *bytes = nullptr;
      size_t byte_count = 0U;
      if (sd_bus_message_read_array(message, 'y', &bytes, &byte_count) <= 0 ||
          bytes == nullptr || byte_count == 0U)
        return {};
      const auto *path_bytes = static_cast<const char *>(bytes);
      if (path_bytes[byte_count - 1U] != '\0') return {};
      options.current_folder.assign(path_bytes, byte_count - 1U);
    } else if (std::strcmp(key, "files") == 0) {
      if (std::strcmp(contents, "aay") != 0) return {};
      const int files_array = sd_bus_message_enter_container(
          message, SD_BUS_TYPE_ARRAY, "ay");
      if (files_array <= 0) return {};
      int entry_result = 0;
      while ((entry_result = sd_bus_message_enter_container(
                  message, SD_BUS_TYPE_ARRAY, "y")) > 0) {
        std::string name;
        uint8_t byte = 0U;
        int byte_result = 0;
        while ((byte_result = sd_bus_message_read_basic(message, 'y', &byte)) >
               0)
          name.push_back(static_cast<char>(byte));
        if (byte_result < 0 || name.size() < 2U || name.back() != '\0' ||
            name.find('\0') != name.size() - 1U)
          return {};
        name.pop_back();
        options.save_files.push_back(std::move(name));
        if (sd_bus_message_exit_container(message) < 0) return {};
      }
      if (entry_result < 0 || sd_bus_message_exit_container(message) < 0)
        return {};
    } else if (std::strcmp(key, "filters") == 0 &&
               std::strcmp(contents, "a(sa(us))") == 0) {
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY,
                                         "(sa(us))") <= 0)
        return {};
      int filter_result = 0;
      while ((filter_result = sd_bus_message_enter_container(
                  message, SD_BUS_TYPE_STRUCT, "sa(us)")) > 0) {
        if (!read_filter_data(message, options) ||
            sd_bus_message_exit_container(message) < 0)
          return {};
      }
      if (filter_result < 0 || sd_bus_message_exit_container(message) < 0)
        return {};
    } else if (std::strcmp(key, "current_filter") == 0 &&
               std::strcmp(contents, "(sa(us))") == 0) {
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_STRUCT,
                                         "sa(us)") <= 0 ||
          !read_filter_data(message, options, true) ||
          sd_bus_message_exit_container(message) < 0)
        return {};
    } else if (std::strcmp(key, "choices") == 0 &&
               std::strcmp(contents, "a(ssa(ss)s)") == 0) {
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY,
                                         "(ssa(ss)s)") <= 0)
        return {};
      int choice_result = 0;
      while ((choice_result = sd_bus_message_enter_container(
                  message, SD_BUS_TYPE_STRUCT, "ssa(ss)s")) > 0) {
        const char *id = nullptr;
        const char *label = nullptr;
        if (sd_bus_message_read(message, "ss", &id, &label) <= 0 ||
            sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY,
                                           "(ss)") <= 0)
          return {};
        options.choice_id = id == nullptr ? "" : id;
        int option_result = 0;
        while ((option_result = sd_bus_message_enter_container(
                    message, SD_BUS_TYPE_STRUCT, "ss")) > 0) {
          const char *value = nullptr;
          const char *option_label = nullptr;
          if (sd_bus_message_read(message, "ss", &value, &option_label) <= 0 ||
              sd_bus_message_exit_container(message) < 0)
            return {};
        }
        const char *initial = nullptr;
        if (option_result < 0 ||
            sd_bus_message_exit_container(message) < 0 ||
            sd_bus_message_read(message, "s", &initial) <= 0 ||
            sd_bus_message_exit_container(message) < 0)
          return {};
        options.choice_initial_value = initial == nullptr ? "" : initial;
        ++options.choice_count;
      }
      if (choice_result < 0 || sd_bus_message_exit_container(message) < 0)
        return {};
    } else if (sd_bus_message_skip(message, contents) < 0) {
      return {};
    }
    if (sd_bus_message_exit_container(message) < 0 ||
        sd_bus_message_exit_container(message) < 0)
      return {};
  }
  if (result < 0 || sd_bus_message_exit_container(message) < 0) return {};
  return options;
}

int send_response(MockPortal &portal, const std::string &path,
                  uint32_t response_code,
                  const std::vector<std::string> &uris,
                  bool extended = false) {
  sd_bus_message *signal = nullptr;
  int result = sd_bus_message_new_signal(portal.bus, &signal, path.c_str(),
                                         kRequestInterface, "Response");
  if (result >= 0) result = sd_bus_message_append(signal, "u", response_code);
  if (result >= 0)
    result = sd_bus_message_open_container(signal, SD_BUS_TYPE_ARRAY, "{sv}");
  if (result >= 0 && response_code == 0U) {
    result = sd_bus_message_open_container(signal, SD_BUS_TYPE_DICT_ENTRY,
                                           "sv");
    if (result >= 0) result = sd_bus_message_append(signal, "s", "uris");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_VARIANT,
                                             "as");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_ARRAY, "s");
    for (const auto &uri : uris) {
      if (result < 0) break;
      result = sd_bus_message_append(signal, "s", uri.c_str());
    }
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
  }
  if (result >= 0 && response_code == 0U && extended) {
    result = sd_bus_message_open_container(signal, SD_BUS_TYPE_DICT_ENTRY,
                                           "sv");
    if (result >= 0) result = sd_bus_message_append(signal, "s", "current_filter");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_VARIANT,
                                             "(sa(us))");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_STRUCT,
                                             "sa(us)");
    if (result >= 0) result = sd_bus_message_append(signal, "s", "Images");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_ARRAY, "(us)");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_STRUCT, "us");
    if (result >= 0)
      result = sd_bus_message_append(
          signal, "us", PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE,
          "image/png");
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);

    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
    if (result >= 0) result = sd_bus_message_append(signal, "s", "choices");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_VARIANT,
                                             "a(ss)");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_ARRAY, "(ss)");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_STRUCT, "ss");
    if (result >= 0)
      result = sd_bus_message_append(signal, "ss", "hidden", "true");
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_STRUCT, "ss");
    if (result >= 0)
      result = sd_bus_message_append(signal, "ss", "format", "jpg");
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);

    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
    if (result >= 0) result = sd_bus_message_append(signal, "s", "writable");
    if (result >= 0)
      result = sd_bus_message_open_container(signal, SD_BUS_TYPE_VARIANT, "b");
    if (result >= 0) result = sd_bus_message_append(signal, "b", 0);
    if (result >= 0) result = sd_bus_message_close_container(signal);
    if (result >= 0) result = sd_bus_message_close_container(signal);
  }
  if (result >= 0) result = sd_bus_message_close_container(signal);
  if (result >= 0) result = sd_bus_send(portal.bus, signal, nullptr);
  sd_bus_message_unref(signal);
  return result;
}

int request_closed(sd_bus_message *message, void *user_data, sd_bus_error *) {
  auto &portal = *static_cast<MockPortal *>(user_data);
  {
    std::lock_guard lock(portal.mutex);
    ++portal.close_count;
  }
  portal.changed.notify_all();
  return sd_bus_reply_method_return(message, "");
}

const sd_bus_vtable request_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Close", "", "", request_closed,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

int chooser_open(sd_bus_message *message, void *user_data, sd_bus_error *) {
  auto &portal = *static_cast<MockPortal *>(user_data);
  const char *parent = nullptr;
  const char *title = nullptr;
  if (sd_bus_message_read(message, "ss", &parent, &title) <= 0 ||
      title == nullptr)
    return -EINVAL;
  const PortalOptions options = read_options(message);
  const std::string &token = options.handle_token;
  const char *member = sd_bus_message_get_member(message);
  const char *sender = sd_bus_message_get_sender(message);
  if (token.empty() || member == nullptr || sender == nullptr || sender[0] != ':')
    return -EINVAL;

  std::string sanitized_sender(sender + 1);
  for (char &character : sanitized_sender)
    if (character == '.') character = '_';
  const std::string request_path = std::string(kPortalPath) + "/request/" +
                                   sanitized_sender + "/" + token;

  sd_bus_slot *request_slot = nullptr;
  int result = sd_bus_add_object_vtable(
      portal.bus, &request_slot, request_path.c_str(), kRequestInterface,
      request_vtable, &portal);
  if (result < 0) return result;
  portal.request_slots.push_back(request_slot);
  {
    std::lock_guard lock(portal.mutex);
    ++portal.request_count;
    portal.received_initial_folder = options.current_folder;
    portal.received_method = member;
    portal.received_save_files = options.save_files;
    portal.received_filter_pattern_type = options.filter_pattern_type;
    portal.received_filter_pattern = options.filter_pattern;
    portal.received_current_filter_name = options.current_filter_name;
    portal.received_initial_filter_name = options.initial_filter_name;
    portal.received_filter_count = options.filter_count;
    portal.received_choice_id = options.choice_id;
    portal.received_choice_initial_value = options.choice_initial_value;
    portal.received_choice_count = options.choice_count;
  }
  portal.changed.notify_all();

  result = sd_bus_reply_method_return(message, "o", request_path.c_str());
  if (result < 0) return result;
  if (std::strcmp(title, "accept") == 0)
    return send_response(portal, request_path, 0U, {kSelectedUri});
  if (std::strcmp(title, "v2-accept") == 0)
    return send_response(portal, request_path, 0U, {kSelectedUri}, true);
  if (std::strcmp(title, "save-files-accept") == 0)
    return send_response(portal, request_path, 0U,
                         {"file:///tmp/first.bin", "file:///tmp/second.bin"});
  if (std::strcmp(title, "dismiss") == 0)
    return send_response(portal, request_path, 1U, {});
  return 1;
}

const sd_bus_vtable chooser_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("OpenFile", "ssa{sv}", "o", chooser_open,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("SaveFile", "ssa{sv}", "o", chooser_open,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("SaveFiles", "ssa{sv}", "o", chooser_open,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

void MockPortal::run() {
  int result = sd_bus_open_user(&bus);
  if (result >= 0)
    result = sd_bus_add_object_vtable(bus, &chooser_slot, kPortalPath,
                                      kChooserInterface, chooser_vtable, this);
  if (result >= 0) result = sd_bus_request_name(bus, kPortalName, 0);
  {
    std::lock_guard lock(mutex);
    if (result < 0) startup_error = std::strerror(-result);
    ready = true;
  }
  changed.notify_all();
  if (result < 0) return;

  while (!stopping.load()) {
    result = sd_bus_process(bus, nullptr);
    if (result < 0) break;
    if (result == 0) (void)sd_bus_wait(bus, 100'000U);
  }
  for (auto *slot : request_slots) sd_bus_slot_unref(slot);
  request_slots.clear();
  sd_bus_slot_unref(chooser_slot);
  chooser_slot = nullptr;
  sd_bus_close(bus);
  sd_bus_unref(bus);
  bus = nullptr;
}

struct Fixture {
  plainroot_toolkit_application application{};
  plainroot_toolkit_window *window = nullptr;

  Fixture() {
    application.owner_thread = std::this_thread::get_id();
    application.main_context = g_main_context_ref(g_main_context_default());
    application.display = reinterpret_cast<plainroot_wayland_display *>(1);
    auto owned_window = std::make_unique<plainroot_toolkit_window>();
    owned_window->application = &application;
    owned_window->id = 1U;
    window = owned_window.get();
    application.windows.push_back(std::move(owned_window));
  }

  ~Fixture() {
    application.windows.clear();
    window = nullptr;
  }
};

struct Completion {
  unsigned int calls = 0;
  uint32_t result = 0;
  std::string uri;
  std::vector<std::string> uris;
  std::string local_path;
  std::string error;
  std::thread::id callback_thread;
  bool queue_focus_transfer = false;
};

std::deque<plainroot_wayland_event_v1> queued_wayland_events;

void completed(void *user_data, plainroot_toolkit_window *window,
               plainroot_toolkit_file_chooser_result_v1 result,
               const plainroot_toolkit_file_selection_v1 *selections,
               uint32_t selection_count, const char *error) {
  auto &completion = *static_cast<Completion *>(user_data);
  ++completion.calls;
  completion.result = result;
  completion.callback_thread = std::this_thread::get_id();
  if (completion.queue_focus_transfer) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    event.window_id = window->id;
    event.type = PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT;
    queued_wayland_events.push_back(event);
    event.type = PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN;
    queued_wayland_events.push_back(event);
  }
  if (selection_count != 0U && selections != nullptr) {
    for (uint32_t index = 0; index < selection_count; ++index) {
      if (selections[index].uri_utf8 != nullptr)
        completion.uris.emplace_back(selections[index].uri_utf8);
    }
    if (!completion.uris.empty()) completion.uri = completion.uris.front();
    if (selections[0].local_path_bytes != nullptr)
      completion.local_path.assign(selections[0].local_path_bytes,
                                   selections[0].local_path_length);
  }
  if (error != nullptr) completion.error = error;
}

struct CompletionV2 {
  unsigned int calls = 0U;
  uint32_t result = 0U;
  std::vector<std::string> uris;
  std::string filter_name;
  uint32_t filter_pattern_type = UINT32_MAX;
  std::string filter_pattern;
  std::vector<std::pair<std::string, std::string>> choices;
  uint32_t has_writable = 0U;
  uint32_t writable = 1U;
  bool response_was_null = false;
};

void completed_v2(
    void *user_data, plainroot_toolkit_window *,
    plainroot_toolkit_file_chooser_result_v1 result,
    const plainroot_toolkit_file_chooser_response_v2 *response,
    const char *) {
  auto &completion = *static_cast<CompletionV2 *>(user_data);
  ++completion.calls;
  completion.result = result;
  if (response == nullptr) {
    completion.response_was_null = true;
    return;
  }
  for (uint32_t index = 0; index < response->selection_count; ++index) {
    if (response->selections[index].uri_utf8 != nullptr)
      completion.uris.emplace_back(response->selections[index].uri_utf8);
  }
  if (response->current_filter != nullptr) {
    completion.filter_name = response->current_filter->name_utf8;
    if (response->current_filter->pattern_count != 0U) {
      const auto &pattern = response->current_filter->patterns[0];
      completion.filter_pattern_type = pattern.type;
      completion.filter_pattern.assign(pattern.value_utf8,
                                       pattern.value_length);
    }
  }
  for (uint32_t index = 0; index < response->choice_count; ++index) {
    const auto &choice = response->choices[index];
    completion.choices.emplace_back(
        std::string(choice.id_utf8, choice.id_length),
        std::string(choice.value_utf8, choice.value_length));
  }
  completion.has_writable = response->has_writable;
  completion.writable = response->writable;
}

template <typename Predicate>
bool pump_until(Fixture &fixture, Predicate predicate) {
  const auto deadline = Clock::now() + std::chrono::seconds(4);
  while (Clock::now() < deadline) {
    std::array<char, 512> error{};
    const auto result = plainroot::toolkit::dispatch_events(
        &fixture.application, 1000, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      std::cerr << "FAIL: toolkit event dispatch: " << error.data() << '\n';
      return false;
    }
    if (predicate()) return true;
  }
  return predicate();
}

plainroot_toolkit_result_v1 show(Fixture &fixture, Completion &completion,
                                 const char *title,
                                 const char *initial_folder = nullptr) {
  plainroot_toolkit_file_chooser_options_v1 options{};
  options.struct_size = sizeof(options);
  options.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  options.title_utf8 = title;
  options.title_length = static_cast<uint32_t>(std::strlen(title));
  if (initial_folder != nullptr) {
    options.initial_folder_bytes = initial_folder;
    options.initial_folder_length =
        static_cast<uint32_t>(std::strlen(initial_folder));
  }
  return plainroot_toolkit_window_show_file_chooser_v1(
      fixture.window, &options, completed, &completion);
}

bool wait_for_open_call(Fixture &fixture, MockPortal &portal,
                        unsigned int expected_requests) {
  return pump_until(fixture, [&] {
    const auto &chooser = fixture.window->active_file_chooser;
    return portal.requests() >= expected_requests && chooser != nullptr &&
           !chooser->open_call_pending;
  });
}

bool test_accept(MockPortal &portal) {
  (void)portal;
  Fixture fixture;
  Completion completion;
  if (!require(show(fixture, completion, "accept", kInitialFolder) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "accepted chooser request starts"))
    return false;
  const bool delivered = pump_until(fixture, [&] { return completion.calls != 0U; });
  return require(delivered, "portal acceptance reaches the callback") &&
         require(completion.calls == 1U, "acceptance callback runs once") &&
         require(completion.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED,
                 "portal acceptance maps to the accepted result") &&
         require(completion.uri == kSelectedUri, "selected URI is preserved") &&
         require(completion.local_path == "/tmp/plainroot-portal-test.txt",
                 "local URI is converted to a native path") &&
         require(completion.callback_thread == std::this_thread::get_id(),
                 "callback runs on the toolkit owner thread") &&
         require(portal.initial_folder() == kInitialFolder,
                 "initial folder is encoded as a NUL-terminated byte array") &&
         require(fixture.window->active_file_chooser == nullptr,
                 "accepted chooser releases its active window slot");
}

bool test_extended_file_chooser(MockPortal &portal) {
  Fixture fixture;
  CompletionV2 completion;
  const char *const title = "v2-accept";
  plainroot_toolkit_file_chooser_options_v1 base{};
  base.struct_size = sizeof(base);
  base.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  base.title_utf8 = title;
  base.title_length = static_cast<uint32_t>(std::strlen(title));

  const plainroot_toolkit_file_chooser_filter_pattern_v2 pattern = {
      sizeof(plainroot_toolkit_file_chooser_filter_pattern_v2),
      PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE, "image/png", 9U};
  const plainroot_toolkit_file_chooser_filter_v2 filter = {
      sizeof(plainroot_toolkit_file_chooser_filter_v2), "Images", 6U,
      &pattern, 1U};

  const plainroot_toolkit_file_chooser_choice_option_v2 format_options[] = {
      {sizeof(plainroot_toolkit_file_chooser_choice_option_v2), "png", 3U,
       "PNG", 3U},
      {sizeof(plainroot_toolkit_file_chooser_choice_option_v2), "jpg", 3U,
       "JPEG", 4U},
  };
  const plainroot_toolkit_file_chooser_choice_v2 choices[] = {
      {sizeof(plainroot_toolkit_file_chooser_choice_v2), "hidden", 6U,
       "Show hidden files", sizeof("Show hidden files") - 1U,
       nullptr, 0U, "true", 4U},
      {sizeof(plainroot_toolkit_file_chooser_choice_v2), "format", 6U,
       "Format", 6U, format_options, 2U, "png", 3U},
  };
  plainroot_toolkit_file_chooser_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base_options = &base;
  options.filters = &filter;
  options.filter_count = 1U;
  options.initial_filter_index = 0U;
  options.choices = choices;
  options.choice_count = 2U;

  if (!require(plainroot_toolkit_window_show_file_chooser_v2(
                   fixture.window, &options, completed_v2, &completion) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "extended chooser request starts") ||
      !require(pump_until(fixture, [&] { return completion.calls != 0U; }),
               "extended portal response reaches its callback"))
    return false;

  const std::vector<std::pair<std::string, std::string>> expected_choices = {
      {"hidden", "true"}, {"format", "jpg"}};
  return require(portal.received_extended_request(),
                 "MIME filter, initial filter, and choices are encoded") &&
         require(completion.calls == 1U &&
                     completion.result ==
                         PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED,
                 "extended acceptance callback runs once") &&
         require(completion.uris == std::vector<std::string>{kSelectedUri},
                 "extended response preserves selected URIs") &&
         require(completion.filter_name == "Images" &&
                     completion.filter_pattern_type ==
                         PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE &&
                     completion.filter_pattern == "image/png",
                 "selected MIME filter metadata is returned") &&
         require(completion.choices == expected_choices,
                 "portal choice values are returned in order") &&
         require(completion.has_writable == 1U && completion.writable == 0U,
                 "portal writable status is returned");
}

bool test_extended_chooser_cancellation(MockPortal &portal) {
  (void)portal;
  Fixture fixture;
  CompletionV2 completion;
  const char *const title = "dismiss";
  plainroot_toolkit_file_chooser_options_v1 base{};
  base.struct_size = sizeof(base);
  base.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  base.title_utf8 = title;
  base.title_length = static_cast<uint32_t>(std::strlen(title));
  plainroot_toolkit_file_chooser_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base_options = &base;
  options.initial_filter_index = PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER;
  if (!require(plainroot_toolkit_window_show_file_chooser_v2(
                   fixture.window, &options, completed_v2, &completion) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "extended chooser without metadata starts") ||
      !require(pump_until(fixture, [&] { return completion.calls != 0U; }),
               "extended cancellation reaches its callback"))
    return false;
  return require(completion.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED,
                 "extended cancellation maps to cancelled") &&
         require(completion.response_was_null,
                 "cancelled extended requests provide no response data");
}

bool test_extended_chooser_rejects_invalid_filter_index(MockPortal &portal) {
  Fixture fixture;
  CompletionV2 completion;
  const unsigned int previous_requests = portal.requests();
  plainroot_toolkit_file_chooser_options_v1 base{};
  base.struct_size = sizeof(base);
  base.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  base.title_utf8 = "invalid-v2";
  base.title_length = 10U;
  plainroot_toolkit_file_chooser_options_v2 options{};
  options.struct_size = sizeof(options);
  options.base_options = &base;
  options.initial_filter_index = 0U;
  return require(plainroot_toolkit_window_show_file_chooser_v2(
                     fixture.window, &options, completed_v2,
                     &completion) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
                 "v2 rejects an initial filter index without filters") &&
         require(portal.requests() == previous_requests,
                 "invalid v2 input never reaches the portal") &&
         require(completion.calls == 0U,
                 "invalid v2 input does not call completion");
}

bool test_portal_dismissal(MockPortal &portal) {
  (void)portal;
  Fixture fixture;
  Completion completion;
  if (!require(show(fixture, completion, "dismiss") ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "dismissible chooser request starts"))
    return false;
  const bool delivered = pump_until(fixture, [&] { return completion.calls != 0U; });
  return require(delivered, "portal dismissal reaches the callback") &&
         require(completion.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED,
                 "portal dismissal maps to cancelled") &&
         require(completion.calls == 1U, "dismissal callback runs once");
}

bool test_portal_focus_restore(MockPortal &portal) {
  FcPattern *query = FcNameParse(reinterpret_cast<const FcChar8 *>("sans-serif"));
  FcConfigSubstitute(nullptr, query, FcMatchPattern);
  FcDefaultSubstitute(query);
  FcResult match_result;
  FcPattern *match = FcFontMatch(nullptr, query, &match_result);
  FcPatternDestroy(query);
  FcChar8 *filename = nullptr;
  const bool found = match && FcPatternGetString(match, FC_FILE, 0, &filename) == FcResultMatch;
  std::ifstream input(found ? reinterpret_cast<const char *>(filename) : "", std::ios::binary);
  if (match) FcPatternDestroy(match);
  if (!require(input.is_open(), "load a fixture font")) return false;
  std::vector<char> font{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
      context(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  if (!require(context != nullptr, "create a caller UI context")) return false;
  auto *root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto *opener = plainroot_ui_button_create_v1(context.get(), "Open", 4, 0, nullptr, nullptr);
  if (!require(root && opener && plainroot_ui_widget_add_child_v1(root, opener) == PLAINROOT_UI_RESULT_OK &&
                   plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK,
               "install the invoking control")) return false;
  uint64_t id = 0;
  plainroot_ui_widget_get_accessibility_id_v1(opener, &id);
  if (!require(id != 0, "invoking control has an accessibility ID")) return false;

  Fixture fixture;
  fixture.window->ui_context = context.get();
  using namespace plainroot::toolkit;
  const auto focus_event = [&](auto type) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    event.window_id = fixture.window->id;
    event.type = type;
    return process_event(&fixture.application, event, nullptr, 0) == PLAINROOT_TOOLKIT_RESULT_OK;
  };
  Completion completion;
  focus_control(context.get(), id);
  const auto previous_requests = portal.requests();
  if (!require(focused_control_id(context.get()) == id &&
                   show(fixture, completion, "focus") == PLAINROOT_TOOLKIT_RESULT_OK &&
                   wait_for_open_call(fixture, portal, previous_requests + 1U),
               "focused caller opens a chooser") ||
      !require(focus_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT) &&
                   focused_control_id(context.get()) == 0,
               "caller relinquishes focus while the chooser is open") ||
      !require(plainroot_toolkit_window_cancel_file_chooser_v1(fixture.window) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   completion.calls == 1U && !fixture.window->active_file_chooser,
               "request finishes before the compositor returns focus") ||
      !require(focus_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN) &&
                   focused_control_id(context.get()) == id,
               "focus returns to the invoking control")) return false;

  Completion early_response;
  early_response.queue_focus_transfer = true;
  return require(show(fixture, early_response, "dismiss") == PLAINROOT_TOOLKIT_RESULT_OK &&
                     pump_until(fixture, [&] { return early_response.calls == 1U; }) &&
                     queued_wayland_events.empty() && focused_control_id(context.get()) == id,
                 "focus returns when a portal response precedes queued compositor focus events");
}

bool test_save_files(MockPortal &portal) {
  Fixture fixture;
  Completion completion;
  const char unusual_name[] = {'r', 'a', 'w', '-', static_cast<char>(0xff),
                               '.', 'd', 'a', 't'};
  const plainroot_toolkit_file_chooser_basename_v1 files[] = {
      {static_cast<uint32_t>(
           sizeof(plainroot_toolkit_file_chooser_basename_v1)),
       "report.txt", 10U},
      {static_cast<uint32_t>(
           sizeof(plainroot_toolkit_file_chooser_basename_v1)),
       unusual_name, static_cast<uint32_t>(sizeof(unusual_name))},
  };
  plainroot_toolkit_file_chooser_save_files_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = "save-files-accept";
  options.title_length =
      static_cast<uint32_t>(std::strlen(options.title_utf8));
  options.initial_folder_bytes = kInitialFolder;
  options.initial_folder_length =
      static_cast<uint32_t>(std::strlen(kInitialFolder));
  options.files = files;
  options.file_count = 2U;
  if (!require(plainroot_toolkit_window_show_save_files_v1(
                   fixture.window, &options, completed, &completion) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "SaveFiles chooser request starts") ||
      !require(pump_until(fixture, [&] { return completion.calls != 0U; }),
               "SaveFiles response reaches the callback"))
    return false;

  const auto received_files = portal.save_files();
  const std::vector<std::string> expected_files = {
      "report.txt", std::string(unusual_name, sizeof(unusual_name))};
  const std::vector<std::string> expected_uris = {
      "file:///tmp/first.bin", "file:///tmp/second.bin"};
  return require(portal.last_method() == "SaveFiles",
                 "toolkit invokes the SaveFiles portal method") &&
         require(received_files == expected_files,
                 "native basename bytes and order are preserved") &&
         require(portal.initial_folder() == kInitialFolder,
                 "SaveFiles initial folder is encoded") &&
         require(completion.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED &&
                     completion.uris == expected_uris,
                 "all destination URIs retain portal ordering");
}

bool test_save_files_rejects_paths(MockPortal &portal) {
  Fixture fixture;
  Completion completion;
  const auto previous_requests = portal.requests();
  const plainroot_toolkit_file_chooser_basename_v1 file = {
      static_cast<uint32_t>(
          sizeof(plainroot_toolkit_file_chooser_basename_v1)),
      "../escape", 9U};
  plainroot_toolkit_file_chooser_save_files_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title_utf8 = "invalid";
  options.title_length = 7U;
  options.files = &file;
  options.file_count = 1U;
  return require(plainroot_toolkit_window_show_save_files_v1(
                     fixture.window, &options, completed, &completion) ==
                     PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
                 "SaveFiles rejects path traversal in supplied names") &&
         require(portal.requests() == previous_requests,
                 "invalid SaveFiles input never reaches the portal");
}

bool test_explicit_cancel(MockPortal &portal) {
  Fixture fixture;
  Completion completion;
  const unsigned int previous_requests = portal.requests();
  const unsigned int previous_closes = portal.closes();
  if (!require(show(fixture, completion, "cancel") ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "cancellable chooser request starts") ||
      !require(wait_for_open_call(fixture, portal, previous_requests + 1U),
               "portal request becomes active before cancellation"))
    return false;
  if (!require(plainroot_toolkit_window_cancel_file_chooser_v1(
                   fixture.window) == PLAINROOT_TOOLKIT_RESULT_OK,
               "explicit cancellation succeeds") ||
      !require(completion.calls == 1U &&
                   completion.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED,
               "explicit cancellation reports cancelled once"))
    return false;
  return require(portal.wait_for_closes(previous_closes + 1U),
                 "explicit cancellation closes the portal request");
}

bool test_portal_restart(MockPortal &portal) {
  Fixture fixture;
  Completion interrupted;
  const auto expected_requests = portal.requests() + 1;
  if (!require(show(fixture, interrupted, "cancel") == PLAINROOT_TOOLKIT_RESULT_OK &&
               wait_for_open_call(fixture, portal, expected_requests),
               "chooser waits for a response from the original portal")) return false;

  portal.stop();
  MockPortal replacement;
  if (!require(replacement.start(), "replacement portal acquired its bus name") ||
      !require(pump_until(fixture, [&] { return interrupted.calls != 0; }) &&
               interrupted.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED &&
               !interrupted.error.empty(), "losing the portal completes the pending chooser")) return false;

  Completion retry;
  return require(show(fixture, retry, "accept") == PLAINROOT_TOOLKIT_RESULT_OK &&
                 pump_until(fixture, [&] { return retry.calls != 0; }) &&
                 retry.result == PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED &&
                 interrupted.calls == 1, "the same window can open a chooser on the replacement portal");
}

bool test_window_teardown(MockPortal &portal) {
  Fixture fixture;
  Completion completion;
  const unsigned int previous_requests = portal.requests();
  const unsigned int previous_closes = portal.closes();
  if (!require(show(fixture, completion, "teardown") ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "teardown chooser request starts") ||
      !require(wait_for_open_call(fixture, portal, previous_requests + 1U),
               "portal request is active before window teardown"))
    return false;
  fixture.application.windows.clear();
  fixture.window = nullptr;
  if (!require(completion.calls == 0U,
               "window teardown suppresses the completion callback"))
    return false;
  return require(portal.wait_for_closes(previous_closes + 1U),
                 "window teardown closes the portal request");
}

bool test_window_close_cancels_chooser(MockPortal &portal) {
  Fixture fixture;
  Completion completion;
  const unsigned int previous_requests = portal.requests();
  const unsigned int previous_closes = portal.closes();
  if (!require(show(fixture, completion, "parent-close") ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "chooser request starts before the parent close event") ||
      !require(wait_for_open_call(fixture, portal, previous_requests + 1U),
               "portal request is active before parent close"))
    return false;

  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED;
  event.window_id = fixture.window->id;
  std::array<char, 256> error{};
  if (!require(plainroot::toolkit::process_event(
                   &fixture.application, event, error.data(), error.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_OK,
               "Wayland close event reaches the toolkit close-event path") ||
      !require(fixture.window->closed && fixture.window->close_deferred,
               "accepted parent close defers child window teardown"))
    return false;

  plainroot::toolkit::finalize_deferred_closes(&fixture.application);
  return require(completion.calls == 1U &&
                     completion.result ==
                         PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED,
                 "closing the parent cancels the active chooser once") &&
         require(portal.wait_for_closes(previous_closes + 1U),
                 "closing the parent closes the portal request");
}

} // namespace

plainroot_toolkit_application::~plainroot_toolkit_application() {
  if (main_context != nullptr) {
    g_main_context_unref(reinterpret_cast<GMainContext *>(main_context));
    main_context = nullptr;
  }
}

plainroot_toolkit_window::~plainroot_toolkit_window() {
  plainroot::toolkit::dismiss_active_file_chooser(this, false);
}

namespace plainroot::toolkit {

bool profile_enabled() { return false; }

void set_error(char *buffer, size_t size, const char *message) {
  if (buffer == nullptr || size == 0U) return;
  std::snprintf(buffer, size, "%s", message == nullptr ? "" : message);
}

bool on_owner_thread(const plainroot_toolkit_application *application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}

void dispatch_settings(plainroot_toolkit_application *) {}
void finalize_deferred_closes(plainroot_toolkit_application *application) {
  if (application == nullptr) return;
  for (const auto &window : application->windows) {
    if (window == nullptr || !window->close_deferred) continue;
    window->close_deferred = false;
    plainroot::toolkit::dismiss_active_file_chooser(window.get(), true);
  }
}
plainroot_toolkit_result_v1 run_posted_tasks(
    plainroot_toolkit_application *, char *, size_t) noexcept {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window *, char *, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
plainroot_toolkit_result_v1 initialize_window_renderer(
    plainroot_toolkit_window *, char *, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
plainroot_toolkit_result_v1 prepare_window_renderer_surfaces(
    plainroot_toolkit_window *, char *, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
plainroot_toolkit_result_v1 refresh_window_ui(
    plainroot_toolkit_window *, char *, size_t) {
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
void notify_window_resize(plainroot_toolkit_window *) {}
void navigation_host_on_resize(plainroot_toolkit_navigation_host *, uint32_t) {}
bool invoke_shortcut(plainroot_toolkit_application *, plainroot_toolkit_window *,
                     uint32_t, uint32_t, bool, uint32_t) {
  return false;
}

} // namespace plainroot::toolkit

extern "C" int plainroot_wayland_display_dispatch_with_fds_v1(
    plainroot_wayland_display *, plainroot_wayland_poll_fd_v1 *additional_fds,
    size_t additional_fd_count, int timeout_milliseconds, char *, size_t) {
  std::vector<pollfd> descriptors;
  descriptors.reserve(additional_fd_count);
  for (size_t index = 0; index < additional_fd_count; ++index) {
    auto &source = additional_fds[index];
    source.revents = 0U;
    pollfd descriptor{};
    descriptor.fd = source.fd;
    if ((source.events & PLAINROOT_WAYLAND_POLL_READABLE) != 0U)
      descriptor.events |= POLLIN;
    if ((source.events & PLAINROOT_WAYLAND_POLL_WRITABLE) != 0U)
      descriptor.events |= POLLOUT;
    if ((source.events & PLAINROOT_WAYLAND_POLL_PRIORITY) != 0U)
      descriptor.events |= POLLPRI;
    descriptors.push_back(descriptor);
  }

  int result;
  do {
    result = poll(descriptors.data(), descriptors.size(), timeout_milliseconds);
  } while (result < 0 && errno == EINTR);
  if (result < 0) return 0;

  for (size_t index = 0; index < descriptors.size(); ++index) {
    const auto events = descriptors[index].revents;
    auto &destination = additional_fds[index].revents;
    if ((events & POLLIN) != 0) destination |= PLAINROOT_WAYLAND_POLL_READABLE;
    if ((events & POLLOUT) != 0) destination |= PLAINROOT_WAYLAND_POLL_WRITABLE;
    if ((events & POLLPRI) != 0) destination |= PLAINROOT_WAYLAND_POLL_PRIORITY;
    if ((events & POLLERR) != 0) destination |= PLAINROOT_WAYLAND_POLL_ERROR;
    if ((events & POLLHUP) != 0) destination |= PLAINROOT_WAYLAND_POLL_HANGUP;
    if ((events & POLLNVAL) != 0) destination |= PLAINROOT_WAYLAND_POLL_INVALID;
  }
  return 1;
}

extern "C" int plainroot_wayland_display_next_event(
    plainroot_wayland_display *, plainroot_wayland_event_v1 *event) {
  if (queued_wayland_events.empty()) return 0;
  *event = queued_wayland_events.front();
  queued_wayland_events.pop_front();
  return 1;
}

extern "C" int plainroot_wayland_display_next_presentation_feedback_v1(
    plainroot_wayland_display *,
    plainroot_wayland_presentation_feedback_v1 *) {
  return 0;
}

int main() {
  MockPortal portal;
  if (!portal.start()) {
    std::cerr << "FAIL: start mock portal: " << portal.startup_error << '\n';
    return 1;
  }
  return test_accept(portal) && test_extended_file_chooser(portal) &&
                 test_extended_chooser_cancellation(portal) &&
                 test_extended_chooser_rejects_invalid_filter_index(portal) &&
                 test_portal_dismissal(portal) &&
                 test_portal_focus_restore(portal) &&
                 test_save_files(portal) &&
                 test_save_files_rejects_paths(portal) &&
                 test_explicit_cancel(portal) &&
                 test_window_close_cancels_chooser(portal) &&
                 test_window_teardown(portal) && test_portal_restart(portal)
             ? 0
             : 1;
}

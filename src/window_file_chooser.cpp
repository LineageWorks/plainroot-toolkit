#include "internal.hpp"

#include <glib.h>
#include <plainroot/settings/client.h>
#include <systemd/sd-bus.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <memory>
#include <new>
#include <poll.h>
#include <string>
#include <string_view>
#include <vector>

namespace {

using ChooserState = plainroot_toolkit_file_chooser_state;
using ChooserStateRef = std::shared_ptr<ChooserState>;

constexpr const char *kPortalName = "org.freedesktop.portal.Desktop";
constexpr const char *kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char *kChooserInterface = "org.freedesktop.portal.FileChooser";
constexpr const char *kRequestInterface = "org.freedesktop.portal.Request";
// Match GDBus' default timeout used by the previous implementation.
constexpr uint64_t kCallTimeoutUsec = 25'000'000U;

struct OwnedSelection {
  std::string uri;
  std::string local_path;
};

struct OwnedFilterPattern {
  uint32_t type = PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB;
  std::string value;
};

struct OwnedFilter {
  std::string name;
  std::vector<OwnedFilterPattern> patterns;
};

struct OwnedChoiceValue {
  std::string id;
  std::string value;
};

struct PortalResponse {
  uint32_t response = 2U;
  bool has_error = false;
  bool has_uris = false;
  bool has_current_filter = false;
  bool has_writable = false;
  bool writable = false;
  std::string error;
  std::string uri;
  std::vector<OwnedSelection> uris;
  OwnedFilter current_filter;
  std::vector<OwnedChoiceValue> choices;
};

struct QueuedFailure {
  ChooserStateRef state;
  std::string message;
};

struct ChooserBusSource {
  GSource source;
  sd_bus *bus = nullptr;
  ChooserState *state = nullptr;
  gpointer fd_tag = nullptr;
  GIOCondition poll_events = static_cast<GIOCondition>(0);
  gint64 deadline_usec = -1;
};

bool valid_utf8(const char *value, uint32_t length, bool required,
                uint32_t maximum = 4096U) {
  if (length > maximum || (required && length == 0U) ||
      (length != 0U &&
       (value == nullptr || std::memchr(value, '\0', length) != nullptr)))
    return false;
  return length == 0U || g_utf8_validate(value, length, nullptr);
}

bool valid_portal_text(const char *value, bool required) {
  if (value == nullptr) return false;
  const size_t length = std::strlen(value);
  return length <= 4096U &&
         valid_utf8(value, static_cast<uint32_t>(length), required);
}

bool same_text(const char *left, uint32_t left_length,
               const char *right, uint32_t right_length) {
  return left_length == right_length &&
         (left_length == 0U ||
          std::memcmp(left, right, left_length) == 0);
}

bool valid_native_path(const char *path, uint32_t length) {
  return length == 0U ||
         (path != nullptr && length <= 65535U && path[0] == '/' &&
          std::memchr(path, '\0', length) == nullptr);
}

bool valid_basename(const char *name, uint32_t length) {
  if (length == 0U) return true;
  const std::string_view value(name, length);
  return value != "." && value != ".." &&
         value.find('/') == std::string_view::npos;
}

bool valid_save_files_basename(const char *name, uint32_t length) {
  if (name == nullptr || length == 0U ||
      length > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_BASENAME_BYTES ||
      std::memchr(name, '\0', length) != nullptr)
    return false;
  const std::string_view value(name, length);
  return value != "." && value != ".." &&
         value.find('/') == std::string_view::npos;
}

std::string make_handle_token() {
  gchar *uuid = g_uuid_string_random();
  if (uuid == nullptr) return {};
  std::string token;
  token.reserve(32U);
  for (const char *position = uuid; *position != '\0'; ++position)
    if (*position != '-') token.push_back(*position);
  g_free(uuid);
  return token;
}

std::string request_path_for(sd_bus *connection, const std::string &token) {
  const char *unique_name = nullptr;
  if (connection == nullptr || token.empty() ||
      sd_bus_get_unique_name(connection, &unique_name) < 0 ||
      unique_name == nullptr)
    return {};
  std::string sender(unique_name);
  std::replace(sender.begin(), sender.end(), ':', '_');
  std::replace(sender.begin(), sender.end(), '.', '_');
  return std::string(kPortalPath) + "/request/" + sender + "/" + token;
}

bool matches_request_path(const char *path, const ChooserState &state) {
  if (path == nullptr || state.handle_token.empty()) return false;
  if (!state.request_path.empty() && state.request_path == path) return true;
  const std::string suffix = "/" + state.handle_token;
  const std::string_view candidate(path);
  return candidate.size() >= suffix.size() &&
         candidate.substr(candidate.size() - suffix.size()) == suffix;
}

int append_string_option(sd_bus_message *message, const char *key,
                         const char *value) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", key);
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT, "s");
  if (result >= 0) result = sd_bus_message_append(message, "s", value);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_boolean_option(sd_bus_message *message, const char *key,
                          int value) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", key);
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT, "b");
  if (result >= 0) result = sd_bus_message_append(message, "b", value);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_folder_option(sd_bus_message *message, const std::string &folder) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", "current_folder");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT, "ay");
  if (result >= 0) {
    std::vector<char> bytes(folder.begin(), folder.end());
    bytes.push_back('\0');
    result = sd_bus_message_append_array(message, 'y', bytes.data(), bytes.size());
  }
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_save_files_option(sd_bus_message *message,
                             const ChooserState &state) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", "files");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT,
                                           "aay");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY, "ay");
  for (const auto &name : state.save_files) {
    if (result < 0) break;
    std::vector<char> bytes(name.begin(), name.end());
    bytes.push_back('\0');
    result = sd_bus_message_append_array(message, 'y', bytes.data(),
                                         bytes.size());
  }
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_filters_option(sd_bus_message *message, const ChooserState &state) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", "filters");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT,
                                          "a(sa(us))");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                          "(sa(us))");
  for (const auto &filter : state.filters) {
    if (result < 0) break;
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT,
                                           "sa(us)");
    if (result >= 0)
      result = sd_bus_message_append(message, "s", filter.name.c_str());
    if (result >= 0)
      result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                             "(us)");
    for (const auto &pattern : filter.patterns) {
      if (result < 0) break;
      result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT, "us");
      if (result >= 0)
        result = sd_bus_message_append(message, "u", pattern.type);
      if (result >= 0)
        result = sd_bus_message_append(message, "s", pattern.value.c_str());
      if (result >= 0) result = sd_bus_message_close_container(message);
    }
    if (result >= 0) result = sd_bus_message_close_container(message);
    if (result >= 0) result = sd_bus_message_close_container(message);
  }
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_current_filter_option(sd_bus_message *message,
                                 const ChooserState &state) {
  if (state.initial_filter_index >= state.filters.size()) return -EINVAL;
  const auto &filter = state.filters[state.initial_filter_index];
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", "current_filter");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT,
                                           "(sa(us))");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT,
                                           "sa(us)");
  if (result >= 0)
    result = sd_bus_message_append(message, "s", filter.name.c_str());
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY, "(us)");
  for (const auto &pattern : filter.patterns) {
    if (result < 0) break;
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT, "us");
    if (result >= 0) result = sd_bus_message_append(message, "u", pattern.type);
    if (result >= 0)
      result = sd_bus_message_append(message, "s", pattern.value.c_str());
    if (result >= 0) result = sd_bus_message_close_container(message);
  }
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_choices_option(sd_bus_message *message, const ChooserState &state) {
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_DICT_ENTRY,
                                             "sv");
  if (result >= 0) result = sd_bus_message_append(message, "s", "choices");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_VARIANT,
                                           "a(ssa(ss)s)");
  if (result >= 0)
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                           "(ssa(ss)s)");
  for (const auto &choice : state.choices) {
    if (result < 0) break;
    result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT,
                                           "ssa(ss)s");
    if (result >= 0)
      result = sd_bus_message_append(message, "ss", choice.id.c_str(),
                                     choice.label.c_str());
    if (result >= 0)
      result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY, "(ss)");
    for (const auto &option : choice.options) {
      if (result < 0) break;
      result = sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT, "ss");
      if (result >= 0)
        result = sd_bus_message_append(message, "ss", option.value.c_str(),
                                       option.label.c_str());
      if (result >= 0) result = sd_bus_message_close_container(message);
    }
    if (result >= 0) result = sd_bus_message_close_container(message);
    if (result >= 0)
      result = sd_bus_message_append(message, "s", choice.initial_value.c_str());
    if (result >= 0) result = sd_bus_message_close_container(message);
  }
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  if (result >= 0) result = sd_bus_message_close_container(message);
  return result;
}

int append_options(sd_bus_message *message, const ChooserState &state,
                   const char **failed_option) {
  if (failed_option != nullptr) *failed_option = "options";
  int result = sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                             "{sv}");
  if (result >= 0) {
    if (failed_option != nullptr) *failed_option = "handle_token";
    result = append_string_option(message, "handle_token",
                                 state.handle_token.c_str());
  }
  if (result >= 0) {
    if (failed_option != nullptr) *failed_option = "modal";
    result = append_boolean_option(message, "modal", 1);
  }
  if (result >= 0 &&
      state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES) {
    if (failed_option != nullptr) *failed_option = "multiple";
    result = append_boolean_option(message, "multiple",
                                   state.allow_multiple != 0U);
  }
  if (result >= 0 &&
      state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER) {
    if (failed_option != nullptr) *failed_option = "directory";
    result = append_boolean_option(message, "directory", 1);
  }
  if (result >= 0 && !state.accept_label.empty()) {
    if (failed_option != nullptr) *failed_option = "accept_label";
    result = append_string_option(message, "accept_label",
                                  state.accept_label.c_str());
  }
  if (result >= 0 && !state.initial_folder.empty()) {
    if (failed_option != nullptr) *failed_option = "current_folder";
    result = append_folder_option(message, state.initial_folder);
  }
  if (result >= 0 &&
      state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
      !state.suggested_name.empty()) {
    if (failed_option != nullptr) *failed_option = "current_name";
    result = append_string_option(message, "current_name",
                                  state.suggested_name.c_str());
  }
  if (result >= 0 &&
      state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES) {
    if (failed_option != nullptr) *failed_option = "files";
    result = append_save_files_option(message, state);
  }
  if (result >= 0 && !state.filters.empty()) {
    if (failed_option != nullptr) *failed_option = "filters";
    result = append_filters_option(message, state);
  }
  if (result >= 0 &&
      state.initial_filter_index !=
          PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER) {
    if (failed_option != nullptr) *failed_option = "current_filter";
    result = append_current_filter_option(message, state);
  }
  if (result >= 0 && !state.choices.empty()) {
    if (failed_option != nullptr) *failed_option = "choices";
    result = append_choices_option(message, state);
  }
  if (result >= 0) {
    if (failed_option != nullptr) *failed_option = "options";
    result = sd_bus_message_close_container(message);
  }
  if (result >= 0 && failed_option != nullptr) *failed_option = nullptr;
  return result;
}

int new_method_call(sd_bus *bus, const char *destination, const char *path,
                    const char *interface, const char *method,
                    sd_bus_message **request) {
  if (bus == nullptr || request == nullptr) return -EINVAL;
  *request = nullptr;
  return sd_bus_message_new_method_call(bus, request, destination, path,
                                        interface, method);
}

void destroy_state_ref(void *user_data) {
  delete static_cast<ChooserStateRef *>(user_data);
}

void release_call_slot(ChooserState &state, sd_bus_slot **slot) {
  if (slot == nullptr || *slot == nullptr) return;
  sd_bus_slot *owned = *slot;
  *slot = nullptr;
  if (state.pending_calls > 0U) --state.pending_calls;
  sd_bus_slot_unref(owned);
}

void clear_portal_slots(ChooserState &state) {
  sd_bus_slot *response = state.response_subscription;
  state.response_subscription = nullptr;
  sd_bus_slot_unref(response);
  release_call_slot(state, &state.open_call_slot);
  state.pending_calls = 0U;
}

void register_pending_close(ChooserState &state) noexcept {
  auto *application = state.application;
  if (application == nullptr || state.pending_close_registered) return;
  state.pending_close_next = application->pending_file_chooser_close_head;
  application->pending_file_chooser_close_head = &state;
  state.pending_close_registered = true;
}

void unregister_pending_close(ChooserState &state) noexcept {
  auto *application = state.application;
  if (application == nullptr || !state.pending_close_registered) return;
  auto **cursor = &application->pending_file_chooser_close_head;
  while (*cursor != nullptr && *cursor != &state)
    cursor = &(*cursor)->pending_close_next;
  if (*cursor == &state) *cursor = state.pending_close_next;
  state.pending_close_next = nullptr;
  state.pending_close_registered = false;
}

void stop_bus_source(ChooserState &state) noexcept {
  auto *source = reinterpret_cast<GSource *>(state.bus_source);
  state.bus_source = nullptr;
  if (source != nullptr) g_source_destroy(source);
}

void discard_pending_close_message(ChooserState &state) noexcept {
  sd_bus_message *message = state.close_message_pending;
  state.close_message_pending = nullptr;
  sd_bus_message_unref(message);
}

bool send_pending_close_message(ChooserState &state) noexcept {
  if (state.close_message_pending == nullptr) return true;
  const int result = sd_bus_send(state.connection,
                                 state.close_message_pending, nullptr);
  if (result >= 0) {
    discard_pending_close_message(state);
    return true;
  }
  if (result == -EAGAIN || result == -ENOBUFS) return false;
  state.bus_failed = true;
  discard_pending_close_message(state);
  return false;
}

void complete_chooser(const ChooserStateRef &state_ref,
                      plainroot_toolkit_file_chooser_result_v1 result,
                      const std::vector<OwnedSelection> &owned,
                      const char *error_message, bool close_request = false,
                      const PortalResponse *portal_response = nullptr);

void close_portal_request(const ChooserStateRef &state) {
  if (state == nullptr || state->connection == nullptr ||
      state->request_path.empty() || state->bus_failed)
    return;
  sd_bus_message *request = nullptr;
  int result = new_method_call(state->connection, kPortalName,
                               state->request_path.c_str(), kRequestInterface,
                               "Close", &request);
  if (result < 0) return;
  // Do not wait for a Close reply. sd_bus_send() writes to the transport when
  // possible and otherwise leaves output queued for the GLib source to drain.
  result = sd_bus_message_set_expect_reply(request, 0);
  if (result < 0) {
    sd_bus_message_unref(request);
    return;
  }
  result = sd_bus_send(state->connection, request, nullptr);
  if (result == -EAGAIN || result == -ENOBUFS) {
    state->close_message_pending = request;
  } else {
    sd_bus_message_unref(request);
    if (result < 0) {
      state->bus_failed = true;
      return;
    }
  }
  state->close_pending_send = state->close_message_pending != nullptr;
  const int events = sd_bus_get_events(state->connection);
  if (events < 0) {
    state->bus_failed = true;
    return;
  }
  state->close_pending_send = state->close_pending_send ||
                              (events & POLLOUT) != 0;
}

void complete_chooser(const ChooserStateRef &state_ref,
                      plainroot_toolkit_file_chooser_result_v1 result,
                      const std::vector<OwnedSelection> &owned,
                      const char *error_message, bool close_request,
                      const PortalResponse *portal_response) {
  const ChooserStateRef state = state_ref;
  if (state == nullptr || state->finished) return;
  state->finished = true;

  // Queue Request.Close while this still owns its session-bus connection. A
  // no-reply send avoids retaining chooser state for a method callback that
  // the application loop may never dispatch during shutdown.
  if (close_request) {
    close_portal_request(state);
    if (state->close_pending_send) register_pending_close(*state);
  }
  sd_bus_slot *response = state->response_subscription;
  state->response_subscription = nullptr;
  sd_bus_slot_unref(response);
  // Cancelling an OpenFile/SaveFile reply does not cancel the already-created
  // portal request; Request.Close above uses the token-derived request path.
  release_call_slot(*state, &state->open_call_slot);
  if (state->pending_calls == 0U && !state->close_pending_send) {
    unregister_pending_close(*state);
    stop_bus_source(*state);
  }

  auto *const window = state->window;
  auto callback = state->completed;
  auto callback_v2 = state->completed_v2;
  void *const callback_data = state->user_data;
  const bool notify = state->notify;
  state->window = nullptr;
  state->completed = nullptr;
  state->completed_v2 = nullptr;
  state->user_data = nullptr;
  state->notify = false;
  if (window != nullptr && window->active_file_chooser.get() == state.get())
    window->active_file_chooser.reset();
  if (!notify || (callback == nullptr && callback_v2 == nullptr) ||
      window == nullptr)
    return;

  std::vector<plainroot_toolkit_file_selection_v1> selections;
  try {
    selections.reserve(owned.size());
    for (const auto &item : owned) {
      plainroot_toolkit_file_selection_v1 selection{};
      selection.uri_utf8 = item.uri.c_str();
      selection.local_path_bytes =
          item.local_path.empty() ? nullptr : item.local_path.c_str();
      selection.local_path_length =
          static_cast<uint32_t>(item.local_path.size());
      selections.push_back(selection);
    }
  } catch (...) {
    if (callback_v2 != nullptr)
      callback_v2(callback_data, window,
                  PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, nullptr,
                  "Unable to allocate the file selection result.");
    else
      callback(callback_data, window, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED,
               nullptr, 0U, "Unable to allocate the file selection result.");
    return;
  }
  if (callback_v2 == nullptr) {
    callback(callback_data, window, result,
             selections.empty() ? nullptr : selections.data(),
             static_cast<uint32_t>(selections.size()), error_message);
    return;
  }
  if (result != PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED ||
      portal_response == nullptr) {
    callback_v2(callback_data, window, result, nullptr, error_message);
    return;
  }

  try {
    std::vector<plainroot_toolkit_file_chooser_filter_pattern_v2>
        current_filter_patterns;
    plainroot_toolkit_file_chooser_selected_filter_v2 current_filter{};
    if (portal_response->has_current_filter) {
      current_filter_patterns.reserve(
          portal_response->current_filter.patterns.size());
      for (const auto &pattern : portal_response->current_filter.patterns) {
        plainroot_toolkit_file_chooser_filter_pattern_v2 value{};
        value.struct_size = sizeof(value);
        value.type = pattern.type;
        value.value_utf8 = pattern.value.c_str();
        value.value_length = static_cast<uint32_t>(pattern.value.size());
        current_filter_patterns.push_back(value);
      }
      current_filter.struct_size = sizeof(current_filter);
      current_filter.name_utf8 = portal_response->current_filter.name.c_str();
      current_filter.name_length = static_cast<uint32_t>(
          portal_response->current_filter.name.size());
      current_filter.patterns = current_filter_patterns.empty()
          ? nullptr : current_filter_patterns.data();
      current_filter.pattern_count = static_cast<uint32_t>(
          current_filter_patterns.size());
    }

    std::vector<plainroot_toolkit_file_chooser_choice_value_v2> choices;
    choices.reserve(portal_response->choices.size());
    for (const auto &choice : portal_response->choices) {
      plainroot_toolkit_file_chooser_choice_value_v2 value{};
      value.id_utf8 = choice.id.c_str();
      value.id_length = static_cast<uint32_t>(choice.id.size());
      value.value_utf8 = choice.value.c_str();
      value.value_length = static_cast<uint32_t>(choice.value.size());
      choices.push_back(value);
    }

    plainroot_toolkit_file_chooser_response_v2 response{};
    response.struct_size = sizeof(response);
    response.selections = selections.empty() ? nullptr : selections.data();
    response.selection_count = static_cast<uint32_t>(selections.size());
    response.current_filter = portal_response->has_current_filter
        ? &current_filter : nullptr;
    response.choices = choices.empty() ? nullptr : choices.data();
    response.choice_count = static_cast<uint32_t>(choices.size());
    response.has_writable = portal_response->has_writable ? 1U : 0U;
    response.writable = portal_response->writable ? 1U : 0U;
    callback_v2(callback_data, window, result, &response, error_message);
  } catch (...) {
    callback_v2(callback_data, window, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED,
                nullptr, "Unable to allocate file chooser response metadata.");
  }
}

void queue_async_failure(const ChooserStateRef &state, const char *message) {
  auto *failure = new (std::nothrow) QueuedFailure;
  if (failure == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to start the file chooser request.");
    return;
  }
  try {
    failure->state = state;
    failure->message = message == nullptr
        ? "Unable to start the file chooser request." : message;
  } catch (...) {
    delete failure;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to start the file chooser request.");
    return;
  }
  GSource *idle = g_idle_source_new();
  if (idle == nullptr) {
    delete failure;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to start the file chooser request.");
    return;
  }
  g_source_set_callback(
      idle,
      [](gpointer data) -> gboolean {
        const auto *failure = static_cast<const QueuedFailure *>(data);
        complete_chooser(failure->state,
                         PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                         failure->message.c_str());
        return G_SOURCE_REMOVE;
      },
      failure, [](gpointer data) { delete static_cast<QueuedFailure *>(data); });
  GMainContext *context = state != nullptr && state->window != nullptr &&
                                  state->window->application != nullptr
      ? reinterpret_cast<GMainContext *>(state->window->application->main_context)
      : nullptr;
  if (context == nullptr || g_source_attach(idle, context) == 0U) {
    g_source_destroy(idle);
    g_source_unref(idle);
    return;
  }
  g_source_unref(idle);
}

GIOCondition poll_events_to_glib(int events) {
  GIOCondition condition =
      static_cast<GIOCondition>(G_IO_ERR | G_IO_HUP | G_IO_NVAL);
  if ((events & POLLIN) != 0)
    condition = static_cast<GIOCondition>(condition | G_IO_IN);
  if ((events & POLLOUT) != 0)
    condition = static_cast<GIOCondition>(condition | G_IO_OUT);
  if ((events & POLLPRI) != 0)
    condition = static_cast<GIOCondition>(condition | G_IO_PRI);
  return condition;
}

gboolean bus_source_prepare(GSource *source, gint *timeout_milliseconds) {
  auto *watch = reinterpret_cast<ChooserBusSource *>(source);
  *timeout_milliseconds = -1;
  watch->deadline_usec = -1;
  if (watch->bus == nullptr || watch->state == nullptr) return TRUE;
  if (watch->state->finished && watch->state->pending_calls == 0U &&
      !watch->state->close_pending_send)
    return TRUE;
  const int events = sd_bus_get_events(watch->bus);
  uint64_t deadline = UINT64_MAX;
  const int timeout_result = events < 0
      ? events : sd_bus_get_timeout(watch->bus, &deadline);
  if (events < 0 || timeout_result < 0) return TRUE;
  const int watched_events = watch->state->close_message_pending != nullptr
      ? events | POLLOUT : events;
  const GIOCondition poll_events = poll_events_to_glib(watched_events);
  if (poll_events != watch->poll_events) {
    g_source_modify_unix_fd(source, watch->fd_tag, poll_events);
    watch->poll_events = poll_events;
  }
  if (deadline != UINT64_MAX) {
    const gint64 now = g_get_monotonic_time();
    watch->deadline_usec = deadline > static_cast<uint64_t>(G_MAXINT64)
        ? G_MAXINT64 : static_cast<gint64>(deadline);
    if (watch->deadline_usec <= now) return TRUE;
    const uint64_t remaining =
        static_cast<uint64_t>(watch->deadline_usec - now);
    const uint64_t milliseconds = (remaining + 999U) / 1000U;
    *timeout_milliseconds = milliseconds > static_cast<uint64_t>(G_MAXINT)
        ? G_MAXINT : static_cast<gint>(milliseconds);
  }
  return FALSE;
}

gboolean bus_source_check(GSource *source) {
  auto *watch = reinterpret_cast<ChooserBusSource *>(source);
  const GIOCondition condition = g_source_query_unix_fd(source, watch->fd_tag);
  if ((condition & (G_IO_IN | G_IO_OUT | G_IO_PRI | G_IO_ERR | G_IO_HUP |
                    G_IO_NVAL)) != 0)
    return TRUE;
  return watch->deadline_usec >= 0 &&
         g_get_monotonic_time() >= watch->deadline_usec;
}

gboolean bus_source_dispatch(GSource *, GSourceFunc callback,
                             gpointer user_data) {
  return callback == nullptr ? G_SOURCE_CONTINUE : callback(user_data);
}

GSourceFuncs bus_source_functions = {
  .prepare = bus_source_prepare,
  .check = bus_source_check,
  .dispatch = bus_source_dispatch,
  .finalize = nullptr,
  .closure_callback = nullptr,
  .closure_marshal = nullptr,
};

int process_bus(ChooserState &state) {
  int result;
  do {
    result = sd_bus_process(state.connection, nullptr);
  } while (result > 0 || result == -EINTR);
  return result;
}

int bus_source_ready(gpointer user_data) {
  const auto state = *static_cast<ChooserStateRef *>(user_data);
  if (state == nullptr) return G_SOURCE_REMOVE;
  if (state->finished && state->pending_calls == 0U &&
      !state->close_pending_send) {
    unregister_pending_close(*state);
    stop_bus_source(*state);
    return G_SOURCE_REMOVE;
  }
  if (state->connection == nullptr || state->bus_failed) {
    state->close_pending_send = false;
    discard_pending_close_message(*state);
    unregister_pending_close(*state);
    stop_bus_source(*state);
    return G_SOURCE_REMOVE;
  }
  const int result = process_bus(*state);
  if (result < 0) {
    state->bus_failed = true;
    if (!state->finished) {
      const char *message = std::strerror(-result);
      complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                       message);
    }
    clear_portal_slots(*state);
    state->close_pending_send = false;
    discard_pending_close_message(*state);
    unregister_pending_close(*state);
    stop_bus_source(*state);
    return G_SOURCE_REMOVE;
  }
  if (state->close_message_pending != nullptr)
    (void)send_pending_close_message(*state);
  if (state->bus_failed) {
    clear_portal_slots(*state);
    state->close_pending_send = false;
    discard_pending_close_message(*state);
    unregister_pending_close(*state);
    stop_bus_source(*state);
    return G_SOURCE_REMOVE;
  }
  if (state->close_pending_send) {
    const int events = sd_bus_get_events(state->connection);
    if (events < 0) {
      state->bus_failed = true;
      clear_portal_slots(*state);
      state->close_pending_send = false;
      discard_pending_close_message(*state);
      unregister_pending_close(*state);
      stop_bus_source(*state);
      return G_SOURCE_REMOVE;
    }
    state->close_pending_send = (events & POLLOUT) != 0;
    if (state->close_message_pending != nullptr)
      state->close_pending_send = true;
    if (!state->close_pending_send) unregister_pending_close(*state);
  }
  if (!state->finished || state->pending_calls != 0U ||
      state->close_pending_send)
    return G_SOURCE_CONTINUE;
  unregister_pending_close(*state);
  stop_bus_source(*state);
  return G_SOURCE_REMOVE;
}

bool attach_bus_source(const ChooserStateRef &state) {
  if (state == nullptr || state->connection == nullptr ||
      state->window == nullptr || state->window->application == nullptr)
    return false;
  const int fd = sd_bus_get_fd(state->connection);
  if (fd < 0) return false;
  auto *watch = reinterpret_cast<ChooserBusSource *>(
      g_source_new(&bus_source_functions, sizeof(ChooserBusSource)));
  if (watch == nullptr) return false;
  watch->bus = state->connection;
  watch->state = state.get();
  watch->poll_events =
      static_cast<GIOCondition>(G_IO_IN | G_IO_ERR | G_IO_HUP | G_IO_NVAL);
  watch->deadline_usec = -1;
  watch->fd_tag = g_source_add_unix_fd(
      reinterpret_cast<GSource *>(watch), fd,
      watch->poll_events);
  auto *state_ref = new (std::nothrow) ChooserStateRef(state);
  if (state_ref == nullptr) {
    g_source_unref(reinterpret_cast<GSource *>(watch));
    return false;
  }
  g_source_set_callback(reinterpret_cast<GSource *>(watch), bus_source_ready,
                        state_ref, destroy_state_ref);
  g_source_set_name(reinterpret_cast<GSource *>(watch),
                    "plainroot-toolkit-file-chooser-sd-bus");
  auto *context = reinterpret_cast<GMainContext *>(
      state->window->application->main_context);
  if (context == nullptr ||
      g_source_attach(reinterpret_cast<GSource *>(watch), context) == 0U) {
    g_source_destroy(reinterpret_cast<GSource *>(watch));
    g_source_unref(reinterpret_cast<GSource *>(watch));
    return false;
  }
  state->bus_source = reinterpret_cast<_GSource *>(watch);
  // The context owns the source from here. Its callback data owns the state;
  // the state does not own the source, so no source/state reference cycle forms.
  g_source_unref(reinterpret_cast<GSource *>(watch));
  return true;
}

void collect_uri(const char *uri, std::vector<OwnedSelection> &selections);

void collect_uri(const char *uri, std::vector<OwnedSelection> &selections) {
  if (uri == nullptr || *uri == '\0') return;
  OwnedSelection selection;
  selection.uri = uri;
  const char *scheme = g_uri_peek_scheme(uri);
  if (scheme != nullptr && g_ascii_strcasecmp(scheme, "file") == 0) {
    GError *error = nullptr;
    GUri *parsed = g_uri_parse(uri, G_URI_FLAGS_ENCODED_PATH, &error);
    if (parsed != nullptr) {
      const char *host = g_uri_get_host(parsed);
      const char *encoded_path = g_uri_get_path(parsed);
      const bool local_host = host == nullptr || *host == '\0' ||
                              g_ascii_strcasecmp(host, "localhost") == 0;
      bool has_encoded_nul = false;
      if (encoded_path != nullptr) {
        const size_t path_length = std::strlen(encoded_path);
        for (size_t index = 0; index + 2U < path_length; ++index) {
          if (encoded_path[index] == '%' && encoded_path[index + 1U] == '0' &&
              encoded_path[index + 2U] == '0') {
            has_encoded_nul = true;
            break;
          }
        }
      }
      const bool plain_file_uri = g_uri_get_userinfo(parsed) == nullptr &&
          g_uri_get_port(parsed) == -1 && g_uri_get_query(parsed) == nullptr &&
          g_uri_get_fragment(parsed) == nullptr;
      if (local_host && plain_file_uri && encoded_path != nullptr &&
          encoded_path[0] == '/' && !has_encoded_nul) {
        gchar *path = g_uri_unescape_string(encoded_path, nullptr);
        if (path != nullptr && path[0] == '/') selection.local_path = path;
        g_free(path);
      }
      g_uri_unref(parsed);
    }
    g_clear_error(&error);
  }
  selections.push_back(std::move(selection));
}

bool read_filter_struct(sd_bus_message *message, OwnedFilter &filter) {
  if (sd_bus_message_enter_container(message, SD_BUS_TYPE_STRUCT,
                                     "sa(us)") <= 0)
    return false;
  const char *name = nullptr;
  if (sd_bus_message_read(message, "s", &name) <= 0 || name == nullptr ||
      !valid_portal_text(name, true))
    return false;
  filter.name = name;
  if (sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "(us)") <= 0)
    return false;
  int result = 0;
  while ((result = sd_bus_message_enter_container(
              message, SD_BUS_TYPE_STRUCT, "us")) > 0) {
    uint32_t type = 0U;
    const char *value = nullptr;
    if (filter.patterns.size() >= 256U ||
        sd_bus_message_read(message, "us", &type, &value) <= 0 ||
        type > PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE ||
        !valid_portal_text(value, true) ||
        sd_bus_message_exit_container(message) < 0)
      return false;
    filter.patterns.push_back({type, value});
  }
  return result >= 0 && sd_bus_message_exit_container(message) >= 0 &&
         sd_bus_message_exit_container(message) >= 0;
}

bool read_current_filter(sd_bus_message *message, PortalResponse &response) {
  if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT,
                                     "(sa(us))") <= 0)
    return false;
  if (!read_filter_struct(message, response.current_filter) ||
      sd_bus_message_exit_container(message) < 0)
    return false;
  response.has_current_filter = true;
  return true;
}

bool read_choice_values(sd_bus_message *message, PortalResponse &response) {
  if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, "a(ss)") <= 0 ||
      sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "(ss)") <= 0)
    return false;
  int result = 0;
  while ((result = sd_bus_message_enter_container(
              message, SD_BUS_TYPE_STRUCT, "ss")) > 0) {
    const char *id = nullptr;
    const char *value = nullptr;
    if (response.choices.size() >= PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICES ||
        sd_bus_message_read(message, "ss", &id, &value) <= 0 || id == nullptr ||
        !valid_portal_text(id, true) || !valid_portal_text(value, false) ||
        sd_bus_message_exit_container(message) < 0)
      return false;
    for (const auto &existing : response.choices)
      if (existing.id == id) return false;
    response.choices.push_back({id, value});
  }
  if (result < 0 || sd_bus_message_exit_container(message) < 0 ||
      sd_bus_message_exit_container(message) < 0)
    return false;
  return true;
}

bool read_response_dictionary(sd_bus_message *message,
                              PortalResponse &response) {
  int result = sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY,
                                              "{sv}");
  if (result <= 0) return result == 0;
  while ((result = sd_bus_message_enter_container(
              message, SD_BUS_TYPE_DICT_ENTRY, "sv")) > 0) {
    const char *key = nullptr;
    if (sd_bus_message_read(message, "s", &key) <= 0 || key == nullptr) {
      (void)sd_bus_message_skip(message, "v");
      (void)sd_bus_message_exit_container(message);
      continue;
    }
    char type = 0;
    const char *contents = nullptr;
    if (sd_bus_message_peek_type(message, &type, &contents) <= 0 ||
        type != SD_BUS_TYPE_VARIANT || contents == nullptr) {
      (void)sd_bus_message_skip(message, "v");
      (void)sd_bus_message_exit_container(message);
      continue;
    }
    if (std::strcmp(key, "error") == 0 && std::strcmp(contents, "s") == 0) {
      const char *value = nullptr;
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, "s") <= 0)
        return false;
      result = sd_bus_message_read(message, "s", &value);
      if (result <= 0 || value == nullptr) return false;
      response.error = value;
      response.has_error = true;
      (void)sd_bus_message_exit_container(message);
    } else if (std::strcmp(key, "uri") == 0 &&
               std::strcmp(contents, "s") == 0) {
      const char *value = nullptr;
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, "s") <= 0)
        return false;
      result = sd_bus_message_read(message, "s", &value);
      if (result <= 0 || value == nullptr) return false;
      response.uri = value;
      (void)sd_bus_message_exit_container(message);
    } else if (std::strcmp(key, "uris") == 0 &&
               std::strcmp(contents, "as") == 0) {
      response.has_uris = true;
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, "as") <= 0)
        return false;
      result = sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "s");
      if (result < 0) return false;
      const char *uri = nullptr;
      while ((result = sd_bus_message_read(message, "s", &uri)) > 0)
        collect_uri(uri, response.uris);
      if (result < 0) return false;
      (void)sd_bus_message_exit_container(message);
      (void)sd_bus_message_exit_container(message);
    } else if (std::strcmp(key, "current_filter") == 0 &&
               std::strcmp(contents, "(sa(us))") == 0) {
      if (!read_current_filter(message, response)) return false;
    } else if (std::strcmp(key, "choices") == 0 &&
               std::strcmp(contents, "a(ss)") == 0) {
      if (!read_choice_values(message, response)) return false;
    } else if (std::strcmp(key, "writable") == 0 &&
               std::strcmp(contents, "b") == 0) {
      int writable = 0;
      if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, "b") <= 0 ||
          sd_bus_message_read(message, "b", &writable) <= 0 ||
          sd_bus_message_exit_container(message) < 0)
        return false;
      response.has_writable = true;
      response.writable = writable != 0;
    } else {
      (void)sd_bus_message_skip(message, "v");
    }
    (void)sd_bus_message_exit_container(message);
  }
  if (result < 0) return false;
  return sd_bus_message_exit_container(message) >= 0;
}

void handle_response(const ChooserStateRef &state, sd_bus_message *message) {
  PortalResponse response;
  const int result = sd_bus_message_read(message, "u", &response.response);
  if (result <= 0 || !read_response_dictionary(message, response)) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned a malformed response.");
    return;
  }
  if (response.response == 1U || response.response == 2U) {
    if (response.response == 2U && response.has_error) {
      complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                       response.error.c_str());
      return;
    }
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {},
                     nullptr);
    return;
  }
  if (response.response != 0U) {
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        response.has_error
            ? response.error.c_str()
            : "The desktop portal could not complete the request.");
    return;
  }
  std::vector<OwnedSelection> selections = std::move(response.uris);
  if (!response.has_uris && !response.uri.empty())
    collect_uri(response.uri.c_str(), selections);
  if (selections.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned no selected URI.");
    return;
  }
  complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED, selections,
                   nullptr, false, &response);
}

int response_received(sd_bus_message *message, void *user_data,
                      sd_bus_error *) {
  const ChooserStateRef state = *static_cast<ChooserStateRef *>(user_data);
  if (state == nullptr || state->finished ||
      !matches_request_path(sd_bus_message_get_path(message), *state))
    return 0;
  try {
    handle_response(state, message);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to process the portal response.");
  }
  return 0;
}

int open_call_finished(sd_bus_message *message, void *user_data,
                       sd_bus_error *) {
  const ChooserStateRef state = *static_cast<ChooserStateRef *>(user_data);
  if (state == nullptr) return 0;
  release_call_slot(*state, &state->open_call_slot);
  if (state->finished) return 0;
  if (const sd_bus_error *error = sd_bus_message_get_error(message)) {
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        error->message == nullptr
            ? "The desktop portal did not accept the file chooser request."
            : error->message);
    return 0;
  }
  const char *actual_path = nullptr;
  if (sd_bus_message_read(message, "o", &actual_path) <= 0 ||
      actual_path == nullptr || !matches_request_path(actual_path, *state)) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned an invalid request path.",
                     true);
    return 0;
  }
  try {
    state->request_path = actual_path;
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to store the portal request identifier.", true);
  }
  return 0;
}

void begin_portal_call(const ChooserStateRef &state) {
  state->handle_token = make_handle_token();
  if (state->handle_token.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to create the portal request token.");
    return;
  }
  state->request_path = request_path_for(state->connection,
                                         state->handle_token);
  if (state->request_path.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to identify the portal request.");
    return;
  }

  std::string parent;
  std::array<char, 512> parent_handle{};
  size_t parent_length = 0;
  if (state->window != nullptr && state->window->wayland_window != nullptr &&
      plainroot_wayland_window_get_exported_handle_v1(
          state->window->wayland_window, parent_handle.data(),
          parent_handle.size(), &parent_length) != 0) {
    parent = "wayland:";
    parent.append(parent_handle.data(), parent_length);
  }
  const char *method =
      state->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE
          ? "SaveFile"
          : (state->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES
                 ? "SaveFiles"
                 : "OpenFile");
  sd_bus_message *request = nullptr;
  int result = new_method_call(state->connection, kPortalName, kPortalPath,
                               kChooserInterface, method, &request);
  if (result >= 0)
    result = sd_bus_message_append(request, "ss", parent.c_str(),
                                   state->title.c_str());
  const char *failed_option = "parent/title";
  if (result >= 0) result = append_options(request, *state, &failed_option);
  if (result < 0) {
    sd_bus_message_unref(request);
    const char *detail = std::strerror(-result);
    std::string error = "Unable to encode the portal request";
    if (failed_option != nullptr) {
      error.append(" option '");
      error.append(failed_option);
      error.push_back('\'');
    }
    if (detail != nullptr) {
      error.append(": ");
      error.append(detail);
    }
    error.push_back('.');
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     error.c_str());
    return;
  }
  auto *holder = new (std::nothrow) ChooserStateRef(state);
  if (holder == nullptr) {
    sd_bus_message_unref(request);
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal request.", true);
    return;
  }
  ++state->pending_calls;
  result = sd_bus_call_async(state->connection, &state->open_call_slot,
                             request, open_call_finished, holder,
                             kCallTimeoutUsec);
  sd_bus_message_unref(request);
  if (result < 0) {
    if (state->pending_calls > 0U) --state->pending_calls;
    sd_bus_slot_unref(state->open_call_slot);
    state->open_call_slot = nullptr;
    delete holder;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to send the portal request.", true);
    return;
  }
  result = sd_bus_slot_set_destroy_callback(state->open_call_slot,
                                            destroy_state_ref);
  if (result < 0) {
    release_call_slot(*state, &state->open_call_slot);
    delete holder;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to track the portal request.", true);
  }
}


int portal_match_installed(sd_bus_message *message, void *user_data,
                           sd_bus_error *) {
  const ChooserStateRef state = *static_cast<ChooserStateRef *>(user_data);
  if (state == nullptr || state->finished) return 0;
  if (const sd_bus_error *error = sd_bus_message_get_error(message)) {
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        error->message == nullptr
            ? "Unable to listen for the portal response."
            : error->message);
    return 0;
  }
  try {
    begin_portal_call(state);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to prepare the portal request.", true);
  }
  return 0;
}

void start_portal_request(const ChooserStateRef &state) {
  int result = sd_bus_open_user(&state->connection);
  if (result < 0) {
    queue_async_failure(state, std::strerror(-result));
    return;
  }
  result = sd_bus_set_method_call_timeout(state->connection,
                                          kCallTimeoutUsec);
  if (result >= 0) result = sd_bus_set_exit_on_disconnect(state->connection, 0);
  if (result < 0) {
    queue_async_failure(state, std::strerror(-result));
    return;
  }
  if (!attach_bus_source(state)) {
    queue_async_failure(state,
                        "Unable to monitor the session bus for portal replies.");
    return;
  }

  static const char match[] =
      "type='signal',sender='org.freedesktop.portal.Desktop',"
      "interface='org.freedesktop.portal.Request',member='Response',"
      "path_namespace='/org/freedesktop/portal/desktop/request'";
  auto *holder = new (std::nothrow) ChooserStateRef(state);
  if (holder == nullptr) {
    queue_async_failure(state, "Unable to allocate the portal request.");
    return;
  }
  result = sd_bus_add_match_async(state->connection,
                                  &state->response_subscription, match,
                                  response_received, portal_match_installed,
                                  holder);
  if (result < 0) {
    sd_bus_slot_unref(state->response_subscription);
    state->response_subscription = nullptr;
    delete holder;
    queue_async_failure(state,
                        "Unable to subscribe to the portal response.");
    return;
  }
  result = sd_bus_slot_set_destroy_callback(state->response_subscription,
                                            destroy_state_ref);
  if (result < 0) {
    sd_bus_slot_unref(state->response_subscription);
    state->response_subscription = nullptr;
    delete holder;
    queue_async_failure(state,
                        "Unable to track the portal response subscription.");
  }
}

void copy_options_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_options_v1 &options) {
  state.mode = options.mode;
  state.title.assign(options.title_utf8, options.title_length);
  if (options.accept_label_length != 0U)
    state.accept_label.assign(options.accept_label_utf8,
                              options.accept_label_length);
  if (options.initial_folder_length != 0U)
    state.initial_folder.assign(options.initial_folder_bytes,
                                options.initial_folder_length);
  if (options.suggested_name_length != 0U)
    state.suggested_name.assign(options.suggested_name_utf8,
                                options.suggested_name_length);
  state.allow_multiple = options.allow_multiple;
  state.filters.reserve(options.filter_count);
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &source = options.filters[index];
    ChooserState::Filter filter;
    filter.name.assign(source.name_utf8, source.name_length);
    filter.patterns.reserve(source.pattern_count);
    for (uint32_t pattern = 0; pattern < source.pattern_count; ++pattern)
      filter.patterns.push_back(
          {PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB,
           source.patterns_utf8[pattern]});
    state.filters.push_back(std::move(filter));
  }
}

bool valid_file_chooser_base_options(
    const plainroot_toolkit_file_chooser_options_v1 &options) {
  if (options.struct_size < sizeof(options) ||
      !valid_utf8(options.title_utf8, options.title_length, true) ||
      !valid_utf8(options.accept_label_utf8, options.accept_label_length,
                  false) ||
      !valid_native_path(options.initial_folder_bytes,
                         options.initial_folder_length) ||
      options.allow_multiple > 1U ||
      options.filter_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTERS ||
      (options.filter_count != 0U && options.filters == nullptr) ||
      options.mode < PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES ||
      options.mode > PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE ||
      (options.allow_multiple != 0U &&
       options.mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES) ||
      (options.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       (!valid_utf8(options.suggested_name_utf8,
                    options.suggested_name_length, false) ||
        !valid_basename(options.suggested_name_utf8,
                        options.suggested_name_length))) ||
      (options.mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       options.suggested_name_length != 0U))
    return false;

  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &filter = options.filters[index];
    if (filter.struct_size < sizeof(filter) ||
        !valid_utf8(filter.name_utf8, filter.name_length, true, 512U) ||
        filter.pattern_count == 0U ||
        filter.pattern_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTER_PATTERNS ||
        filter.patterns_utf8 == nullptr)
      return false;
    for (uint32_t pattern = 0; pattern < filter.pattern_count; ++pattern) {
      const char *value = filter.patterns_utf8[pattern];
      if (value == nullptr || *value == '\0' || std::strlen(value) > 4096U ||
          !g_utf8_validate(value, -1, nullptr))
        return false;
    }
  }
  return true;
}

bool valid_file_chooser_v2_options(
    const plainroot_toolkit_file_chooser_options_v2 &options) {
  if (options.struct_size < sizeof(options) || options.base_options == nullptr ||
      !valid_file_chooser_base_options(*options.base_options) ||
      options.base_options->filter_count != 0U ||
      options.base_options->filters != nullptr ||
      options.filter_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTERS ||
      (options.filter_count != 0U && options.filters == nullptr) ||
      options.choice_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICES ||
      (options.choice_count != 0U && options.choices == nullptr))
    return false;
  if (options.initial_filter_index !=
          PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER &&
      options.initial_filter_index >= options.filter_count)
    return false;
  if (options.filter_count == 0U &&
      options.initial_filter_index !=
          PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER)
    return false;

  uint32_t total_patterns = 0U;
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &filter = options.filters[index];
    if (filter.struct_size < sizeof(filter) ||
        !valid_utf8(filter.name_utf8, filter.name_length, true, 512U) ||
        filter.pattern_count == 0U ||
        filter.pattern_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTER_PATTERNS ||
        filter.patterns == nullptr ||
        filter.pattern_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_FILTER_PATTERNS -
                total_patterns)
      return false;
    total_patterns += filter.pattern_count;
    for (uint32_t pattern_index = 0;
         pattern_index < filter.pattern_count; ++pattern_index) {
      const auto &pattern = filter.patterns[pattern_index];
      if (pattern.struct_size < sizeof(pattern) ||
          pattern.type > PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE ||
          !valid_utf8(pattern.value_utf8, pattern.value_length, true))
        return false;
    }
  }

  uint32_t total_options = 0U;
  for (uint32_t index = 0; index < options.choice_count; ++index) {
    const auto &choice = options.choices[index];
    if (choice.struct_size < sizeof(choice) ||
        !valid_utf8(choice.id_utf8, choice.id_length, true) ||
        !valid_utf8(choice.label_utf8, choice.label_length, true) ||
        !valid_utf8(choice.initial_value_utf8, choice.initial_value_length,
                    false) ||
        choice.option_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICE_OPTIONS ||
        choice.option_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_CHOICE_OPTIONS -
                total_options ||
        (choice.option_count != 0U && choice.options == nullptr))
      return false;
    for (uint32_t previous = 0; previous < index; ++previous) {
      const auto &other = options.choices[previous];
      if (same_text(choice.id_utf8, choice.id_length,
                    other.id_utf8, other.id_length))
        return false;
    }
    total_options += choice.option_count;

    bool initial_value_found = choice.initial_value_length == 0U;
    for (uint32_t option_index = 0; option_index < choice.option_count;
         ++option_index) {
      const auto &option = choice.options[option_index];
      if (option.struct_size < sizeof(option) ||
          !valid_utf8(option.value_utf8, option.value_length, true) ||
          !valid_utf8(option.label_utf8, option.label_length, true))
        return false;
      if (same_text(choice.initial_value_utf8, choice.initial_value_length,
                    option.value_utf8, option.value_length))
        initial_value_found = true;
      for (uint32_t previous = 0; previous < option_index; ++previous) {
        const auto &other = choice.options[previous];
        if (same_text(option.value_utf8, option.value_length,
                      other.value_utf8, other.value_length))
          return false;
      }
    }
    if (choice.option_count == 0U) {
      const std::string_view initial(choice.initial_value_utf8 == nullptr
                                         ? ""
                                         : choice.initial_value_utf8,
                                     choice.initial_value_length);
      if (!initial.empty() && initial != "true" && initial != "false")
        return false;
    } else if (!initial_value_found) {
      return false;
    }
  }
  return true;
}

void copy_options_v2_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_options_v2 &options) {
  copy_options_to_state(state, *options.base_options);
  state.filters.clear();
  state.filters.reserve(options.filter_count);
  state.initial_filter_index = options.initial_filter_index;
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &source = options.filters[index];
    ChooserState::Filter filter;
    filter.name.assign(source.name_utf8, source.name_length);
    filter.patterns.reserve(source.pattern_count);
    for (uint32_t pattern_index = 0;
         pattern_index < source.pattern_count; ++pattern_index) {
      const auto &pattern = source.patterns[pattern_index];
      filter.patterns.push_back(
          {pattern.type,
           std::string(pattern.value_utf8, pattern.value_length)});
    }
    state.filters.push_back(std::move(filter));
  }
  state.choices.reserve(options.choice_count);
  for (uint32_t index = 0; index < options.choice_count; ++index) {
    const auto &source = options.choices[index];
    ChooserState::Choice choice;
    choice.id.assign(source.id_utf8, source.id_length);
    choice.label.assign(source.label_utf8, source.label_length);
    if (source.initial_value_length != 0U)
      choice.initial_value.assign(source.initial_value_utf8,
                                  source.initial_value_length);
    choice.options.reserve(source.option_count);
    for (uint32_t option_index = 0; option_index < source.option_count;
         ++option_index) {
      const auto &option = source.options[option_index];
      choice.options.push_back(
          {std::string(option.value_utf8, option.value_length),
           std::string(option.label_utf8, option.label_length)});
    }
    state.choices.push_back(std::move(choice));
  }
}

void copy_save_files_options_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_save_files_options_v1 &options) {
  state.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES;
  state.title.assign(options.title_utf8, options.title_length);
  if (options.accept_label_length != 0U)
    state.accept_label.assign(options.accept_label_utf8,
                              options.accept_label_length);
  if (options.initial_folder_length != 0U)
    state.initial_folder.assign(options.initial_folder_bytes,
                                options.initial_folder_length);
  state.save_files.reserve(options.file_count);
  for (uint32_t index = 0; index < options.file_count; ++index) {
    const auto &file = options.files[index];
    state.save_files.emplace_back(file.bytes, file.length);
  }
}

} // namespace

namespace plainroot::toolkit {

void finish_file_chooser_closes(
    plainroot_toolkit_application *application) {
  if (application == nullptr) return;

  // Window destruction queues Request.Close without waiting. Give sd-bus a
  // bounded number of nonblocking opportunities to drain it before the shared
  // GLib context is released.
  while (application->pending_file_chooser_close_head != nullptr) {
    auto *state = application->pending_file_chooser_close_head;
    unregister_pending_close(*state);
    for (unsigned int attempt = 0U;
         attempt < 16U && state->connection != nullptr && !state->bus_failed;
         ++attempt) {
      const int processed = sd_bus_process(state->connection, nullptr);
      if (processed == -EINTR) continue;
      if (processed < 0) {
        state->bus_failed = true;
        break;
      }
      if (state->close_message_pending != nullptr)
        (void)send_pending_close_message(*state);
      if (state->bus_failed) break;
      const int events = sd_bus_get_events(state->connection);
      if (events < 0) {
        state->bus_failed = true;
        break;
      }
      state->close_pending_send = state->close_message_pending != nullptr ||
                                  (events & POLLOUT) != 0;
      if (!state->close_pending_send || processed == 0) break;
    }
    state->close_pending_send = false;
    discard_pending_close_message(*state);
    stop_bus_source(*state);
  }
}

} // namespace plainroot::toolkit

plainroot_toolkit_file_chooser_state::~plainroot_toolkit_file_chooser_state() {
  sd_bus_message *close_message = close_message_pending;
  close_message_pending = nullptr;
  sd_bus_message_unref(close_message);
  sd_bus_slot *response = response_subscription;
  response_subscription = nullptr;
  sd_bus_slot_unref(response);
  sd_bus_slot *open_call = open_call_slot;
  open_call_slot = nullptr;
  sd_bus_slot_unref(open_call);
  pending_calls = 0U;
  if (connection != nullptr) {
    sd_bus_close(connection);
    sd_bus_unref(connection);
    connection = nullptr;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr ||
      completed == nullptr || !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_file_chooser_base_options(*options))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed = completed;
    state->user_data = user_data;
    copy_options_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v2(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v2 *options,
    plainroot_toolkit_file_chooser_completed_v2_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr || completed == nullptr ||
      !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_file_chooser_v2_options(*options))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed_v2 = completed;
    state->user_data = user_data;
    copy_options_v2_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_save_files_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_save_files_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr || options->struct_size < sizeof(*options) ||
      completed == nullptr || !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_utf8(options->title_utf8, options->title_length, true) ||
      !valid_utf8(options->accept_label_utf8, options->accept_label_length,
                  false) ||
      !valid_native_path(options->initial_folder_bytes,
                         options->initial_folder_length) ||
      options->file_count == 0U ||
      options->file_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_SAVE_FILES ||
      options->files == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  for (uint32_t index = 0; index < options->file_count; ++index) {
    const auto &file = options->files[index];
    if (file.struct_size < sizeof(file) ||
        !valid_save_files_basename(file.bytes, file.length))
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed = completed;
    state->user_data = user_data;
    copy_save_files_options_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_cancel_file_chooser_v1(
    plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->active_file_chooser == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  complete_chooser(window->active_file_chooser,
                   PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {}, nullptr, true);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

namespace plainroot::toolkit {

void dismiss_active_file_chooser(plainroot_toolkit_window *window,
                                 bool notify) {
  if (window == nullptr || window->active_file_chooser == nullptr) return;
  const auto state = window->active_file_chooser;
  state->notify = notify;
  complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {}, nullptr,
                   true);
}

} // namespace plainroot::toolkit

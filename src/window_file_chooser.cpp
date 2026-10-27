#include "internal.hpp"

#include <gio/gio.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <new>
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

struct OwnedSelection {
  std::string uri;
  std::string local_path;
};

bool valid_utf8(const char *value, uint32_t length, bool required,
                uint32_t maximum = 4096U) {
  if (length > maximum || (required && length == 0U) ||
      (length != 0U && value == nullptr))
    return false;
  return length == 0U || g_utf8_validate(value, length, nullptr);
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

std::string request_path_for(GDBusConnection *connection,
                             const std::string &token) {
  const char *unique_name = g_dbus_connection_get_unique_name(connection);
  if (unique_name == nullptr || token.empty()) return {};
  std::string sender(unique_name);
  std::replace(sender.begin(), sender.end(), ':', '_');
  std::replace(sender.begin(), sender.end(), '.', '_');
  return std::string(kPortalPath) + "/request/" + sender + "/" + token;
}

GVariant *make_options_variant(const ChooserState &state) {
  GVariantBuilder dictionary;
  g_variant_builder_init(&dictionary, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add(&dictionary, "{sv}", "handle_token",
                        g_variant_new_string(state.handle_token.c_str()));
  g_variant_builder_add(&dictionary, "{sv}", "modal",
                        g_variant_new_boolean(TRUE));
  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES) {
    g_variant_builder_add(&dictionary, "{sv}", "multiple",
                          g_variant_new_boolean(state.allow_multiple != 0U));
  } else if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER) {
    g_variant_builder_add(&dictionary, "{sv}", "directory",
                          g_variant_new_boolean(TRUE));
  }
  if (!state.accept_label.empty()) {
    g_variant_builder_add(&dictionary, "{sv}", "accept_label",
                          g_variant_new_string(state.accept_label.c_str()));
  }
  if (!state.initial_folder.empty()) {
    std::vector<char> folder(state.initial_folder.begin(),
                             state.initial_folder.end());
    folder.push_back('\0');
    GVariant *bytes = g_variant_new_fixed_array(
        G_VARIANT_TYPE_BYTE, folder.data(), folder.size(), sizeof(guint8));
    g_variant_builder_add(&dictionary, "{sv}", "current_folder", bytes);
  }
  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
      !state.suggested_name.empty()) {
    g_variant_builder_add(&dictionary, "{sv}", "current_name",
                          g_variant_new_string(state.suggested_name.c_str()));
  }
  if (!state.filters.empty()) {
    GVariantBuilder filters;
    g_variant_builder_init(&filters, G_VARIANT_TYPE("a(sa(us))"));
    for (const auto &filter : state.filters) {
      GVariantBuilder patterns;
      g_variant_builder_init(&patterns, G_VARIANT_TYPE("a(us)"));
      for (const auto &pattern : filter.patterns)
        g_variant_builder_add(&patterns, "(us)", 0U, pattern.c_str());
      g_variant_builder_add(&filters, "(s@a(us))", filter.name.c_str(),
                            g_variant_builder_end(&patterns));
    }
    g_variant_builder_add(&dictionary, "{sv}", "filters",
                          g_variant_builder_end(&filters));
  }
  return g_variant_builder_end(&dictionary);
}

void complete_chooser(const ChooserStateRef &state,
                      plainroot_toolkit_file_chooser_result_v1 result,
                      const std::vector<OwnedSelection> &owned,
                      const char *error_message, bool close_request = false) {
  if (state == nullptr || state->finished) return;
  state->finished = true;

  if (close_request && state->connection != nullptr &&
      !state->request_path.empty()) {
    g_dbus_connection_call(state->connection, kPortalName,
                           state->request_path.c_str(), kRequestInterface,
                           "Close", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE,
                           -1, nullptr, nullptr, nullptr);
  }
  if (state->response_subscription != 0U && state->connection != nullptr) {
    g_dbus_connection_signal_unsubscribe(state->connection,
                                         state->response_subscription);
    state->response_subscription = 0U;
  }

  auto *const window = state->window;
  auto callback = state->completed;
  void *const callback_data = state->user_data;
  const bool notify = state->notify;
  state->window = nullptr;
  state->completed = nullptr;
  state->user_data = nullptr;
  state->notify = false;
  if (window != nullptr && window->active_file_chooser.get() == state.get())
    window->active_file_chooser.reset();
  if (!notify || callback == nullptr || window == nullptr) return;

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
    callback(callback_data, window, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED,
             nullptr, 0U, "Unable to allocate the file selection result.");
    return;
  }
  callback(callback_data, window, result,
           selections.empty() ? nullptr : selections.data(),
           static_cast<uint32_t>(selections.size()), error_message);
}

void collect_uri(const char *uri, std::vector<OwnedSelection> &selections) {
  if (uri == nullptr || *uri == '\0') return;
  OwnedSelection selection;
  selection.uri = uri;
  if (g_str_has_prefix(uri, "file:")) {
    gchar *hostname = nullptr;
    GError *error = nullptr;
    gchar *path = g_filename_from_uri(uri, &hostname, &error);
    const bool local_host = hostname == nullptr || *hostname == '\0' ||
                            g_ascii_strcasecmp(hostname, "localhost") == 0;
    if (path != nullptr && local_host) selection.local_path = path;
    g_free(path);
    g_free(hostname);
    g_clear_error(&error);
  }
  selections.push_back(std::move(selection));
}

void handle_response(const ChooserStateRef &state, GVariant *parameters) {
  guint32 response = 2U;
  GVariant *results = nullptr;
  g_variant_get(parameters, "(u@a{sv})", &response, &results);
  if (response == 1U || response == 2U) {
    const gchar *portal_error = nullptr;
    if (response == 2U &&
        g_variant_lookup(results, "error", "&s", &portal_error)) {
      complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                       portal_error);
      g_variant_unref(results);
      return;
    }
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {},
                     nullptr);
    g_variant_unref(results);
    return;
  }
  if (response != 0U) {
    const gchar *portal_error = nullptr;
    const bool has_error =
        g_variant_lookup(results, "error", "&s", &portal_error);
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        has_error ? portal_error
                  : "The desktop portal could not complete the request.");
    g_variant_unref(results);
    return;
  }

  std::vector<OwnedSelection> selections;
  try {
    if (GVariant *uris = g_variant_lookup_value(
            results, "uris", G_VARIANT_TYPE_STRING_ARRAY)) {
      GVariantIter iterator;
      const gchar *uri = nullptr;
      g_variant_iter_init(&iterator, uris);
      while (g_variant_iter_next(&iterator, "&s", &uri))
        collect_uri(uri, selections);
      g_variant_unref(uris);
    } else {
      const gchar *uri = nullptr;
      if (g_variant_lookup(results, "uri", "&s", &uri))
        collect_uri(uri, selections);
    }
  } catch (...) {
    g_variant_unref(results);
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the file selection result.");
    return;
  }
  g_variant_unref(results);
  if (selections.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned no selected URI.");
    return;
  }
  complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED, selections,
                   nullptr);
}

void response_received(GDBusConnection *, const gchar *, const gchar *path,
                       const gchar *, const gchar *, GVariant *parameters,
                       gpointer user_data) {
  const auto state = *static_cast<ChooserStateRef *>(user_data);
  if (state == nullptr || state->finished || path == nullptr) return;
  try {
    const std::string_view signal_path(path);
    const std::string token_suffix = "/" + state->handle_token;
    if (signal_path != state->request_path &&
        !signal_path.ends_with(token_suffix))
      return;
    handle_response(state, parameters);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to process the portal response.");
  }
}

void portal_call_finished(GObject *source, GAsyncResult *result,
                          gpointer user_data) {
  std::unique_ptr<ChooserStateRef> holder(
      static_cast<ChooserStateRef *>(user_data));
  const auto state = *holder;
  GError *error = nullptr;
  GVariant *reply = g_dbus_connection_call_finish(
      G_DBUS_CONNECTION(source), result, &error);
  if (state == nullptr || state->finished) {
    if (reply != nullptr) g_variant_unref(reply);
    g_clear_error(&error);
    return;
  }
  if (reply == nullptr) {
    const char *message = error == nullptr
        ? "The desktop portal did not accept the file chooser request."
        : error->message;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {}, message);
    g_clear_error(&error);
    return;
  }
  const gchar *actual_path = nullptr;
  g_variant_get(reply, "(&o)", &actual_path);
  try {
    if (actual_path != nullptr) state->request_path = actual_path;
  } catch (...) {
    g_variant_unref(reply);
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to store the portal request identifier.");
    return;
  }
  g_variant_unref(reply);
}

void begin_portal_call(const ChooserStateRef &state) {
  state->handle_token = make_handle_token();
  if (state->handle_token.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to create the portal request token.");
    return;
  }
  state->request_path = request_path_for(
      G_DBUS_CONNECTION(state->connection), state->handle_token);
  if (state->request_path.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to identify the portal request.");
    return;
  }

  auto *signal_ref = new (std::nothrow) ChooserStateRef(state);
  if (signal_ref == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal request.");
    return;
  }
  state->response_subscription = g_dbus_connection_signal_subscribe(
      G_DBUS_CONNECTION(state->connection), kPortalName, kRequestInterface,
      "Response", nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
      response_received, signal_ref,
      [](gpointer data) { delete static_cast<ChooserStateRef *>(data); });
  if (state->response_subscription == 0U) {
    delete signal_ref;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to listen for the portal response.");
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
  const char *method = state->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE
                           ? "SaveFile"
                           : "OpenFile";
  GVariant *parameters = g_variant_new(
      "(ss@a{sv})", parent.c_str(), state->title.c_str(),
      make_options_variant(*state));
  auto *call_ref = new (std::nothrow) ChooserStateRef(state);
  if (call_ref == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal request.", true);
    return;
  }
  g_dbus_connection_call(
      G_DBUS_CONNECTION(state->connection), kPortalName, kPortalPath,
      kChooserInterface, method, parameters, G_VARIANT_TYPE("(o)"),
      G_DBUS_CALL_FLAGS_NONE, -1, nullptr, portal_call_finished, call_ref);
}

void session_bus_ready(GObject *, GAsyncResult *result, gpointer user_data) {
  std::unique_ptr<ChooserStateRef> holder(
      static_cast<ChooserStateRef *>(user_data));
  const auto state = *holder;
  GError *error = nullptr;
  GDBusConnection *connection = g_bus_get_finish(result, &error);
  if (state == nullptr || state->finished || state->window == nullptr) {
    if (connection != nullptr) g_object_unref(connection);
    g_clear_error(&error);
    return;
  }
  if (connection == nullptr) {
    const char *message = error == nullptr
        ? "Unable to connect to the session bus for the file chooser."
        : error->message;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {}, message);
    g_clear_error(&error);
    return;
  }
  state->connection = connection;
  try {
    begin_portal_call(state);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to prepare the portal request.", true);
  }
  g_clear_error(&error);
}

void start_portal_request(const ChooserStateRef &state) {
  auto *bus_ref = new (std::nothrow) ChooserStateRef(state);
  if (bus_ref == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal request.");
    return;
  }
  g_bus_get(G_BUS_TYPE_SESSION, nullptr, session_bus_ready, bus_ref);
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
      filter.patterns.emplace_back(source.patterns_utf8[pattern]);
    state.filters.push_back(std::move(filter));
  }
}

} // namespace

plainroot_toolkit_file_chooser_state::~plainroot_toolkit_file_chooser_state() {
  if (response_subscription != 0U && connection != nullptr)
    g_dbus_connection_signal_unsubscribe(G_DBUS_CONNECTION(connection),
                                         response_subscription);
  if (connection != nullptr)
    g_object_unref(G_DBUS_CONNECTION(connection));
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v1 *options,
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
      options->allow_multiple > 1U || options->filter_count > 64U ||
      (options->filter_count != 0U && options->filters == nullptr) ||
      options->mode < PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES ||
      options->mode > PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE ||
      (options->allow_multiple != 0U &&
       options->mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES) ||
      (options->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       (!valid_utf8(options->suggested_name_utf8,
                    options->suggested_name_length, false) ||
        !valid_basename(options->suggested_name_utf8,
                        options->suggested_name_length))) ||
      (options->mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       options->suggested_name_length != 0U))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  for (uint32_t index = 0; index < options->filter_count; ++index) {
    const auto &filter = options->filters[index];
    if (filter.struct_size < sizeof(filter) ||
        !valid_utf8(filter.name_utf8, filter.name_length, true, 512U) ||
        filter.pattern_count == 0U || filter.pattern_count > 64U ||
        filter.patterns_utf8 == nullptr)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    for (uint32_t pattern = 0; pattern < filter.pattern_count; ++pattern) {
      const char *value = filter.patterns_utf8[pattern];
      if (value == nullptr || *value == '\0' || std::strlen(value) > 256U ||
          !g_utf8_validate(value, -1, nullptr))
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
  }

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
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

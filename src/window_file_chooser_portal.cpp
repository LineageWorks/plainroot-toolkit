#include "window_file_chooser_portal.hpp"

#include <gio/gio.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace plainroot::toolkit::file_chooser {
namespace {

using ChooserState = plainroot_toolkit_file_chooser_state;

constexpr const char *kPortalName = "org.freedesktop.portal.Desktop";
constexpr const char *kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char *kChooserInterface = "org.freedesktop.portal.FileChooser";
constexpr const char *kRequestInterface = "org.freedesktop.portal.Request";
constexpr int kPortalCallTimeoutMilliseconds = 25'000;
constexpr int kPortalCloseTimeoutMilliseconds = 1'000;

using VariantRef = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;
using ErrorRef = std::unique_ptr<GError, decltype(&g_error_free)>;

bool valid_portal_text(const char *value, bool required,
                       size_t maximum = 4096U) {
  if (value == nullptr) return false;
  const size_t length = std::strlen(value);
  return length <= maximum && (!required || length != 0U) &&
         g_utf8_validate(value, static_cast<gssize>(length), nullptr);
}

class ThreadDefaultContext final {
public:
  explicit ThreadDefaultContext(_GMainContext *opaque_context)
      : context_(reinterpret_cast<GMainContext *>(opaque_context)) {
    if (context_ == nullptr) return;
    g_main_context_push_thread_default(context_);
    pushed_ = true;
  }

  ~ThreadDefaultContext() {
    if (pushed_) g_main_context_pop_thread_default(context_);
  }

  ThreadDefaultContext(const ThreadDefaultContext &) = delete;
  ThreadDefaultContext &operator=(const ThreadDefaultContext &) = delete;

private:
  GMainContext *context_ = nullptr;
  bool pushed_ = false;
};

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
  const char *unique_name = connection == nullptr
      ? nullptr : g_dbus_connection_get_unique_name(connection);
  if (unique_name == nullptr || token.empty()) return {};
  std::string sender(unique_name);
  std::replace(sender.begin(), sender.end(), ':', '_');
  std::replace(sender.begin(), sender.end(), '.', '_');
  return std::string(kPortalPath) + "/request/" + sender + "/" + token;
}

bool matches_request_path(const char *path, const ChooserState &state) {
  return path != nullptr && !state.request_path.empty() &&
         state.request_path == path;
}

GVariant *build_filter_patterns(
    const std::vector<ChooserState::FilterPattern> &patterns) {
  GVariantBuilder builder;
  g_variant_builder_init(&builder, G_VARIANT_TYPE("a(us)"));
  for (const auto &pattern : patterns)
    g_variant_builder_add(&builder, "(us)", pattern.type,
                          pattern.value.c_str());
  return g_variant_builder_end(&builder);
}

GVariant *build_filter(const ChooserState::Filter &filter) {
  return g_variant_new("(s@a(us))", filter.name.c_str(),
                       build_filter_patterns(filter.patterns));
}

GVariant *build_options(const ChooserState &state) {
  GVariantBuilder options;
  g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add(&options, "{sv}", "handle_token",
                        g_variant_new_string(state.handle_token.c_str()));
  g_variant_builder_add(&options, "{sv}", "modal", g_variant_new_boolean(TRUE));

  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES)
    g_variant_builder_add(&options, "{sv}", "multiple",
                          g_variant_new_boolean(state.allow_multiple != 0U));
  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER)
    g_variant_builder_add(&options, "{sv}", "directory",
                          g_variant_new_boolean(TRUE));
  if (!state.accept_label.empty())
    g_variant_builder_add(&options, "{sv}", "accept_label",
                          g_variant_new_string(state.accept_label.c_str()));

  if (!state.initial_folder.empty()) {
    std::vector<guint8> folder(state.initial_folder.begin(),
                               state.initial_folder.end());
    folder.push_back(0U);
    g_variant_builder_add(
        &options, "{sv}", "current_folder",
        g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, folder.data(),
                                  folder.size(), sizeof(guint8)));
  }

  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
      !state.suggested_name.empty())
    g_variant_builder_add(&options, "{sv}", "current_name",
                          g_variant_new_string(state.suggested_name.c_str()));

  if (state.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES) {
    GVariantBuilder files;
    g_variant_builder_init(&files, G_VARIANT_TYPE("aay"));
    for (const auto &name : state.save_files) {
      std::vector<guint8> bytes(name.begin(), name.end());
      bytes.push_back(0U);
      g_variant_builder_add_value(
          &files, g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes.data(),
                                            bytes.size(), sizeof(guint8)));
    }
    g_variant_builder_add(&options, "{sv}", "files",
                          g_variant_builder_end(&files));
  }

  if (!state.filters.empty()) {
    GVariantBuilder filters;
    g_variant_builder_init(&filters, G_VARIANT_TYPE("a(sa(us))"));
    for (const auto &filter : state.filters)
      g_variant_builder_add_value(&filters, build_filter(filter));
    g_variant_builder_add(&options, "{sv}", "filters",
                          g_variant_builder_end(&filters));
  }

  if (state.initial_filter_index !=
      PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER) {
    if (state.initial_filter_index >= state.filters.size()) {
      g_variant_builder_clear(&options);
      return nullptr;
    }
    g_variant_builder_add(
        &options, "{sv}", "current_filter",
        build_filter(state.filters[state.initial_filter_index]));
  }

  if (!state.choices.empty()) {
    GVariantBuilder choices;
    g_variant_builder_init(&choices, G_VARIANT_TYPE("a(ssa(ss)s)"));
    for (const auto &choice : state.choices) {
      GVariantBuilder choice_options;
      g_variant_builder_init(&choice_options, G_VARIANT_TYPE("a(ss)"));
      for (const auto &option : choice.options)
        g_variant_builder_add(&choice_options, "(ss)", option.value.c_str(),
                              option.label.c_str());
      g_variant_builder_add(
          &choices, "(ss@a(ss)s)", choice.id.c_str(), choice.label.c_str(),
          g_variant_builder_end(&choice_options),
          choice.initial_value.c_str());
    }
    g_variant_builder_add(&options, "{sv}", "choices",
                          g_variant_builder_end(&choices));
  }

  return g_variant_builder_end(&options);
}

void collect_uri(const char *uri, std::vector<Selection> &selections) {
  if (uri == nullptr || *uri == '\0') return;
  Selection selection;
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

bool read_filter_variant(GVariant *value, Filter &filter) {
  if (value == nullptr ||
      !g_variant_is_of_type(value, G_VARIANT_TYPE("(sa(us))")))
    return false;
  const gchar *name = nullptr;
  GVariant *patterns_raw = nullptr;
  g_variant_get(value, "(&s@a(us))", &name, &patterns_raw);
  VariantRef patterns(patterns_raw, g_variant_unref);
  if (!valid_portal_text(name, true, 512U)) return false;
  filter.name = name;

  GVariantIter iterator;
  g_variant_iter_init(&iterator, patterns.get());
  guint32 type = 0U;
  const gchar *pattern = nullptr;
  while (g_variant_iter_next(&iterator, "(u&s)", &type, &pattern)) {
    if (filter.patterns.size() >= 256U ||
        type > PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE ||
        !valid_portal_text(pattern, true))
      return false;
    filter.patterns.push_back({type, pattern});
  }
  return true;
}

bool read_choice_values(GVariant *value, PortalResponse &response) {
  if (value == nullptr ||
      !g_variant_is_of_type(value, G_VARIANT_TYPE("a(ss)")))
    return false;
  GVariantIter iterator;
  g_variant_iter_init(&iterator, value);
  const gchar *id = nullptr;
  const gchar *choice_value = nullptr;
  while (g_variant_iter_next(&iterator, "(&s&s)", &id, &choice_value)) {
    if (response.choices.size() >= PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICES ||
        !valid_portal_text(id, true) ||
        !valid_portal_text(choice_value, false))
      return false;
    for (const auto &existing : response.choices)
      if (existing.id == id) return false;
    response.choices.push_back({id, choice_value});
  }
  return true;
}

void read_response_dictionary(GVariant *dictionary, PortalResponse &response) {
  VariantRef value(g_variant_lookup_value(dictionary, "error", nullptr),
                   g_variant_unref);
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE_STRING)) {
    response.error = g_variant_get_string(value.get(), nullptr);
    response.has_error = true;
  }

  value.reset(g_variant_lookup_value(dictionary, "uri", nullptr));
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE_STRING))
    response.uri = g_variant_get_string(value.get(), nullptr);

  value.reset(g_variant_lookup_value(dictionary, "uris", nullptr));
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE("as"))) {
    response.has_uris = true;
    GVariantIter iterator;
    g_variant_iter_init(&iterator, value.get());
    const gchar *uri = nullptr;
    while (g_variant_iter_next(&iterator, "&s", &uri))
      collect_uri(uri, response.uris);
  }

  value.reset(g_variant_lookup_value(dictionary, "current_filter", nullptr));
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE("(sa(us))"))) {
    if (!read_filter_variant(value.get(), response.current_filter))
      throw std::runtime_error("invalid current filter");
    response.has_current_filter = true;
  }

  value.reset(g_variant_lookup_value(dictionary, "choices", nullptr));
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE("a(ss)"))) {
    if (!read_choice_values(value.get(), response))
      throw std::runtime_error("invalid choice values");
  }

  value.reset(g_variant_lookup_value(dictionary, "writable", nullptr));
  if (value && g_variant_is_of_type(value.get(), G_VARIANT_TYPE_BOOLEAN)) {
    response.has_writable = true;
    response.writable = g_variant_get_boolean(value.get()) != FALSE;
  }
}

void handle_response(const StateRef &state, GVariant *parameters) {
  if (parameters == nullptr ||
      !g_variant_is_of_type(parameters, G_VARIANT_TYPE("(ua{sv})"))) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned a malformed response.");
    return;
  }

  PortalResponse response;
  GVariant *dictionary_raw = nullptr;
  g_variant_get(parameters, "(u@a{sv})", &response.response,
                &dictionary_raw);
  VariantRef dictionary(dictionary_raw, g_variant_unref);
  read_response_dictionary(dictionary.get(), response);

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

  std::vector<Selection> selections = std::move(response.uris);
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

void destroy_state_ref(gpointer data) {
  delete static_cast<StateRef *>(data);
}

void close_portal_request(const StateRef &state) {
  auto *connection = reinterpret_cast<GDBusConnection *>(state->connection);
  if (connection == nullptr || state->request_path.empty() ||
      g_dbus_connection_is_closed(connection))
    return;
  ThreadDefaultContext context(state->application == nullptr
      ? nullptr : state->application->main_context);
  g_dbus_connection_call(
      connection, kPortalName, state->request_path.c_str(), kRequestInterface,
      "Close", g_variant_new("()"), G_VARIANT_TYPE_UNIT,
      G_DBUS_CALL_FLAGS_NONE, kPortalCloseTimeoutMilliseconds, nullptr,
      nullptr, nullptr);
}

void clear_portal_callbacks(ChooserState &state) {
  auto *connection = reinterpret_cast<GDBusConnection *>(state.connection);
  if (connection == nullptr) return;
  if (state.response_subscription != 0U) {
    const guint subscription = state.response_subscription;
    state.response_subscription = 0U;
    g_dbus_connection_signal_unsubscribe(connection, subscription);
  }
  if (state.connection_closed_handler != 0U) {
    const gulong handler = state.connection_closed_handler;
    state.connection_closed_handler = 0U;
    if (g_signal_handler_is_connected(connection, handler))
      g_signal_handler_disconnect(connection, handler);
  }
}

void queue_async_failure(const StateRef &state, const char *message) {
  struct Failure {
    StateRef state;
    std::string message;
  };
  auto *failure = new (std::nothrow) Failure;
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
  auto *idle = g_idle_source_new();
  if (idle == nullptr) {
    delete failure;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to start the file chooser request.");
    return;
  }
  g_source_set_callback(
      idle,
      [](gpointer data) -> gboolean {
        const auto *failure = static_cast<const Failure *>(data);
        complete_chooser(failure->state,
                         PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                         failure->message.c_str());
        return G_SOURCE_REMOVE;
      },
      failure, [](gpointer data) { delete static_cast<Failure *>(data); });
  auto *context = state != nullptr && state->application != nullptr
      ? reinterpret_cast<GMainContext *>(state->application->main_context)
      : nullptr;
  if (context == nullptr || g_source_attach(idle, context) == 0U) {
    g_source_destroy(idle);
    g_source_unref(idle);
    return;
  }
  g_source_unref(idle);
}

void portal_response_received(GDBusConnection *, const gchar *,
                              const gchar *object_path, const gchar *,
                              const gchar *, GVariant *parameters,
                              gpointer data) {
  const auto state = *static_cast<StateRef *>(data);
  if (state == nullptr || state->finished ||
      !matches_request_path(object_path, *state))
    return;
  try {
    handle_response(state, parameters);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to process the portal response.");
  }
}

void portal_open_finished(GObject *source, GAsyncResult *result,
                          gpointer data) {
  const std::unique_ptr<StateRef> holder(static_cast<StateRef *>(data));
  const StateRef state = *holder;
  GError *raw_error = nullptr;
  VariantRef reply(
      g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result,
                                    &raw_error),
      g_variant_unref);
  ErrorRef error(raw_error, g_error_free);
  if (state == nullptr) return;
  state->open_call_pending = false;
  if (state->finished) return;
  if (!reply) {
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        error ? error->message
              : "The desktop portal did not accept the file chooser request.");
    return;
  }
  const gchar *actual_path = nullptr;
  g_variant_get(reply.get(), "(&o)", &actual_path);
  if (!matches_request_path(actual_path, *state)) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "The desktop portal returned an invalid request path.",
                     true);
    return;
  }
  try {
    state->request_path = actual_path;
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to store the portal request identifier.", true);
  }
}

void begin_portal_call(const StateRef &state) {
  auto *connection = reinterpret_cast<GDBusConnection *>(state->connection);
  state->handle_token = make_handle_token();
  if (state->handle_token.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to create the portal request token.");
    return;
  }
  state->request_path = request_path_for(connection, state->handle_token);
  if (state->request_path.empty()) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to identify the portal request.");
    return;
  }

  std::string parent;
  std::array<char, 512> parent_handle{};
  size_t parent_length = 0U;
  if (state->window != nullptr && state->window->wayland_window != nullptr &&
      plainroot_wayland_window_get_exported_handle_v1(
          state->window->wayland_window, parent_handle.data(),
          parent_handle.size(), &parent_length) != 0) {
    parent = "wayland:";
    parent.append(parent_handle.data(), parent_length);
  }

  auto *response_holder = new (std::nothrow) StateRef(state);
  if (response_holder == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal response listener.");
    return;
  }
  state->response_subscription = g_dbus_connection_signal_subscribe(
      connection, kPortalName, kRequestInterface, "Response",
      state->request_path.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
      portal_response_received, response_holder, destroy_state_ref);
  if (state->response_subscription == 0U) {
    delete response_holder;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to subscribe to the portal response.");
    return;
  }

  const char *method = state->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE
      ? "SaveFile"
      : (state->mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES
             ? "SaveFiles" : "OpenFile");
  GVariant *options = build_options(*state);
  if (options == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to encode the portal chooser options.");
    return;
  }

  auto *open_holder = new (std::nothrow) StateRef(state);
  if (open_holder == nullptr) {
    g_variant_unref(options);
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to allocate the portal request.");
    return;
  }
  VariantRef parameters(g_variant_new("(ss@a{sv})", parent.c_str(),
                                      state->title.c_str(), options),
                        g_variant_unref);
  state->open_call_pending = true;
  g_dbus_connection_call(
      connection, kPortalName, kPortalPath, kChooserInterface, method,
      parameters.get(), G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE,
      kPortalCallTimeoutMilliseconds,
      reinterpret_cast<GCancellable *>(state->cancellable),
      portal_open_finished, open_holder);
  // The method call takes its own reference to the parameters.
}

void connection_closed(GDBusConnection *, gboolean, GError *error,
                       gpointer data) {
  const auto state = *static_cast<StateRef *>(data);
  if (state == nullptr || state->finished) return;
  complete_chooser(
      state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
      error == nullptr ? "The session bus connection was closed."
                       : error->message);
}

void bus_ready(GObject *, GAsyncResult *result, gpointer data) {
  const std::unique_ptr<StateRef> holder(static_cast<StateRef *>(data));
  const StateRef state = *holder;
  GError *raw_error = nullptr;
  GDBusConnection *connection = g_bus_get_finish(result, &raw_error);
  ErrorRef error(raw_error, g_error_free);
  if (state == nullptr) {
    if (connection != nullptr) g_object_unref(connection);
    return;
  }
  if (state->finished) {
    if (connection != nullptr) g_object_unref(connection);
    return;
  }
  if (connection == nullptr) {
    complete_chooser(
        state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
        error ? error->message : "Unable to connect to the session bus.");
    return;
  }

  state->connection = reinterpret_cast<_GDBusConnection *>(connection);
  g_dbus_connection_set_exit_on_close(connection, FALSE);
  auto *closed_holder = new (std::nothrow) StateRef(state);
  if (closed_holder == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to monitor the session bus connection.");
    return;
  }
  state->connection_closed_handler = g_signal_connect_data(
      connection, "closed", G_CALLBACK(connection_closed), closed_holder,
      [](gpointer user_data, GClosure *) { delete static_cast<StateRef *>(user_data); },
      G_CONNECT_DEFAULT);
  if (state->connection_closed_handler == 0U) {
    delete closed_holder;
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to monitor the session bus connection.");
    return;
  }
  if (g_dbus_connection_is_closed(connection)) {
    connection_closed(connection, TRUE, nullptr, closed_holder);
    return;
  }

  try {
    ThreadDefaultContext context(state->application == nullptr
        ? nullptr : state->application->main_context);
    begin_portal_call(state);
  } catch (...) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to prepare the portal request.");
  }
}

} // namespace

void start_portal_request(const StateRef &state) {
  if (state == nullptr || state->window == nullptr ||
      state->window->application == nullptr) {
    complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_FAILED, {},
                     "Unable to start the file chooser request.");
    return;
  }
  state->cancellable = reinterpret_cast<_GCancellable *>(g_cancellable_new());
  if (state->cancellable == nullptr) {
    queue_async_failure(state, "Unable to create the portal request handle.");
    return;
  }
  auto *holder = new (std::nothrow) StateRef(state);
  if (holder == nullptr) {
    queue_async_failure(state, "Unable to allocate the portal request.");
    return;
  }
  auto *context = reinterpret_cast<GMainContext *>(
      state->application->main_context);
  if (context == nullptr) {
    delete holder;
    queue_async_failure(state, "The Toolkit event context is unavailable.");
    return;
  }
  ThreadDefaultContext thread_default(state->application->main_context);
  g_bus_get(G_BUS_TYPE_SESSION,
            reinterpret_cast<GCancellable *>(state->cancellable), bus_ready,
            holder);
}

void complete_chooser(const StateRef &state,
                      plainroot_toolkit_file_chooser_result_v1 result,
                      const std::vector<Selection> &owned,
                      const char *error_message, bool close_request,
                      const PortalResponse *portal_response) {
  if (state == nullptr || state->finished) return;
  state->finished = true;
  state->open_call_pending = false;

  if (close_request) close_portal_request(state);
  clear_portal_callbacks(*state);
  if (state->cancellable != nullptr)
    g_cancellable_cancel(reinterpret_cast<GCancellable *>(state->cancellable));

  auto *const window = state->window;
  auto callback = state->completed;
  auto callback_v2 = state->completed_v2;
  void *const callback_data = state->user_data;
  const bool notify = state->notify;
  state->window = nullptr;
  state->application = nullptr;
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

} // namespace plainroot::toolkit::file_chooser

plainroot_toolkit_file_chooser_state::~plainroot_toolkit_file_chooser_state() {
  if (cancellable != nullptr) {
    g_cancellable_cancel(reinterpret_cast<GCancellable *>(cancellable));
    g_object_unref(reinterpret_cast<GCancellable *>(cancellable));
    cancellable = nullptr;
  }
  if (connection != nullptr) {
    auto *bus = reinterpret_cast<GDBusConnection *>(connection);
    if (response_subscription != 0U)
      g_dbus_connection_signal_unsubscribe(bus, response_subscription);
    if (connection_closed_handler != 0U &&
        g_signal_handler_is_connected(bus, connection_closed_handler))
      g_signal_handler_disconnect(bus, connection_closed_handler);
    g_object_unref(bus);
    connection = nullptr;
  }
}

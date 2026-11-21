#include <plainroot/toolkit/toolkit.h>

#include <gio/gio.h>

#include <algorithm>
#include <array>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr auto kItemPath = "/StatusNotifierItem";
constexpr auto kWatcherPath = "/StatusNotifierWatcher";
constexpr auto kProperties = "org.freedesktop.DBus.Properties";
constexpr int kRequestTimeout = 2000;

constexpr char kIntrospection[] = R"xml(
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="WindowId" type="i" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconPixmap" type="a(iiay)" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <method name="Activate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
  </interface>
</node>)xml";

struct TrayItemState : std::enable_shared_from_this<TrayItemState> {
  struct Watcher {
    TrayItemState *item;
    const char *name;
    std::string owner;
    unsigned watch = 0;
    unsigned signals = 0;
    unsigned revision = 0;
    bool registered = false;
    bool host = false;
    bool query_pending = false;
    bool query_dirty = false;
  };

  using Weak = std::weak_ptr<TrayItemState>;

  struct Request {
    Weak item;
    size_t index;
    unsigned revision;

    Watcher *watcher(TrayItemState &state) const {
      auto &entry = state.watchers[index];
      return !state.stopped && entry.revision == revision ? &entry : nullptr;
    }
  };

  ~TrayItemState() { stop(); }

  TrayItemState()
      : watchers{Watcher{this, "org.kde.StatusNotifierWatcher", {}},
                 Watcher{this, "org.freedesktop.StatusNotifierWatcher", {}}} {}

  std::array<Watcher, 2> watchers;
  std::string id;
  std::string title;
  std::string name;
  std::vector<uint8_t> argb;
  uint32_t width = 0;
  uint32_t height = 0;
  std::thread::id thread = std::this_thread::get_id();
  void (*activate)(void *) = nullptr;
  void (*availability_changed)(void *, uint32_t) = nullptr;
  void *data = nullptr;
  GDBusConnection *connection = nullptr;
  GCancellable *cancel = nullptr;
  gulong close_handler = 0;
  unsigned retry = 0;
  std::array<unsigned, 2> objects{};
  bool available = false;
  bool stopped = false;

  void start() {
    const auto address = std::unique_ptr<gchar, decltype(&g_free)>(
        g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr),
        g_free);
    if (!address) {
      schedule_retry();
      return;
    }
    if (cancel == nullptr) cancel = g_cancellable_new();
    auto callback_data = std::make_unique<Weak>(weak_from_this());
    g_dbus_connection_new_for_address(address.get(),
        static_cast<GDBusConnectionFlags>(
            G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
            G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
        nullptr, cancel, connected, callback_data.release());
  }

  static void connected(GObject *, GAsyncResult *result, gpointer data) {
    const std::unique_ptr<Weak> weak(static_cast<Weak *>(data));
    auto *connection = g_dbus_connection_new_for_address_finish(result, nullptr);
    const auto state = weak->lock();
    if (!state || state->stopped) {
      if (connection != nullptr) {
        g_dbus_connection_close(connection, nullptr, nullptr, nullptr);
        g_object_unref(connection);
      }
      return;
    }
    try {
      if (connection != nullptr && state->export_item(connection)) return;
    } catch (...) {
    }
    state->disconnect();
    state->schedule_retry();
  }

  bool export_item(GDBusConnection *bus) {
    connection = bus;
    g_dbus_connection_set_exit_on_close(bus, false);
    close_handler = g_signal_connect(bus, "closed",
        G_CALLBACK(+[](GDBusConnection *, gboolean, GError *, gpointer data) {
          auto state = static_cast<TrayItemState *>(data)->shared_from_this();
          state->disconnect();
          state->refresh_availability();
          if (!state->stopped) state->schedule_retry();
        }), this);

    static const GDBusInterfaceVTable vtable{method, property, nullptr, {}};
    auto xml = std::string(kIntrospection);
    for (size_t i = 0; i < objects.size(); ++i) {
      const auto node = std::unique_ptr<GDBusNodeInfo, decltype(&g_dbus_node_info_unref)>(
          g_dbus_node_info_new_for_xml(xml.c_str(), nullptr), g_dbus_node_info_unref);
      if (!node) return false;
      objects[i] = g_dbus_connection_register_object(bus, kItemPath,
          node->interfaces[0], &vtable, this, nullptr, nullptr);
      if (objects[i] == 0) return false;
      if (i == 0) {
        const auto offset = xml.find("org.kde.StatusNotifierItem");
        xml.replace(offset, sizeof("org.kde.StatusNotifierItem") - 1,
                    "org.freedesktop.StatusNotifierItem");
      }
    }
    for (auto &watcher : watchers) {
      watcher.watch = g_bus_watch_name_on_connection(bus, watcher.name,
          G_BUS_NAME_WATCHER_FLAGS_NONE, appeared, vanished, &watcher, nullptr);
    }
    return true;
  }

  static void appeared(GDBusConnection *, const char *, const char *owner,
                       gpointer data) {
    auto &watcher = *static_cast<Watcher *>(data);
    auto state = watcher.item->shared_from_this();
    try {
      if (state->stopped) return;
      state->reset(watcher);
      watcher.owner = owner;
      watcher.signals = g_dbus_connection_signal_subscribe(
          state->connection, owner, nullptr, nullptr, kWatcherPath, nullptr,
          G_DBUS_SIGNAL_FLAGS_NONE, watcher_signal, &watcher, nullptr);
      g_dbus_connection_call(state->connection, owner, kWatcherPath, watcher.name,
          "RegisterStatusNotifierItem", g_variant_new("(s)", kItemPath),
          G_VARIANT_TYPE_UNIT, G_DBUS_CALL_FLAGS_NONE, kRequestTimeout,
          state->cancel, registered, state->request(watcher));
      state->refresh_availability();
    } catch (...) {
    }
  }

  static void vanished(GDBusConnection *, const char *, gpointer data) {
    auto &watcher = *static_cast<Watcher *>(data);
    auto state = watcher.item->shared_from_this();
    state->reset(watcher);
    state->refresh_availability();
  }

  void reset(Watcher &watcher) {
    if (connection != nullptr && watcher.signals != 0)
      g_dbus_connection_signal_unsubscribe(connection, watcher.signals);
    watcher.signals = 0;
    watcher.owner.clear();
    ++watcher.revision;
    watcher.registered = false;
    watcher.host = false;
    watcher.query_pending = false;
    watcher.query_dirty = false;
  }

  Request *request(Watcher &watcher) {
    return new Request{weak_from_this(), size_t(&watcher - watchers.data()),
                       watcher.revision};
  }

  static void registered(GObject *source, GAsyncResult *result, gpointer data) {
    const std::unique_ptr<Request> response(static_cast<Request *>(data));
    const auto reply = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
        g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr),
        g_variant_unref);
    const auto state = response->item.lock();
    if (!state || !reply) return;
    auto *watcher = response->watcher(*state);
    if (watcher == nullptr) return;
    watcher->registered = true;
    state->query_host(*watcher);
  }

  static void watcher_signal(GDBusConnection *, const char *, const char *,
      const char *interface, const char *name, GVariant *, gpointer data) {
    auto &watcher = *static_cast<Watcher *>(data);
    if (g_str_equal(interface, watcher.name) &&
        (g_str_equal(name, "StatusNotifierHostRegistered") ||
         g_str_equal(name, "StatusNotifierHostUnregistered"))) {
      watcher.item->query_host(watcher);
    } else if (g_str_equal(interface, kProperties) &&
               g_str_equal(name, "PropertiesChanged")) {
      watcher.item->query_host(watcher);
    }
  }

  void query_host(Watcher &watcher) {
    if (!watcher.registered) return;
    if (watcher.query_pending) {
      watcher.query_dirty = true;
      return;
    }
    auto *callback_data = new (std::nothrow) Request{
        weak_from_this(), size_t(&watcher - watchers.data()), watcher.revision};
    if (callback_data == nullptr) return;
    watcher.query_pending = true;
    watcher.query_dirty = false;
    g_dbus_connection_call(connection, watcher.owner.c_str(), kWatcherPath, kProperties,
        "Get", g_variant_new("(ss)", watcher.name, "IsStatusNotifierHostRegistered"),
        G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, kRequestTimeout,
        cancel, host_reply, callback_data);
  }

  static void host_reply(GObject *source, GAsyncResult *result, gpointer data) {
    const std::unique_ptr<Request> response(static_cast<Request *>(data));
    const auto reply = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
        g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr),
        g_variant_unref);
    const auto state = response->item.lock();
    if (!state) return;
    auto *watcher = response->watcher(*state);
    if (watcher == nullptr) return;
    watcher->query_pending = false;
    if (watcher->query_dirty) {
      state->query_host(*watcher);
      return;
    }
    watcher->host = false;
    if (reply) {
      GVariant *value = nullptr;
      g_variant_get(reply.get(), "(v)", &value);
      watcher->host = g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN) &&
                      g_variant_get_boolean(value);
      g_variant_unref(value);
    }
    state->refresh_availability();
  }

  void refresh_availability() {
    const bool next = std::ranges::any_of(watchers, [](const Watcher &watcher) {
      return watcher.registered && watcher.host;
    });
    if (next == available) return;
    available = next;
    if (availability_changed != nullptr && !stopped) {
      try {
        availability_changed(data, available);
      } catch (...) {
      }
    }
  }

  void schedule_retry() {
    if (retry != 0) return;
    retry = g_timeout_add_seconds(2, [](gpointer data) -> gboolean {
      auto state = static_cast<TrayItemState *>(data)->shared_from_this();
      state->retry = 0;
      try {
        state->start();
      } catch (...) {
        state->schedule_retry();
      }
      return G_SOURCE_REMOVE;
    }, this);
  }

  void disconnect() {
    if (cancel != nullptr) {
      g_cancellable_cancel(cancel);
      g_clear_object(&cancel);
    }
    for (auto &watcher : watchers) {
      if (watcher.watch != 0) g_bus_unwatch_name(watcher.watch);
      watcher.watch = 0;
      reset(watcher);
    }
    if (connection == nullptr) return;
    for (auto &object : objects) {
      if (object != 0) g_dbus_connection_unregister_object(connection, object);
      object = 0;
    }
    if (close_handler != 0)
      g_signal_handler_disconnect(connection, close_handler);
    close_handler = 0;
    if (!g_dbus_connection_is_closed(connection))
      g_dbus_connection_close(connection, nullptr, nullptr, nullptr);
    g_clear_object(&connection);
  }

  void stop() {
    stopped = true;
    if (retry != 0) g_source_remove(retry);
    retry = 0;
    disconnect();
  }

  static void method(GDBusConnection *, const char *, const char *, const char *,
      const char *, GVariant *, GDBusMethodInvocation *call, gpointer data) {
    auto state = static_cast<TrayItemState *>(data)->shared_from_this();
    g_dbus_method_invocation_return_value(call, nullptr);
    if (!state->stopped && state->activate != nullptr) {
      try {
        state->activate(state->data);
      } catch (...) {
      }
    }
  }

  static GVariant *property(GDBusConnection *, const char *, const char *,
      const char *, const char *key, GError **, gpointer data) {
    const auto &item = *static_cast<TrayItemState *>(data);
    if (g_str_equal(key, "Category")) return g_variant_new_string("ApplicationStatus");
    if (g_str_equal(key, "Id")) return g_variant_new_string(item.id.c_str());
    if (g_str_equal(key, "Title")) return g_variant_new_string(item.title.c_str());
    if (g_str_equal(key, "Status")) return g_variant_new_string("Active");
    if (g_str_equal(key, "WindowId")) return g_variant_new_int32(0);
    if (g_str_equal(key, "IconName")) return g_variant_new_string(item.name.c_str());
    if (g_str_equal(key, "ItemIsMenu")) return g_variant_new_boolean(false);
    if (g_str_equal(key, "IconPixmap")) {
      GVariantBuilder icons;
      g_variant_builder_init(&icons, G_VARIANT_TYPE("a(iiay)"));
      if (!item.argb.empty()) {
        g_variant_builder_add(&icons, "(ii@ay)", item.width, item.height,
            g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, item.argb.data(),
                                      item.argb.size(), 1));
      }
      return g_variant_builder_end(&icons);
    }
    return nullptr;
  }
};

bool valid_text(const char *text) {
  return text != nullptr && *text != '\0' && g_utf8_validate(text, -1, nullptr);
}

bool valid_pixels(const plainroot_toolkit_image_data_v1 &image) {
  if (image.struct_size < sizeof(image) || image.rgba == nullptr ||
      image.width == 0 || image.height == 0 || image.width > 512 || image.height > 512)
    return false;
  const auto row = size_t(image.width) * 4;
  return image.row_stride >= row && image.byte_count >= row &&
         (image.height == 1 ||
          (image.byte_count - row) / (image.height - 1) >= image.row_stride);
}

}  // namespace

struct plainroot_toolkit_tray_item {
  std::shared_ptr<TrayItemState> state;
};

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_tray_item_create_v1(
    const plainroot_toolkit_tray_item_options_v1 *options,
    plainroot_toolkit_tray_item **out_item) {
  if (out_item == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_item = nullptr;
  if (options == nullptr || options->struct_size < sizeof(*options) ||
      !valid_text(options->id) || !valid_text(options->title_utf8) ||
      (options->icon_name != nullptr && !valid_text(options->icon_name)) ||
      (options->icon_pixels != nullptr && !valid_pixels(*options->icon_pixels)) ||
      (options->icon_name == nullptr && options->icon_pixels == nullptr))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto item = std::make_unique<plainroot_toolkit_tray_item>();
    item->state = std::make_shared<TrayItemState>();
    auto &state = *item->state;
    state.id = options->id;
    state.title = options->title_utf8;
    if (options->icon_name != nullptr) state.name = options->icon_name;
    if (const auto *image = options->icon_pixels) {
      state.width = image->width;
      state.height = image->height;
      state.argb.resize(size_t(state.width) * state.height * 4);
      size_t offset = 0;
      for (size_t y = 0; y < state.height; ++y) {
        const auto *row = image->rgba + y * image->row_stride;
        for (size_t x = 0; x < size_t(state.width) * 4; x += 4) {
          state.argb[offset++] = row[x + 3];
          state.argb[offset++] = row[x];
          state.argb[offset++] = row[x + 1];
          state.argb[offset++] = row[x + 2];
        }
      }
    }
    state.activate = options->activated;
    state.availability_changed = options->availability_changed;
    state.data = options->user_data;
    state.start();
    *out_item = item.release();
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" uint32_t plainroot_toolkit_tray_item_is_available_v1(
    const plainroot_toolkit_tray_item *item) {
  return item != nullptr && item->state->thread == std::this_thread::get_id() &&
         item->state->available;
}

extern "C" void plainroot_toolkit_tray_item_destroy_v1(
    plainroot_toolkit_tray_item *item) {
  if (item == nullptr || item->state->thread != std::this_thread::get_id()) return;
  item->state->stop();
  delete item;
}

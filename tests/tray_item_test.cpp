#include <plainroot/toolkit/toolkit.h>

#include <gio/gio.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <string>

namespace {

constexpr auto kWatcher = "org.kde.StatusNotifierWatcher";
constexpr auto kWatcherPath = "/StatusNotifierWatcher";
constexpr auto kItem = "org.kde.StatusNotifierItem";
constexpr auto kItemPath = "/StatusNotifierItem";
constexpr auto kProperties = "org.freedesktop.DBus.Properties";

constexpr auto kWatcherXml = R"xml(
<node>
  <interface name="org.kde.StatusNotifierWatcher">
    <method name="RegisterStatusNotifierItem"><arg type="s" direction="in"/></method>
    <property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
    <signal name="StatusNotifierHostRegistered"/>
    <signal name="StatusNotifierHostUnregistered"/>
  </interface>
</node>)xml";

struct State {
  std::string item_owner;
  unsigned registrations = 0;
  unsigned availability_changes = 0;
  unsigned activations = 0;
  bool host = false;
  bool available = false;
};

bool require(bool condition, const char *message) {
  if (!condition) std::fprintf(stderr, "Tray publication test: %s\n", message);
  return condition;
}

template<class Predicate>
bool await(Predicate condition) {
  const auto deadline = g_get_monotonic_time() + 4 * G_TIME_SPAN_SECOND;
  while (!condition() && g_get_monotonic_time() < deadline) {
    while (g_main_context_iteration(nullptr, false)) {}
    g_usleep(1000);
  }
  return condition();
}

GVariant *call(GDBusConnection *bus, const char *name, const char *path,
               const char *interface, const char *method, GVariant *arguments) {
  struct Pending {
    GVariant *reply = nullptr;
    bool complete = false;
  } pending;
  g_dbus_connection_call(bus, name, path, interface, method, arguments, nullptr,
      G_DBUS_CALL_FLAGS_NONE, 2000, nullptr,
      [](GObject *connection, GAsyncResult *result, gpointer data) {
        auto &pending = *static_cast<Pending *>(data);
        pending.reply = g_dbus_connection_call_finish(
            G_DBUS_CONNECTION(connection), result, nullptr);
        pending.complete = true;
      }, &pending);
  while (!pending.complete) g_main_context_iteration(nullptr, true);
  return pending.reply;
}

bool signal_host(GDBusConnection *bus, State &state, bool available) {
  state.host = available;
  return g_dbus_connection_emit_signal(bus, nullptr, kWatcherPath, kWatcher,
      available ? "StatusNotifierHostRegistered" : "StatusNotifierHostUnregistered",
      nullptr, nullptr);
}

}  // namespace

int main() {
  const auto bus = std::unique_ptr<GDBusConnection, decltype(&g_object_unref)>(
      g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr), g_object_unref);
  const auto node = std::unique_ptr<GDBusNodeInfo, decltype(&g_dbus_node_info_unref)>(
      g_dbus_node_info_new_for_xml(kWatcherXml, nullptr), g_dbus_node_info_unref);
  if (!bus || !node) return 1;
  State state;
  static const GDBusInterfaceVTable vtable{
      [](GDBusConnection *, const char *sender, const char *, const char *,
         const char *, GVariant *arguments, GDBusMethodInvocation *call, gpointer data) {
        auto &state = *static_cast<State *>(data);
        const char *path = nullptr;
        g_variant_get(arguments, "(&s)", &path);
        if (!g_str_equal(path, kItemPath)) {
          g_dbus_method_invocation_return_dbus_error(
              call, "org.plainroot.Test.UnexpectedPath", "Unexpected path");
          return;
        }
        state.item_owner = sender;
        ++state.registrations;
        g_dbus_method_invocation_return_value(call, nullptr);
      },
      [](GDBusConnection *, const char *, const char *, const char *, const char *,
         GError **, gpointer data) -> GVariant * {
        return g_variant_new_boolean(static_cast<State *>(data)->host);
      }, nullptr, {}};
  const auto exported = g_dbus_connection_register_object(
      bus.get(), kWatcherPath, node->interfaces[0], &vtable, &state, nullptr, nullptr);
  if (!require(exported != 0, "export watcher")) return 1;
  const auto request_name = [&] {
    return std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
        call(bus.get(), "org.freedesktop.DBus", "/org/freedesktop/DBus",
             "org.freedesktop.DBus", "RequestName", g_variant_new("(su)", kWatcher, 0U)),
        g_variant_unref);
  };

  std::array<uint8_t, 12> rgba{14, 35, 61, 122, 0, 0, 0, 0, 90, 80, 60, 200};
  const plainroot_toolkit_image_data_v1 image{
      sizeof(image), 1, 2, 8, rgba.data(), rgba.size()};
  const plainroot_toolkit_tray_item_options_v1 options{
      sizeof(options), "org.plainroot.Test", "Tray test", nullptr, &image,
      [](void *data) { ++static_cast<State *>(data)->activations; },
      [](void *data, uint32_t available) {
        auto &state = *static_cast<State *>(data);
        state.available = available != 0;
        ++state.availability_changes;
      }, &state};

  plainroot_toolkit_tray_item *raw = nullptr;
  if (!require(plainroot_toolkit_tray_item_create_v1(&options, &raw) ==
                   PLAINROOT_TOOLKIT_RESULT_OK && raw != nullptr,
               "create item before the watcher exists"))
    return 1;
  const auto destroy = plainroot_toolkit_tray_item_destroy_v1;
  std::unique_ptr<plainroot_toolkit_tray_item, decltype(destroy)> item(raw, destroy);
  rgba.fill(0);
  if (!require(!plainroot_toolkit_tray_item_is_available_v1(item.get()),
               "a missing watcher is unavailable") ||
      !require(request_name() && await([&] { return state.registrations == 1; }),
               "register after watcher startup") ||
      !require(!plainroot_toolkit_tray_item_is_available_v1(item.get()),
               "a watcher with no registered host is unavailable") ||
      !require(signal_host(bus.get(), state, true) &&
               await([&] { return state.available; }),
               "host arrival makes the item available"))
    return 1;

  auto reply = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
      call(bus.get(), state.item_owner.c_str(), kItemPath, kProperties, "GetAll",
           g_variant_new("(s)", kItem)), g_variant_unref);
  if (!require(reply != nullptr, "read item properties")) return 1;
  const auto dictionary = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
      g_variant_get_child_value(reply.get(), 0), g_variant_unref);
  const char *title = nullptr;
  if (!require(g_variant_lookup(dictionary.get(), "Title", "&s", &title) &&
               g_str_equal(title, "Tray test"), "advertise the title"))
    return 1;

  const auto icons = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
      g_variant_lookup_value(dictionary.get(), "IconPixmap", G_VARIANT_TYPE("a(iiay)")),
      g_variant_unref);
  if (!require(icons && g_variant_n_children(icons.get()) == 1, "advertise one pixmap"))
    return 1;
  int width, height;
  GVariant *bytes_raw = nullptr;
  g_variant_get_child(icons.get(), 0, "(ii@ay)", &width, &height, &bytes_raw);
  const auto bytes = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
      bytes_raw, g_variant_unref);
  gsize count = 0;
  const auto *argb = static_cast<const uint8_t *>(
      g_variant_get_fixed_array(bytes.get(), &count, 1));
  const std::array<uint8_t, 8> expected{122, 14, 35, 61, 200, 90, 80, 60};
  reply.reset(call(bus.get(), state.item_owner.c_str(), kItemPath,
                   kItem, "Activate", g_variant_new("(ii)", 0, 0)));
  if (!require(width == 1 && height == 2 && count == expected.size() &&
               std::equal(expected.begin(), expected.end(), argb),
               "copy strided RGBA pixels to network ARGB") ||
      !require(reply != nullptr && state.activations == 1, "deliver activation") ||
      !require(signal_host(bus.get(), state, false) &&
               await([&] { return !state.available; }),
               "host departure clears availability"))
    return 1;

  item.reset();
  if (!require(await([&] {
        const auto owns_name = std::unique_ptr<GVariant, decltype(&g_variant_unref)>(
            call(bus.get(), "org.freedesktop.DBus", "/org/freedesktop/DBus",
                 "org.freedesktop.DBus", "NameHasOwner",
                 g_variant_new("(s)", state.item_owner.c_str())), g_variant_unref);
        gboolean owned = true;
        if (owns_name) g_variant_get(owns_name.get(), "(b)", &owned);
        return !owned;
      }), "destroying the item disconnects its public address"))
    return 1;

  g_dbus_connection_unregister_object(bus.get(), exported);
  return 0;
}

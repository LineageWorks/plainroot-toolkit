#include "internal.hpp"
#include "app_bar_actions.hpp"

#include <algorithm>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct plainroot_toolkit_navigation_host {
  struct Destination {
    uint32_t id = 0;
    int32_t value = 0;
    std::string label;
    std::vector<plainroot::toolkit::OwnedAppBarAction> actions;
  };
  plainroot_ui_context *context = nullptr;
  plainroot_toolkit_app_bar *app_bar = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *drawer_viewport = nullptr;
  plainroot_ui_widget *drawer = nullptr;
  plainroot_ui_widget *views = nullptr;
  plainroot_toolkit_window *attached_window = nullptr;
  std::vector<Destination> destinations;
  uint32_t active_id = 0;
  bool changing_selection = false;
  std::optional<plainroot::toolkit::OwnedAppBarAction> navigation_action;
};

namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

plainroot_toolkit_result_v1 apply_destination(
    plainroot_toolkit_navigation_host* host, size_t index) {
  auto& destination = host->destinations[index];
  const auto descriptors = plainroot::toolkit::action_descriptors(destination.actions);
  const auto leading = host->navigation_action.has_value()
      ? host->navigation_action->descriptor() : plainroot_toolkit_app_bar_action_v2{};
  const auto result = plainroot::toolkit::configure_app_bar_internal(
      host->app_bar, destination.label.data(), static_cast<uint32_t>(destination.label.size()),
      host->navigation_action.has_value() ? &leading : nullptr,
      descriptors.data(), static_cast<uint32_t>(destination.actions.size()));
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
  if (plainroot_ui_view_switcher_set_active_v1(host->views, static_cast<uint32_t>(index)) !=
      PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  host->changing_selection = true;
  const auto selected = plainroot_ui_navigation_drawer_set_value_v1(host->drawer, destination.value);
  host->changing_selection = false;
  if (selected != PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  host->active_id = destination.id;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

void selection_changed(void* data, plainroot_ui_widget* drawer) {
  auto* host = static_cast<plainroot_toolkit_navigation_host*>(data);
  int32_t value = 0;
  uint32_t has_value = 0;
  if (host == nullptr || host->changing_selection ||
      plainroot_ui_navigation_drawer_get_value_v1(drawer, &value, &has_value) !=
          PLAINROOT_UI_RESULT_OK || has_value == 0 || value < 0 ||
      static_cast<size_t>(value) >= host->destinations.size()) return;
  if (apply_destination(host, static_cast<size_t>(value)) == PLAINROOT_TOOLKIT_RESULT_OK) return;
  // A failed replacement leaves the previous page/actions visible. Restore its
  // selection too, without re-entering this callback.
  for (const auto& previous : host->destinations) {
    if (previous.id != host->active_id) continue;
    host->changing_selection = true;
    (void)plainroot_ui_navigation_drawer_set_value_v1(drawer, previous.value);
    host->changing_selection = false;
    break;
  }
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_navigation_host_options_v1 *options,
    plainroot_toolkit_navigation_host **out_host) {
  if (context == nullptr || options == nullptr || out_host == nullptr ||
      options->struct_size < sizeof(*options) ||
      options->application_title_utf8 == nullptr ||
      options->application_title_length == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_host = nullptr;
  auto host = std::unique_ptr<plainroot_toolkit_navigation_host>(
      new (std::nothrow) plainroot_toolkit_navigation_host());
  if (!host) return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  try {
    host->destinations.reserve(32);
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
  host->context = context;

  const auto app_result = [&]() {
    plainroot_toolkit_app_bar_options_v1 app_options{};
    app_options.struct_size = sizeof(app_options);
    app_options.title_utf8 = options->application_title_utf8;
    app_options.title_length = options->application_title_length;
    return plainroot_toolkit_app_bar_create_v1(
        context, &app_options, &host->app_bar);
  }();
  if (app_result != PLAINROOT_TOOLKIT_RESULT_OK) return app_result;

  host->root = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto *body = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.0F, 1.0F);
  host->drawer_viewport = plainroot_ui_scroll_area_create_v1(
      context, 256.0F, 0.0F, 0.0F);
  host->drawer = plainroot_ui_navigation_drawer_create_v1(
      context, 0.0F, selection_changed, host.get());
  auto *content = plainroot_ui_scroll_area_create_v1(
      context, 0.0F, 0.0F, 1.0F);
  auto *content_padding = plainroot_ui_padding_create_v1(
      context, 24.0F, 16.0F, 24.0F, 16.0F, 1.0F);
  host->views = plainroot_ui_view_switcher_create_v1(context, 1.0F);
  if (host->root == nullptr || body == nullptr ||
      host->drawer_viewport == nullptr || host->drawer == nullptr ||
      content == nullptr ||
      content_padding == nullptr || host->views == nullptr ||
      !add_child(host->root,
                 plainroot_toolkit_app_bar_get_widget_v1(host->app_bar)) ||
      !add_child(host->root, body) ||
      !add_child(body, host->drawer_viewport) ||
      !add_child(host->drawer_viewport, host->drawer) ||
      !add_child(body, content) ||
      !add_child(content, content_padding) ||
      !add_child(content_padding, host->views)) {
    plainroot_toolkit_app_bar_destroy(host->app_bar);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  *out_host = host.release();
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" void plainroot_toolkit_navigation_host_destroy(
    plainroot_toolkit_navigation_host *host) {
  if (host == nullptr) return;
  if (host->attached_window != nullptr) {
    host->attached_window->navigation_host = nullptr;
    host->attached_window = nullptr;
  }
  // The drawer callback borrows the host. Retire that subtree before freeing
  // the host, including when destruction is requested inside a UI callback.
  (void)plainroot_ui_widget_destroy_subtree_v1(host->drawer);
  plainroot_toolkit_app_bar_destroy(host->app_bar);
  delete host;
}

extern "C" plainroot_ui_widget *
plainroot_toolkit_navigation_host_get_widget_v1(
    const plainroot_toolkit_navigation_host *host) {
  return host == nullptr ? nullptr : host->root;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_attach_window_v1(
    plainroot_toolkit_navigation_host *host,
    plainroot_toolkit_window *window) {
  if (host == nullptr || window == nullptr || window->application == nullptr ||
      window->closed || window->ui_context != host->context ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      (window->navigation_host != nullptr && window->navigation_host != host))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (host->attached_window != nullptr && host->attached_window != window)
    host->attached_window->navigation_host = nullptr;
  host->attached_window = window;
  window->navigation_host = host;
  if (window->configured)
    plainroot::toolkit::navigation_host_on_resize(host, window->width);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

namespace plainroot::toolkit {

void navigation_host_on_resize(plainroot_toolkit_navigation_host *host,
                               uint32_t width) {
  if (host == nullptr) return;
  const bool compact = width < 600;
  (void)plainroot_ui_navigation_drawer_set_compact_v1(
      host->drawer, compact ? 1u : 0u);
  (void)plainroot_ui_scroll_area_set_viewport_width_v1(
      host->drawer_viewport, compact ? 80.0F : 256.0F);
}

void navigation_host_detach_window(plainroot_toolkit_navigation_host *host,
                                   plainroot_toolkit_window *window) {
  if (host != nullptr && host->attached_window == window)
    host->attached_window = nullptr;
}

} // namespace plainroot::toolkit

namespace {

plainroot_toolkit_result_v1 add_destination(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const char *label_utf8, uint32_t label_length, uint32_t icon,
    plainroot_ui_widget *page) {
  if (host == nullptr || destination_id == 0 || label_utf8 == nullptr ||
      label_length == 0 || page == nullptr ||
      host->destinations.size() >= 32 ||
      std::any_of(host->destinations.begin(), host->destinations.end(),
                  [destination_id](const auto &item) {
                    return item.id == destination_id;
                  }))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    const int32_t value = static_cast<int32_t>(host->destinations.size());
    std::string label(label_utf8, label_length);
    auto *item = plainroot_ui_navigation_drawer_item_create_v2(
        host->context, label.data(), label_length, value, icon, 0.0F);
    if (!add_child(host->drawer, item)) {
      if (item != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(item);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    if (!add_child(host->views, page)) {
      (void)plainroot_ui_widget_destroy_subtree_v1(item);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    host->destinations.push_back({destination_id, value, std::move(label), {}});
    if (host->destinations.size() == 1) {
      const auto result = apply_destination(host, 0);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
        host->destinations.pop_back();
        (void)plainroot_ui_widget_remove_child_v1(host->views, page);
        (void)plainroot_ui_widget_destroy_subtree_v1(item);
      }
      return result;
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_add_destination_v1(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const char *label_utf8, uint32_t label_length,
    plainroot_ui_widget *page) {
  return add_destination(host, destination_id, label_utf8, label_length, 0,
                         page);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_add_destination_v2(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id,
    const char *label_utf8, uint32_t label_length, uint32_t icon,
    plainroot_ui_widget *page) {
  return add_destination(host, destination_id, label_utf8, label_length, icon,
                         page);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_active_v1(
    plainroot_toolkit_navigation_host *host, uint32_t destination_id) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto found = std::find_if(
      host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto &item) { return item.id == destination_id; });
  if (found == host->destinations.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (host->active_id == destination_id) return PLAINROOT_TOOLKIT_RESULT_OK;
  return apply_destination(host, static_cast<size_t>(found - host->destinations.begin()));
}

extern "C" uint32_t plainroot_toolkit_navigation_host_get_active_v1(
    const plainroot_toolkit_navigation_host *host) {
  return host == nullptr ? 0 : host->active_id;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_navigation_action_v2(
    plainroot_toolkit_navigation_host* host,
    const plainroot_toolkit_app_bar_action_v2* action) {
  if (host == nullptr || (action != nullptr &&
      !plainroot::toolkit::valid_app_bar_action(*action)))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (const auto& destination : host->destinations)
    for (const auto& existing : destination.actions)
      if (action != nullptr && existing.value.action_id == action->action_id)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::optional<plainroot::toolkit::OwnedAppBarAction> replacement;
    if (action != nullptr) replacement.emplace(*action);
    std::array<plainroot_toolkit_app_bar_action_v2, 2> descriptors{};
    uint32_t count = 0;
    for (const auto& destination : host->destinations)
      if (destination.id == host->active_id) {
        descriptors = plainroot::toolkit::action_descriptors(destination.actions);
        count = static_cast<uint32_t>(destination.actions.size());
      }
    const auto result = plainroot_toolkit_app_bar_set_actions_v2(
        host->app_bar, action, descriptors.data(), count);
    if (result == PLAINROOT_TOOLKIT_RESULT_OK) host->navigation_action.swap(replacement);
    return result;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_destination_actions_v2(
    plainroot_toolkit_navigation_host* host, uint32_t destination_id,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto leading = host->navigation_action.has_value()
      ? host->navigation_action->descriptor() : plainroot_toolkit_app_bar_action_v2{};
  if (!plainroot::toolkit::valid_app_bar_actions(
          host->navigation_action.has_value() ? &leading : nullptr, actions, count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto found = std::find_if(host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto& item) { return item.id == destination_id; });
  if (found == host->destinations.end()) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::vector<plainroot::toolkit::OwnedAppBarAction> replacement;
    replacement.reserve(count);
    for (uint32_t i = 0; i < count; ++i) replacement.emplace_back(actions[i]);
    if (host->active_id == destination_id) {
      const auto result = plainroot_toolkit_app_bar_set_actions_v2(
          host->app_bar, host->navigation_action.has_value() ? &leading : nullptr, actions, count);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    }
    found->actions.swap(replacement);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

#include "internal.hpp"

#include <algorithm>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

struct plainroot_toolkit_navigation_host {
  struct Destination {
    uint32_t id = 0;
    int32_t value = 0;
    std::string label;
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
};

namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

void selection_changed(void *data, plainroot_ui_widget *drawer) {
  auto *host = static_cast<plainroot_toolkit_navigation_host *>(data);
  int32_t value = 0;
  uint32_t has_value = 0;
  if (host == nullptr ||
      plainroot_ui_navigation_drawer_get_value_v1(
          drawer, &value, &has_value) != PLAINROOT_UI_RESULT_OK ||
      has_value == 0 || value < 0 ||
      static_cast<size_t>(value) >= host->destinations.size())
    return;
  const auto &destination = host->destinations[static_cast<size_t>(value)];
  if (plainroot_ui_view_switcher_set_active_v1(
          host->views, static_cast<uint32_t>(value)) != PLAINROOT_UI_RESULT_OK)
    return;
  host->active_id = destination.id;
  (void)plainroot_toolkit_app_bar_set_title_v1(
      host->app_bar, destination.label.data(),
      static_cast<uint32_t>(destination.label.size()));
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
    if (!add_child(host->drawer, item) || !add_child(host->views, page))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    host->destinations.push_back({destination_id, value, std::move(label)});
    if (host->destinations.size() == 1) {
      if (plainroot_ui_navigation_drawer_set_value_v1(host->drawer, value) !=
              PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_view_switcher_set_active_v1(host->views, 0) !=
              PLAINROOT_UI_RESULT_OK)
        return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
      host->active_id = destination_id;
      (void)plainroot_toolkit_app_bar_set_title_v1(
          host->app_bar, label_utf8, label_length);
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
  return plainroot_ui_navigation_drawer_set_value_v1(
             host->drawer, found->value) == PLAINROOT_UI_RESULT_OK
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
}

extern "C" uint32_t plainroot_toolkit_navigation_host_get_active_v1(
    const plainroot_toolkit_navigation_host *host) {
  return host == nullptr ? 0 : host->active_id;
}

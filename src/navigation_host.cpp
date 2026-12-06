#include "navigation_host_internal.hpp"

#include <algorithm>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <utility>
#include <vector>


namespace {

using WidgetTree = std::unique_ptr<plainroot_ui_widget,
    decltype(&plainroot_ui_widget_destroy_subtree_v1)>;

WidgetTree own_widget(plainroot_ui_widget* widget) {
  return {widget, plainroot_ui_widget_destroy_subtree_v1};
}

bool action_id_used(const plainroot_toolkit_navigation_host* host,
                    uint32_t action_id,
                    const plainroot::toolkit::OwnedNavigationMenu* ignored_menu = nullptr) {
  if (host->navigation_action.has_value() &&
      host->navigation_action->value.action_id == action_id)
    return true;
  if (host->global_action.has_value() &&
      host->global_action->value.action_id == action_id)
    return true;
  if (host->global_menu.has_value() &&
      &*host->global_menu != ignored_menu &&
      host->global_menu->action_id == action_id)
    return true;
  for (const auto& destination : host->destinations) {
    for (const auto& action : destination.actions)
      if (action.value.action_id == action_id) return true;
    if (destination.menu.has_value() &&
        &*destination.menu != ignored_menu &&
        destination.menu->action_id == action_id)
      return true;
  }
  return false;
}

bool menu_widget_used(const plainroot_toolkit_navigation_host* host,
                      plainroot_ui_widget* widget,
                      const plainroot::toolkit::OwnedNavigationMenu* ignored_menu = nullptr) {
  if (host->global_menu.has_value() &&
      &*host->global_menu != ignored_menu &&
      host->global_menu->menu == widget)
    return true;
  for (const auto& destination : host->destinations)
    if (destination.menu.has_value() &&
        &*destination.menu != ignored_menu &&
        destination.menu->menu == widget)
      return true;
  return false;
}

bool preflight_navigation_menu(
    plainroot_toolkit_navigation_host* host,
    const plainroot_toolkit_navigation_menu_v1* descriptor,
    const plainroot::toolkit::OwnedNavigationMenu* ignored_menu) {
  if (descriptor == nullptr) return true;
  if (!plainroot::toolkit::valid_navigation_menu(*descriptor) ||
      action_id_used(host, descriptor->action_id, ignored_menu) ||
      menu_widget_used(host, descriptor->menu, ignored_menu))
    return false;
  uint32_t open = 0;
  if (plainroot_ui_menu_get_open_v1(descriptor->menu, &open) !=
          PLAINROOT_UI_RESULT_OK ||
      open != 0 ||
      plainroot_ui_menu_set_anchor_v1(descriptor->menu, host->root) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  // The host takes over anchoring only after the action row is built.
  return plainroot_ui_menu_set_anchor_v1(descriptor->menu, nullptr) ==
         PLAINROOT_UI_RESULT_OK;
}

void detach_navigation_menu(plainroot_ui_widget* menu) {
  if (menu == nullptr) return;
  uint32_t open = 0;
  if (plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK &&
      open != 0)
    (void)plainroot_ui_menu_set_open_v1(menu, 0);
  (void)plainroot_ui_menu_set_anchor_v1(menu, nullptr);
}

bool same_navigation_menu(
    const plainroot::toolkit::OwnedNavigationMenu& current,
    const plainroot_toolkit_navigation_menu_v1& requested) {
  return current.action_id == requested.action_id &&
      current.icon == requested.icon && current.enabled == requested.enabled &&
      current.menu == requested.menu &&
      requested.accessible_name_utf8 != nullptr &&
      current.label.size() == requested.accessible_name_length &&
      current.label.compare(0, current.label.size(),
          requested.accessible_name_utf8,
          requested.accessible_name_length) == 0;
}

bool append_child(plainroot_ui_widget* parent, WidgetTree& child) {
  if (parent == nullptr || child == nullptr ||
      plainroot_ui_widget_add_child_v1(parent, child.get()) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  child.release();
  return true;
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

plainroot_toolkit_result_v1 apply_destination(
    plainroot_toolkit_navigation_host* host, size_t index,
    const plainroot_ui_transition_options_v1* request_transition = nullptr) {
  auto& destination = host->destinations[index];
  const auto descriptors = plainroot::toolkit::action_descriptors(destination.actions);
  const auto result = plainroot::toolkit::configure_navigation_bar(
      host, destination.label.data(), static_cast<uint32_t>(destination.label.size()),
      descriptors.data(), static_cast<uint32_t>(destination.actions.size()),
      host->presentation, destination.id);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
  const auto* transition = request_transition != nullptr
      ? request_transition
      : host->has_navigation_transition ? &host->navigation_transition : nullptr;
  const auto view_result = transition != nullptr
      ? plainroot_ui_view_switcher_set_active_transition_v1(
            host->views, static_cast<uint32_t>(index),
            transition)
      : plainroot_ui_view_switcher_set_active_v1(
            host->views, static_cast<uint32_t>(index));
  if (view_result != PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  host->changing_selection = true;
  const auto selected = plainroot_ui_navigation_drawer_set_value_v1(host->drawer, destination.value);
  host->changing_selection = false;
  if (selected != PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  host->active_id = destination.id;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

bool resolve_navigation_transition(
    const plainroot_toolkit_navigation_host* host, uint32_t intent,
    const plainroot_ui_transition_options_v1* requested,
    plainroot_ui_transition_options_v1* resolved, bool* animate) {
  if (host == nullptr || resolved == nullptr || animate == nullptr ||
      intent > PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD)
    return false;
  *animate = true;
  const plainroot_ui_transition_options_v1* source = requested;
  if (source == nullptr && host->has_navigation_transition)
    source = &host->navigation_transition;
  if (source != nullptr) {
    if (source->struct_size < sizeof(*source)) return false;
    *resolved = *source;
    resolved->struct_size = sizeof(*resolved);
    resolved->entering = 1U;
  } else if (intent == PLAINROOT_TOOLKIT_NAVIGATION_INTENT_STANDARD) {
    *animate = false;
    return true;
  } else {
    *resolved = {};
    resolved->struct_size = sizeof(*resolved);
    resolved->pattern = PLAINROOT_UI_TRANSITION_SHARED_AXIS;
    resolved->axis = PLAINROOT_UI_TRANSITION_AXIS_INLINE;
    resolved->easing = PLAINROOT_UI_TRANSITION_EASING_STANDARD;
    resolved->duration_seconds = 0.0F;
    resolved->entering = 1U;
  }
  if (requested == nullptr &&
      intent != PLAINROOT_TOOLKIT_NAVIGATION_INTENT_STANDARD) {
    resolved->pattern = PLAINROOT_UI_TRANSITION_SHARED_AXIS;
    resolved->axis = PLAINROOT_UI_TRANSITION_AXIS_INLINE;
  }
  if (intent == PLAINROOT_TOOLKIT_NAVIGATION_INTENT_FORWARD)
    resolved->direction = PLAINROOT_UI_TRANSITION_FORWARD;
  else if (intent == PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD)
    resolved->direction = PLAINROOT_UI_TRANSITION_BACKWARD;

  auto state = plainroot_ui_transition_state_v1{};
  state.struct_size = sizeof(state);
  const plainroot_ui_motion_policy_v1 policy{
      sizeof(plainroot_ui_motion_policy_v1), 1.0F, 0U};
  return plainroot_ui_transition_begin_v1(resolved, &policy, &state) ==
         PLAINROOT_UI_RESULT_OK;
}

void selection_changed(void* data, plainroot_ui_widget* drawer) {
  auto* host = static_cast<plainroot_toolkit_navigation_host*>(data);
  int32_t value = 0;
  uint32_t has_value = 0;
  if (host == nullptr || host->changing_selection ||
      plainroot_ui_navigation_drawer_get_value_v1(drawer, &value, &has_value) !=
          PLAINROOT_UI_RESULT_OK || has_value == 0 || value < 0 ||
      static_cast<size_t>(value) >= host->destinations.size()) return;
  plainroot::toolkit::close_navigation_drawer(host);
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
  try { host->application_title.assign(options->application_title_utf8,
                                       options->application_title_length); }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }

  const auto app_result = [&]() {
    plainroot_toolkit_app_bar_options_v1 app_options{};
    app_options.struct_size = sizeof(app_options);
    app_options.title_utf8 = options->application_title_utf8;
    app_options.title_length = options->application_title_length;
    return plainroot_toolkit_app_bar_create_v1(
        context, &app_options, &host->app_bar);
  }();
  if (app_result != PLAINROOT_TOOLKIT_RESULT_OK) return app_result;

  auto root = own_widget(plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  auto body = own_widget(plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.0F, 1.0F));
  auto drawer_slot = own_widget(plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F));
  auto drawer_viewport = own_widget(plainroot_ui_vertical_scroll_area_create_v1(
      context, 256.0F, 0.0F, 1.0F));
  auto drawer = own_widget(plainroot_ui_navigation_drawer_create_v1(
      context, 0.0F, selection_changed, host.get()));
  auto content = own_widget(plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F));
  auto content_padding = own_widget(plainroot_ui_padding_create_v1(
      context, 24.0F, 16.0F, 24.0F, 16.0F, 1.0F));
  auto views = own_widget(plainroot_ui_view_switcher_create_v1(context, 1.0F));
  auto app_bar_widget = own_widget(
      plainroot_toolkit_app_bar_get_widget_v1(host->app_bar));
  auto* body_widget = body.get();
  auto* drawer_slot_widget = drawer_slot.get();
  auto* drawer_viewport_widget = drawer_viewport.get();
  auto* drawer_widget = drawer.get();
  auto* content_widget = content.get();
  auto* content_padding_widget = content_padding.get();
  auto* views_widget = views.get();
  if (!root || !body || !drawer_slot || !drawer_viewport || !drawer || !content ||
      !content_padding || !views || !app_bar_widget ||
      !append_child(root.get(), app_bar_widget) ||
      !append_child(root.get(), body) ||
      !append_child(body_widget, drawer_slot) ||
      !append_child(drawer_slot_widget, drawer_viewport) ||
      !append_child(drawer_viewport_widget, drawer) ||
      !append_child(body_widget, content) ||
      !append_child(content_widget, content_padding) ||
      !append_child(content_padding_widget, views)) {
    // Destroy the partial tree while its borrowed selection callback still
    // points at the live host. Remaining unattached widgets are owned locally.
    root.reset();
    plainroot_toolkit_app_bar_destroy(host->app_bar);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  host->root = root.release();
  host->drawer_slot = drawer_slot_widget;
  host->drawer_viewport = drawer_viewport_widget;
  host->drawer = drawer_widget;
  host->content_padding = content_padding_widget;
  host->views = views_widget;
  *out_host = host.release();
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" void plainroot_toolkit_navigation_host_destroy(
    plainroot_toolkit_navigation_host *host) {
  if (host == nullptr) return;
  plainroot::toolkit::destroy_navigation_presentation(host);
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
  if (host->attached_window != nullptr && host->attached_window != window) {
    plainroot::toolkit::close_navigation_drawer(host);
    host->attached_window->navigation_host = nullptr;
  }
  host->attached_window = window;
  window->navigation_host = host;
  if (window->configured)
    plainroot::toolkit::navigation_host_on_resize(host,
        static_cast<uint32_t>(plainroot::toolkit::window_content_bounds(window).width));
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

namespace plainroot::toolkit {

void navigation_host_on_resize(plainroot_toolkit_navigation_host *host,
                               uint32_t width) {
  if (host == nullptr) return;
  (void)update_navigation_presentation(host, width);
}

void navigation_host_detach_window(plainroot_toolkit_navigation_host *host,
                                   plainroot_toolkit_window *window) {
  if (host != nullptr && host->attached_window == window) {
    close_navigation_drawer(host);
    host->attached_window = nullptr;
  }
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
    auto page_scroll = own_widget(plainroot_ui_scroll_area_create_v1(
        host->context, 0.0F, 0.0F, 1.0F));
    if (!page_scroll || !add_child(page_scroll.get(), page))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    auto *item = plainroot_ui_navigation_drawer_item_create_v2(
        host->context, label.data(), label_length, value, icon, 0.0F);
    if (item == nullptr || !add_child(host->drawer, item)) {
      if (item != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(item);
      (void)plainroot_ui_widget_remove_child_v1(page_scroll.get(), page);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    auto* const page_scroll_widget = page_scroll.get();
    if (!add_child(host->views, page_scroll_widget)) {
      (void)plainroot_ui_widget_remove_child_v1(host->drawer, item);
      (void)plainroot_ui_widget_destroy_subtree_v1(item);
      (void)plainroot_ui_widget_remove_child_v1(page_scroll_widget, page);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    page_scroll.release();
    host->destinations.push_back(
        {destination_id, value, std::move(label), item, page_scroll_widget, {},
         std::nullopt});
    if (host->destinations.size() == 1) {
      const auto result = apply_destination(host, 0);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
        host->destinations.pop_back();
        (void)plainroot_ui_widget_remove_child_v1(host->views,
                                                  page_scroll_widget);
        (void)plainroot_ui_widget_remove_child_v1(page_scroll_widget, page);
        (void)plainroot_ui_widget_destroy_subtree_v1(page_scroll_widget);
        (void)plainroot_ui_widget_remove_child_v1(host->drawer, item);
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
  plainroot::toolkit::close_navigation_drawer(host);
  if (host->active_id == destination_id) return PLAINROOT_TOOLKIT_RESULT_OK;
  return apply_destination(host, static_cast<size_t>(found - host->destinations.begin()));
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_navigate_v2(
    plainroot_toolkit_navigation_host* host, uint32_t destination_id,
    uint32_t intent,
    const plainroot_ui_transition_options_v1* transition_override) {
  if (host == nullptr ||
      intent > PLAINROOT_TOOLKIT_NAVIGATION_INTENT_BACKWARD)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto found = std::find_if(
      host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto& item) { return item.id == destination_id; });
  if (found == host->destinations.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  plainroot_ui_transition_options_v1 resolved{};
  bool animate = false;
  if (!resolve_navigation_transition(host, intent, transition_override,
                                    &resolved, &animate))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  plainroot::toolkit::close_navigation_drawer(host);
  if (host->active_id == destination_id) return PLAINROOT_TOOLKIT_RESULT_OK;
  return apply_destination(
      host, static_cast<size_t>(found - host->destinations.begin()),
      animate ? &resolved : nullptr);
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_transition_v1(
    plainroot_toolkit_navigation_host* host,
    const plainroot_ui_transition_options_v1* options) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (options != nullptr) {
    auto initial_state = plainroot_ui_transition_state_v1{};
    initial_state.struct_size = sizeof(initial_state);
    plainroot_ui_motion_policy_v1 policy{};
    policy.struct_size = sizeof(policy);
    // Validate the versioned descriptor and enum combination without changing
    // any live transition state.
    policy.motion_scale = 1.0F;
    if (plainroot_ui_transition_begin_v1(options, &policy, &initial_state) !=
        PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    host->navigation_transition = *options;
    host->navigation_transition.struct_size = sizeof(host->navigation_transition);
    host->has_navigation_transition = true;
  } else {
    host->has_navigation_transition = false;
  }
  return PLAINROOT_TOOLKIT_RESULT_OK;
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
      (!plainroot::toolkit::valid_app_bar_action(*action) ||
       action->action_id == plainroot::toolkit::kNavigationMenuActionId)))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (action != nullptr && host->global_action.has_value() &&
      action->action_id == host->global_action->value.action_id)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (action != nullptr && host->global_menu.has_value() &&
      action->action_id == host->global_menu->action_id)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (const auto& destination : host->destinations) {
    for (const auto& existing : destination.actions)
      if (action != nullptr && existing.value.action_id == action->action_id)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    if (action != nullptr && destination.menu.has_value() &&
        destination.menu->action_id == action->action_id)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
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
    host->navigation_action.swap(replacement);
    const auto result = plainroot::toolkit::configure_navigation_bar(
        host, nullptr, 0, descriptors.data(), count, host->presentation,
        host->active_id);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) host->navigation_action.swap(replacement);
    return result;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_global_action_v2(
    plainroot_toolkit_navigation_host* host,
    const plainroot_toolkit_app_bar_action_v2* action) {
  if (host == nullptr || (action != nullptr &&
      (!plainroot::toolkit::valid_app_bar_action(*action) ||
       action->action_id == plainroot::toolkit::kNavigationMenuActionId)))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (action != nullptr) {
    if (host->navigation_action.has_value() &&
        host->navigation_action->value.action_id == action->action_id)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    for (const auto& destination : host->destinations) {
      if (destination.actions.size() +
              static_cast<size_t>(host->global_menu.has_value()) +
              static_cast<size_t>(destination.menu.has_value()) > 1U)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      for (const auto& existing : destination.actions)
        if (existing.value.action_id == action->action_id)
          return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      if (destination.menu.has_value() &&
          destination.menu->action_id == action->action_id)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
    if (host->global_menu.has_value() &&
        host->global_menu->action_id == action->action_id)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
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
    host->global_action.swap(replacement);
    const auto result = plainroot::toolkit::configure_navigation_bar(
        host, nullptr, 0, descriptors.data(), count, host->presentation,
        host->active_id);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK)
      host->global_action.swap(replacement);
    return result;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_global_menu_v1(
    plainroot_toolkit_navigation_host* host,
    const plainroot_toolkit_navigation_menu_v1* menu) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto* ignored = host->global_menu.has_value()
      ? &*host->global_menu : nullptr;
  if (menu != nullptr && menu->struct_size >= sizeof(*menu) &&
      ignored != nullptr &&
      same_navigation_menu(*ignored, *menu))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  if (menu != nullptr && ignored != nullptr && ignored->menu == menu->menu)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (menu != nullptr && !preflight_navigation_menu(host, menu, ignored))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (menu != nullptr) {
    for (const auto& destination : host->destinations)
      if (destination.actions.size() + 1U +
              static_cast<size_t>(host->global_action.has_value()) +
              static_cast<size_t>(destination.menu.has_value()) > 2U)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::optional<plainroot::toolkit::OwnedNavigationMenu> replacement;
    if (menu != nullptr) replacement.emplace(*menu);
    auto* const previous_widget = ignored == nullptr ? nullptr : ignored->menu;
    detach_navigation_menu(previous_widget);
    std::array<plainroot_toolkit_app_bar_action_v2, 2> descriptors{};
    uint32_t count = 0;
    for (const auto& destination : host->destinations)
      if (destination.id == host->active_id) {
        descriptors = plainroot::toolkit::action_descriptors(destination.actions);
        count = static_cast<uint32_t>(destination.actions.size());
      }
    host->global_menu.swap(replacement);
    const auto result = plainroot::toolkit::configure_navigation_bar(
        host, nullptr, 0, descriptors.data(), count, host->presentation,
        host->active_id);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      host->global_menu.swap(replacement);
      if (host->global_menu.has_value())
        (void)plainroot::toolkit::set_app_bar_menu_anchor_internal(
            host->app_bar, host->global_menu->action_id,
            host->global_menu->menu);
      if (menu != nullptr) detach_navigation_menu(menu->menu);
      return result;
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_destination_menu_v1(
    plainroot_toolkit_navigation_host* host, uint32_t destination_id,
    const plainroot_toolkit_navigation_menu_v1* menu) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto found = std::find_if(
      host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto& item) { return item.id == destination_id; });
  if (found == host->destinations.end())
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto* ignored = found->menu.has_value() ? &*found->menu : nullptr;
  if (menu != nullptr && menu->struct_size >= sizeof(*menu) &&
      ignored != nullptr &&
      same_navigation_menu(*ignored, *menu))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  if (menu != nullptr && ignored != nullptr && ignored->menu == menu->menu)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (menu != nullptr && !preflight_navigation_menu(host, menu, ignored))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (menu != nullptr) {
    if (found->actions.size() +
            static_cast<size_t>(host->global_action.has_value()) +
            static_cast<size_t>(host->global_menu.has_value()) + 1U > 2U)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::optional<plainroot::toolkit::OwnedNavigationMenu> replacement;
    if (menu != nullptr) replacement.emplace(*menu);
    auto* const previous_widget = ignored == nullptr ? nullptr : ignored->menu;
    detach_navigation_menu(previous_widget);
    if (host->active_id != destination_id) {
      found->menu.swap(replacement);
      return PLAINROOT_TOOLKIT_RESULT_OK;
    }
    const auto descriptors =
        plainroot::toolkit::action_descriptors(found->actions);
    found->menu.swap(replacement);
    const auto result = plainroot::toolkit::configure_navigation_bar(
        host, nullptr, 0, descriptors.data(),
        static_cast<uint32_t>(found->actions.size()), host->presentation,
        destination_id);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      found->menu.swap(replacement);
      if (found->menu.has_value())
        (void)plainroot::toolkit::set_app_bar_menu_anchor_internal(
            host->app_bar, found->menu->action_id, found->menu->menu);
      if (menu != nullptr) detach_navigation_menu(menu->menu);
      return result;
    }
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_navigation_host_set_destination_actions_v2(
    plainroot_toolkit_navigation_host* host, uint32_t destination_id,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (host == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto found = std::find_if(host->destinations.begin(), host->destinations.end(),
      [destination_id](const auto& item) { return item.id == destination_id; });
  if (found == host->destinations.end()) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  const auto leading = host->navigation_action.has_value()
      ? host->navigation_action->descriptor() : plainroot_toolkit_app_bar_action_v2{};
  if (!plainroot::toolkit::valid_app_bar_actions(
          host->navigation_action.has_value() ? &leading : nullptr, actions, count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (count + static_cast<uint32_t>(host->global_action.has_value()) +
          static_cast<uint32_t>(host->global_menu.has_value()) +
          static_cast<uint32_t>(found->menu.has_value()) > 2U)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  for (uint32_t i = 0; i < count; ++i) {
    if (actions[i].action_id == plainroot::toolkit::kNavigationMenuActionId ||
        (host->global_action.has_value() && actions[i].action_id ==
         host->global_action->value.action_id) ||
        (host->global_menu.has_value() && actions[i].action_id ==
         host->global_menu->action_id) ||
        (found->menu.has_value() && actions[i].action_id ==
         found->menu->action_id))
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    for (const auto& destination : host->destinations) {
      if (destination.id == destination_id) continue;
      if (destination.menu.has_value() &&
          actions[i].action_id == destination.menu->action_id)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      for (const auto& existing : destination.actions)
        if (actions[i].action_id == existing.value.action_id)
          return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
  }
  try {
    std::vector<plainroot::toolkit::OwnedAppBarAction> replacement;
    replacement.reserve(count);
    for (uint32_t i = 0; i < count; ++i) replacement.emplace_back(actions[i]);
    if (host->active_id == destination_id) {
      const auto result = plainroot::toolkit::configure_navigation_bar(
          host, nullptr, 0, actions, count, host->presentation,
          destination_id);
      if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    }
    found->actions.swap(replacement);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

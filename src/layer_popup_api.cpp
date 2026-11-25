#include "internal.hpp"

#include <algorithm>
#include <array>
#include <new>

namespace {

using Position = plainroot_toolkit_layer_popup_position_v1;

plainroot_wayland_layer_popup_options_v1 wayland_options(const Position &position,
                                                         uint32_t serial) {
  return {sizeof(plainroot_wayland_layer_popup_options_v1),
      position.anchor_x, position.anchor_y,
      position.anchor_width, position.anchor_height,
      position.width, position.height, position.align_right, serial};
}

bool same_position(const Position &a, const Position &b) {
  return a.anchor_x == b.anchor_x && a.anchor_y == b.anchor_y &&
      a.anchor_width == b.anchor_width && a.anchor_height == b.anchor_height &&
      a.width == b.width && a.height == b.height && a.align_right == b.align_right;
}

} // namespace

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_create_layer_popup_v1(
    plainroot_toolkit_window *parent,
    const plainroot_toolkit_layer_popup_options_v1 *options,
    plainroot_toolkit_window_close_fn dismissed, void *user_data,
    plainroot_toolkit_window **out_window, char *error_buffer,
    size_t error_buffer_size) {
  using namespace plainroot::toolkit;
  if (out_window != nullptr) *out_window = nullptr;
  if (parent == nullptr || !on_owner_thread(parent->application) ||
      parent->closed || options == nullptr ||
      options->struct_size < sizeof(*options) ||
      options->position.struct_size < sizeof(Position) ||
      out_window == nullptr || options->ui_context == nullptr || options->grab > 1)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  uint32_t menu_open = 0;
  if (options->menu != nullptr &&
      (plainroot_ui_menu_get_open_v1(options->menu, &menu_open) != PLAINROOT_UI_RESULT_OK ||
       menu_open == 0))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  auto *application = parent->application;
  const auto serial = options->grab == 0 ? 0 : application->input_serial;
  if (options->grab != 0 &&
      (application->input_window != parent || serial == 0))
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  if (std::ranges::any_of(application->windows, [&](const auto &window) {
        return window->popup_parent != nullptr ||
               window->ui_context == options->ui_context;
      }))
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  try {
    auto popup = std::make_unique<plainroot_toolkit_window>();
    popup->application = application;
    popup->ui_context = options->ui_context;
    popup->popup_menu = options->menu;
    popup->popup_position = options->position;
    popup->transparent_layer = true;
    popup->close_requested = dismissed;
    popup->user_data = user_data;

    auto native = wayland_options(options->position, serial);
    if (!plainroot_wayland_layer_popup_create_v1(parent->wayland_window, &native,
            &popup->wayland_window, error_buffer, error_buffer_size))
      return PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR;
    popup->id = plainroot_wayland_window_id(popup->wayland_window);
    if (application->follows_active_theme &&
        std::ranges::find(application->active_theme_contexts, options->ui_context) ==
            application->active_theme_contexts.end()) {
      (void)plainroot_toolkit_application_follow_active_theme_v1(
          application, options->ui_context, nullptr, 0);
    }
    auto *raw = popup.get();
    application->windows.push_back(std::move(popup));
    parent->popup_child = raw;
    raw->popup_parent = parent;
    *out_window = raw;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size, "unable to allocate a layer popup");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size, "unable to create a layer popup");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_layer_popup_reposition_v1(
    plainroot_toolkit_window *window, const Position *position) {
  using namespace plainroot::toolkit;
  if (window == nullptr || !on_owner_thread(window->application) || window->closed ||
      window->popup_parent == nullptr || position == nullptr ||
      position->struct_size < sizeof(*position))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (same_position(*position, window->popup_position))
    return PLAINROOT_TOOLKIT_RESULT_OK;
  const auto native = wayland_options(*position, 0);
  std::lock_guard lock(window->renderer_api_mutex);
  if (!plainroot_wayland_layer_popup_reposition_v1(window->wayland_window, &native))
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  window->popup_position = *position;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

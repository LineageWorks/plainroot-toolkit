#include "app_bar_actions.hpp"

#include <plainroot/ui/style.h>

#include <array>
#include <memory>
#include <new>
#include <string>

struct plainroot_toolkit_app_bar {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *row_slot = nullptr;
  plainroot_ui_widget *row = nullptr;
  plainroot_ui_widget *title = nullptr;
  plainroot_ui_widget *subtitle = nullptr;
  plainroot_ui_widget *brand_mark = nullptr;
  plainroot_ui_widget *primary_slot = nullptr;
  plainroot_ui_widget *toolbar_slot = nullptr;
  plainroot_ui_widget *toolbar = nullptr;
  std::string title_text;
  std::string subtitle_text;
  struct Action { uint32_t id = 0; plainroot_ui_widget* widget = nullptr; };
  std::array<Action, 3> actions{};
};

namespace {
using Tree = std::unique_ptr<plainroot_ui_widget,
    decltype(&plainroot_ui_widget_destroy_subtree_v1)>;
Tree own(plainroot_ui_widget* widget) {
  return {widget, plainroot_ui_widget_destroy_subtree_v1};
}
float spacing(plainroot_ui_context* context, uint32_t token, float fallback) {
  float value = fallback;
  (void)plainroot_ui_context_spacing_v2(context, token, &value);
  return value;
}
bool add_child(plainroot_ui_widget* parent, Tree& child) {
  if (child == nullptr || plainroot_ui_widget_add_child_v1(parent, child.get()) !=
                              PLAINROOT_UI_RESULT_OK) return false;
  child.release();
  return true;
}

bool valid_text(const char* text, uint32_t length) {
  return length == 0 || text != nullptr;
}

bool build_header(plainroot_toolkit_app_bar* bar,
                  const plainroot_toolkit_app_bar_options_v2& options, float gap) {
  auto* context = bar->context;
  auto adaptive = own(plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      800.0F, gap, 0));
  auto primary = own(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_HORIZONTAL, gap, 1));
  auto actions = own(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1));
  auto custom = own(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0));
  auto toolbar = own(plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 0));
  auto mark = own(plainroot_ui_image_create_v2(
      context, 0, 1, 1, 24, 24, PLAINROOT_UI_IMAGE_FIT_CONTAIN, nullptr, 0, 1, 0));
  if (!adaptive || !primary || !actions || !custom || !toolbar || !mark ||
      plainroot_ui_adaptive_box_set_fit_v1(adaptive.get(), 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(mark.get(), 0) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(custom.get(), options.primary_controls != nullptr) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(toolbar.get(), 0) != PLAINROOT_UI_RESULT_OK)
    return false;

  bar->brand_mark = mark.get();
  bar->row_slot = actions.get();
  bar->primary_slot = custom.get();
  bar->toolbar_slot = toolbar.get();
  if (!add_child(primary.get(), mark)) return false;
  if (options.wordmark_length != 0) {
    auto wordmark = own(plainroot_ui_label_create_v1(
        context, options.wordmark_utf8, options.wordmark_length,
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0));
    if (!wordmark || plainroot_ui_label_set_typography_v1(wordmark.get(),
                          PLAINROOT_UI_LABEL_TITLE_SMALL) != PLAINROOT_UI_RESULT_OK ||
        !add_child(primary.get(), wordmark))
      return false;
  }
  return add_child(primary.get(), actions) && add_child(primary.get(), custom) &&
         add_child(adaptive.get(), primary) && add_child(adaptive.get(), toolbar) &&
         add_child(bar->root, adaptive);
}

plainroot_toolkit_result_v1 replace_actions(
    plainroot_toolkit_app_bar* bar,
    const plainroot_toolkit_app_bar_action_v2* leading,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (!plainroot::toolkit::valid_app_bar_actions(leading, actions, count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  auto row = own(plainroot_ui_box_create_v1(
      bar->context, PLAINROOT_UI_AXIS_HORIZONTAL,
      spacing(bar->context, PLAINROOT_UI_SPACE_2, 8), 0.0F));
  if (!row) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  std::array<plainroot_toolkit_app_bar::Action, 3> replacements{};
  size_t slot = 0;
  const auto add_action = [&](const plainroot_toolkit_app_bar_action_v2& action) {
    auto button = own(plainroot_ui_icon_button_create_v1(
        bar->context, action.icon, action.accessible_name_utf8,
        action.accessible_name_length, 0.0F, action.activated, action.user_data));
    if (!button || plainroot_ui_widget_set_enabled_v1(button.get(), action.enabled) !=
                       PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_tooltip_v1(button.get(), action.accessible_name_utf8,
                                           action.accessible_name_length) != PLAINROOT_UI_RESULT_OK)
      return false;
    replacements[slot++] = {action.action_id, button.get()};
    return add_child(row.get(), button);
  };
  if (leading != nullptr && !add_action(*leading)) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  auto title = own(plainroot_ui_label_create_v1(
      bar->context, bar->title_text.data(), static_cast<uint32_t>(bar->title_text.size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, bar->toolbar_slot ? 0.0F : 1.0F));
  auto* title_widget = title.get();
  const auto type = bar->toolbar_slot ? PLAINROOT_UI_LABEL_TITLE_MEDIUM : PLAINROOT_UI_LABEL_TITLE_LARGE;
  if (!title || plainroot_ui_label_set_typography_v1(title.get(), type) != PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  plainroot_ui_widget* subtitle_widget = nullptr;
  if (bar->toolbar_slot) {
    auto identity = own(plainroot_ui_box_create_v1(bar->context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1));
    auto subtitle = own(plainroot_ui_label_create_v1(
        bar->context, bar->subtitle_text.data(), static_cast<uint32_t>(bar->subtitle_text.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0));
    subtitle_widget = subtitle.get();
    if (!identity || !subtitle || plainroot_ui_widget_set_minimum_size_v1(identity.get(), 128, 0) !=
                                      PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_label_set_overflow_tooltip_v1(title.get(), 1) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_label_set_typography_v1(subtitle.get(), PLAINROOT_UI_LABEL_BODY_SMALL) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_visible_v1(subtitle.get(), !bar->subtitle_text.empty()) !=
            PLAINROOT_UI_RESULT_OK ||
        !add_child(identity.get(), title) || !add_child(identity.get(), subtitle) ||
        !add_child(row.get(), identity))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  } else if (!add_child(row.get(), title)) {
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  for (uint32_t index = 0; index < count; ++index)
    if (!add_action(actions[index])) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

  uint32_t focused_id = 0;
  for (const auto& old : bar->actions) {
    if (old.widget == nullptr) continue;
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(old.widget, &info) == PLAINROOT_UI_RESULT_OK &&
        (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0) focused_id = old.id;
  }
  auto* previous = bar->row;
  if (previous != nullptr && plainroot_ui_widget_remove_child_v1(bar->row_slot, previous) !=
                                 PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  if (plainroot_ui_widget_add_child_v1(bar->row_slot, row.get()) != PLAINROOT_UI_RESULT_OK) {
    if (previous != nullptr) (void)plainroot_ui_widget_add_child_v1(bar->row_slot, previous);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  bar->row = row.release();
  bar->title = title_widget;
  bar->subtitle = subtitle_widget;
  bar->actions = replacements;
  if (previous != nullptr) (void)plainroot_ui_widget_destroy_subtree_v1(previous);
  for (const auto& action : replacements)
    if (focused_id != 0 && action.id == focused_id)
      (void)plainroot_ui_widget_accessibility_perform_action_v1(
          action.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}
} // namespace

namespace plainroot::toolkit {
void focus_app_bar_action_internal(plainroot_toolkit_app_bar* bar, uint32_t id) {
  if (auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id))
    (void)plainroot_ui_widget_accessibility_perform_action_v1(action, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

bool app_bar_action_focused_internal(plainroot_toolkit_app_bar* bar,
                                     uint32_t id) {
  const auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id);
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return action != nullptr && plainroot_ui_widget_accessibility_v1(action, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool set_app_bar_menu_anchor_internal(plainroot_toolkit_app_bar* bar,
                                      uint32_t id,
                                      plainroot_ui_widget* menu) {
  auto* action = plainroot_toolkit_app_bar_get_action_v1(bar, id);
  return action != nullptr && plainroot_ui_menu_set_anchor_v1(menu, action) == PLAINROOT_UI_RESULT_OK;
}

plainroot_toolkit_result_v1 configure_app_bar_internal(
    plainroot_toolkit_app_bar* bar, const char* title, uint32_t length,
    const plainroot_toolkit_app_bar_action_v2* leading,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  try {
    std::string replacement(title, length);
    bar->title_text.swap(replacement);
    struct Rollback {
      std::string& current;
      std::string& old;
      bool committed = false;
      ~Rollback() { if (!committed) current.swap(old); }
    } rollback{bar->title_text, replacement};
    const auto result = replace_actions(bar, leading, actions, count);
    rollback.committed = result == PLAINROOT_TOOLKIT_RESULT_OK;
    return result;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}
} // namespace plainroot::toolkit

namespace {
plainroot_toolkit_result_v1 create_app_bar(
    plainroot_ui_context* context, const plainroot_toolkit_app_bar_options_v1* options,
    const plainroot_toolkit_app_bar_options_v2* desktop,
    plainroot_toolkit_app_bar** out_app_bar) {
  if (out_app_bar == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_app_bar = nullptr;
  if (context == nullptr || options == nullptr || options->struct_size < sizeof(*options) ||
      options->title_utf8 == nullptr || options->title_length == 0 || options->action_count > 2 ||
      (options->action_count != 0 && options->actions == nullptr))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::array<plainroot_toolkit_app_bar_action_v2, 2> actions{};
  for (uint32_t i = 0; i < options->action_count; ++i) {
    const auto& action = options->actions[i];
    if (action.struct_size < sizeof(action)) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    actions[i] = {sizeof(actions[i]), i + 1, action.icon, action.accessible_name_utf8,
                  action.accessible_name_length, 1, action.activated, action.user_data};
  }
  if (!plainroot::toolkit::valid_app_bar_actions(nullptr, actions.data(), options->action_count))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    auto bar = std::make_unique<plainroot_toolkit_app_bar>();
    bar->context = context;
    bar->title_text.assign(options->title_utf8, options->title_length);
    const float horizontal = spacing(context, PLAINROOT_UI_SPACE_4, 16);
    const float gap = spacing(context, PLAINROOT_UI_SPACE_2, 8);
    const float vertical = desktop ? spacing(context, PLAINROOT_UI_SPACE_1, 4) : gap;
    auto root = own(plainroot_ui_padding_create_v1(
        context, horizontal, vertical, horizontal, vertical, 0));
    if (!root) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    const auto surface = desktop ? PLAINROOT_UI_COLOR_SURFACE_CONTAINER_V3 : PLAINROOT_UI_COLOR_SURFACE_V3;
    if (plainroot_ui_widget_set_minimum_size_v1(root.get(), 0, desktop ? 0 : 64) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_surface_color_role_v1(root.get(), surface) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_corner_radius_v1(root.get(), 0) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_style_classes_v1(root.get(), "app-bar", 7) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    bar->root = bar->row_slot = root.get();
    if (desktop != nullptr) {
      if (desktop->subtitle_length != 0)
        bar->subtitle_text.assign(desktop->subtitle_utf8, desktop->subtitle_length);
      if (!build_header(bar.get(), *desktop, gap)) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
    const auto result = replace_actions(bar.get(), nullptr, actions.data(), options->action_count);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    if (desktop != nullptr) {
      if (desktop->primary_controls != nullptr &&
          plainroot_ui_widget_add_child_v1(bar->primary_slot, desktop->primary_controls) !=
              PLAINROOT_UI_RESULT_OK)
        return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
      const auto mounted = plainroot_toolkit_app_bar_set_toolbar_v1(bar.get(), desktop->toolbar);
      if (mounted != PLAINROOT_TOOLKIT_RESULT_OK) {
        if (desktop->primary_controls != nullptr)
          (void)plainroot_ui_widget_remove_child_v1(bar->primary_slot, desktop->primary_controls);
        return mounted;
      }
    }
    root.release();
    *out_app_bar = bar.release();
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}
} // namespace

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_create_v1(
    plainroot_ui_context* context, const plainroot_toolkit_app_bar_options_v1* options,
    plainroot_toolkit_app_bar** out_app_bar) {
  return create_app_bar(context, options, nullptr, out_app_bar);
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_create_v2(
    plainroot_ui_context* context, const plainroot_toolkit_app_bar_options_v2* options,
    plainroot_toolkit_app_bar** out_app_bar) {
  if (out_app_bar == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_app_bar = nullptr;
  if (options == nullptr || options->struct_size < sizeof(*options) ||
      !valid_text(options->wordmark_utf8, options->wordmark_length) ||
      !valid_text(options->subtitle_utf8, options->subtitle_length))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return create_app_bar(context, &options->base, options, out_app_bar);
}

extern "C" void plainroot_toolkit_app_bar_destroy(plainroot_toolkit_app_bar* bar) { delete bar; }
extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_widget_v1(
    const plainroot_toolkit_app_bar* bar) { return bar == nullptr ? nullptr : bar->root; }

extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_action_v1(
    const plainroot_toolkit_app_bar* bar, uint32_t action_id) {
  if (bar == nullptr || action_id == 0) return nullptr;
  for (const auto& action : bar->actions)
    if (action.id == action_id) return action.widget;
  return nullptr;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_title_v1(
    plainroot_toolkit_app_bar* bar, const char* title, uint32_t length) {
  if (bar == nullptr || title == nullptr || length == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::string replacement(title, length);
    if (plainroot_ui_widget_set_text_v1(bar->title, title, length) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    bar->title_text.swap(replacement);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_actions_v2(
    plainroot_toolkit_app_bar* bar,
    const plainroot_toolkit_app_bar_action_v2* navigation_action,
    const plainroot_toolkit_app_bar_action_v2* actions, uint32_t count) {
  if (bar == nullptr) return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try { return replace_actions(bar, navigation_action, actions, count); }
  catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_toolbar_v1(
    plainroot_toolkit_app_bar* bar, plainroot_ui_widget* toolbar) {
  if (bar == nullptr || bar->toolbar_slot == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (bar->toolbar == toolbar) return PLAINROOT_TOOLKIT_RESULT_OK;
  if (toolbar != nullptr) {
    const auto added = plainroot_ui_widget_add_child_v1(bar->toolbar_slot, toolbar);
    if (added == PLAINROOT_UI_RESULT_INVALID_ARGUMENT)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    if (added != PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  if (bar->toolbar != nullptr &&
      plainroot_ui_widget_remove_child_v1(bar->toolbar_slot, bar->toolbar) != PLAINROOT_UI_RESULT_OK) {
    if (toolbar != nullptr) (void)plainroot_ui_widget_remove_child_v1(bar->toolbar_slot, toolbar);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }
  bar->toolbar = toolbar;
  (void)plainroot_ui_widget_set_visible_v1(bar->toolbar_slot, toolbar != nullptr);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_subtitle_v1(
    plainroot_toolkit_app_bar* bar, const char* utf8, uint32_t length) {
  if (bar == nullptr || bar->subtitle == nullptr || !valid_text(utf8, length))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::string replacement(utf8 ? utf8 : "", length);
    if (replacement == bar->subtitle_text) return PLAINROOT_TOOLKIT_RESULT_OK;
    if (plainroot_ui_widget_set_text_v1(bar->subtitle, replacement.data(), length) !=
        PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    (void)plainroot_ui_widget_set_visible_v1(bar->subtitle, length != 0);
    bar->subtitle_text.swap(replacement);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc&) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_app_bar_set_brand_image_v1(
    plainroot_toolkit_app_bar* bar, plainroot_render_image_id image,
    uint32_t source_width, uint32_t source_height) {
  if (bar == nullptr || bar->brand_mark == nullptr ||
      (image != 0 && (source_width == 0 || source_height == 0)))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (plainroot_ui_image_set_resource_v1(bar->brand_mark, image, image ? source_width : 1,
                                       image ? source_height : 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(bar->brand_mark, image != 0) != PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_title_widget_v1(
    const plainroot_toolkit_app_bar* bar) {
  return bar && bar->toolbar_slot ? bar->title : nullptr;
}

extern "C" plainroot_ui_widget* plainroot_toolkit_app_bar_get_subtitle_widget_v1(
    const plainroot_toolkit_app_bar* bar) {
  return bar ? bar->subtitle : nullptr;
}

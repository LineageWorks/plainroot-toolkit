#include <plainroot/toolkit/toolkit.h>

#include <memory>
#include <new>

struct plainroot_toolkit_app_bar {
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *title = nullptr;
};

namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_create_v1(
    plainroot_ui_context *context,
    const plainroot_toolkit_app_bar_options_v1 *options,
    plainroot_toolkit_app_bar **out_app_bar) {
  if (context == nullptr || options == nullptr || out_app_bar == nullptr ||
      options->struct_size < sizeof(*options) || options->title_utf8 == nullptr ||
      options->title_length == 0 || options->action_count > 2 ||
      (options->action_count != 0 && options->actions == nullptr))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  *out_app_bar = nullptr;

  for (uint32_t index = 0; index < options->action_count; ++index) {
    const auto &action = options->actions[index];
    if (action.struct_size < sizeof(action) ||
        action.accessible_name_utf8 == nullptr ||
        action.accessible_name_length == 0 || action.activated == nullptr)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }

  auto *padding = plainroot_ui_padding_create_v1(
      context, 16.0F, 12.0F, 16.0F, 12.0F, 0.0F);
  auto *row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto *title = plainroot_ui_label_create_v1(
      context, options->title_utf8, options->title_length,
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 1.0F);
  if (padding == nullptr || row == nullptr || title == nullptr ||
      !add_child(padding, row) || !add_child(row, title)) {
    if (padding != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(padding);
    return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
  }

  for (uint32_t index = 0; index < options->action_count; ++index) {
    const auto &action = options->actions[index];
    auto *button = plainroot_ui_icon_button_create_v1(
        context, action.icon, action.accessible_name_utf8,
        action.accessible_name_length, 0.0F, action.activated,
        action.user_data);
    if (!add_child(row, button)) {
      (void)plainroot_ui_widget_destroy_subtree_v1(padding);
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }
  }

  try {
    auto app_bar = std::make_unique<plainroot_toolkit_app_bar>();
    app_bar->context = context;
    app_bar->root = padding;
    app_bar->title = title;
    *out_app_bar = app_bar.release();
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    (void)plainroot_ui_widget_destroy_subtree_v1(padding);
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  }
}

extern "C" void plainroot_toolkit_app_bar_destroy(
    plainroot_toolkit_app_bar *app_bar) {
  delete app_bar;
}

extern "C" plainroot_ui_widget *plainroot_toolkit_app_bar_get_widget_v1(
    const plainroot_toolkit_app_bar *app_bar) {
  return app_bar == nullptr ? nullptr : app_bar->root;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_app_bar_set_title_v1(
    plainroot_toolkit_app_bar *app_bar, const char *title_utf8,
    uint32_t title_length) {
  if (app_bar == nullptr || app_bar->context == nullptr ||
      app_bar->title == nullptr || title_utf8 == nullptr || title_length == 0)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return plainroot_ui_widget_set_text_v1(app_bar->title, title_utf8,
                                         title_length) ==
                 PLAINROOT_UI_RESULT_OK
             ? PLAINROOT_TOOLKIT_RESULT_OK
             : PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
}

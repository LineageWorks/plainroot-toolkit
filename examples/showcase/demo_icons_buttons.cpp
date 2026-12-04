#include <plainroot/toolkit/browser_navigation.hpp>
#include "demo_icons_buttons.hpp"
#include "i18n.hpp"

#include <plainroot/ui/style.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to build the icons and buttons page");
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

bool set_classes(plainroot_ui_widget *widget, std::string_view classes) {
  return widget != nullptr &&
         plainroot_ui_widget_set_style_classes_v1(
             widget, classes.data(), static_cast<uint32_t>(classes.size())) ==
             PLAINROOT_UI_RESULT_OK;
}

struct ColorRoleSample {
  const char *text;
  std::string_view button_class;
  std::string_view text_class;
};

struct ButtonStyleSample {
  const char *text;
  uint32_t style;
  std::string_view style_class;
};

bool append_color_button(plainroot_ui_context *context,
                         plainroot_ui_widget *parent,
                         const ColorRoleSample &role,
                         const ButtonStyleSample &style, std::string *error) {
  const std::string_view text(style.text);
  auto *button = plainroot_ui_button_create_v1(
      context, text.data(), static_cast<uint32_t>(text.size()), 0.0F, nullptr,
      nullptr);
  std::string classes;
  if (style.style == PLAINROOT_UI_BUTTON_STYLE_OUTLINED ||
      style.style == PLAINROOT_UI_BUTTON_STYLE_TEXT) {
    classes.assign(role.text_class);
  } else {
    classes.assign(role.button_class);
    if (!style.style_class.empty()) {
      classes.push_back(' ');
      classes.append(style.style_class);
    }
  }
  if (button == nullptr ||
      plainroot_ui_button_set_style_v1(button, style.style) !=
          PLAINROOT_UI_RESULT_OK ||
      !set_classes(button, classes)) {
    if (error != nullptr)
      *error = _("unable to build the icons and buttons page");
    return false;
  }
  return add_child(parent, button, error);
}

template <size_t StyleCount>
bool append_button_role_row(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const ColorRoleSample &role,
    const std::array<ButtonStyleSample, StyleCount> &styles,
    std::string *error) {
  auto *row = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto *name = label(context, role.text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  if (row == nullptr || name == nullptr ||
      !set_classes(name, role.text_class) || !add_child(row, name, error)) {
    if (error != nullptr && error->empty())
      *error = _("unable to build the icons and buttons page");
    return false;
  }
  for (const auto &style : styles)
    if (!append_color_button(context, row, role, style, error))
      return false;
  return add_child(parent, row, error);
}

bool append_color_label(plainroot_ui_context *context,
                        plainroot_ui_widget *parent,
                        const ColorRoleSample &sample, std::string *error) {
  auto *text = label(context, sample.text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  if (text == nullptr || !set_classes(text, sample.text_class)) {
    if (error != nullptr)
      *error = _("unable to build the icons and buttons page");
    return false;
  }
  return add_child(parent, text, error);
}

void activate_fab(void *user_data, plainroot_ui_widget *) {
  auto *status = static_cast<plainroot_ui_widget *>(user_data);
  const std::string_view message = _("Primary action activated.");
  if (status != nullptr)
    plainroot_ui_widget_set_text_v1(
        status, message.data(), static_cast<uint32_t>(message.size()));
}

} // namespace

bool append_icons_buttons_view(plainroot_ui_context *context,
                               plainroot_ui_widget *parent,
                               plainroot_ui_widget **image_button,
                               std::string *error) {
  auto *content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *title =
      label(context, _("Icons and buttons"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = label(
      context,
      _("Tab through the controls, then use Enter or Space. Icon buttons have "
        "accessible names; Favorite toggles its selected state."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *button_heading =
      label(context, _("Button styles"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *button_row = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  const std::string_view open = _("Open");
  auto *open_button = plainroot_ui_button_create_v1(
      context, open.data(), static_cast<uint32_t>(open.size()), 0.0F,
      nullptr, nullptr);
  auto *filled = plainroot_ui_button_create_v1(
      context, _("Filled"),
      static_cast<uint32_t>(std::string_view(_("Filled")).size()), 0.0F,
      nullptr, nullptr);
  auto *tonal = plainroot_ui_button_create_v1(
      context, _("Tonal"),
      static_cast<uint32_t>(std::string_view(_("Tonal")).size()), 0.0F, nullptr,
      nullptr);
  auto *elevated = plainroot_ui_button_create_v1(
      context, _("Elevated"),
      static_cast<uint32_t>(std::string_view(_("Elevated")).size()), 0.0F,
      nullptr, nullptr);
  auto *outlined = plainroot_ui_button_create_v1(
      context, _("Outlined"),
      static_cast<uint32_t>(std::string_view(_("Outlined")).size()), 0.0F,
      nullptr, nullptr);
  auto *text = plainroot_ui_button_create_v1(
      context, _("Text"),
      static_cast<uint32_t>(std::string_view(_("Text")).size()), 0.0F, nullptr,
      nullptr);
  auto *disabled = plainroot_ui_button_create_v1(
      context, _("Text"),
      static_cast<uint32_t>(std::string_view(_("Text")).size()), 0.0F,
      nullptr, nullptr);
  auto *button_roles_heading =
      label(context, _("Button color roles"),
            PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *button_roles_rows =
      plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F,
                                 0.0F);
  auto *text_roles_heading =
      label(context, _("Text color roles"),
            PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *text_roles_row =
      plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  const std::array button_role_samples{
      ColorRoleSample{_("Primary"), "role-primary", "text-primary"},
      ColorRoleSample{_("Secondary"), "role-secondary", "text-secondary"},
      ColorRoleSample{_("Tertiary"), "role-tertiary", "text-tertiary"},
      ColorRoleSample{_("Danger"), "role-danger", "text-danger"},
      ColorRoleSample{_("Success"), "role-success", "text-success"},
      ColorRoleSample{_("Warning"), "role-warning", "text-warning"},
      ColorRoleSample{_("Info"), "role-info", "text-info"},
  };
  const std::array button_style_samples{
      ButtonStyleSample{_("Filled"), PLAINROOT_UI_BUTTON_STYLE_FILLED, ""},
      ButtonStyleSample{_("Tonal"), PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL,
                        "role-tonal"},
      ButtonStyleSample{_("Elevated"), PLAINROOT_UI_BUTTON_STYLE_ELEVATED,
                        "role-elevated"},
      ButtonStyleSample{_("Outlined"), PLAINROOT_UI_BUTTON_STYLE_OUTLINED, ""},
      ButtonStyleSample{_("Text"), PLAINROOT_UI_BUTTON_STYLE_TEXT, ""},
  };
  const std::array text_role_samples{
      ColorRoleSample{_("On surface"), "", "text-on-surface"},
      ColorRoleSample{_("On surface variant"), "",
                      "text-on-surface-variant"},
      ColorRoleSample{_("Primary"), "", "text-primary"},
      ColorRoleSample{_("Tertiary"), "", "text-tertiary"},
      ColorRoleSample{_("Error"), "", "text-danger"},
      ColorRoleSample{_("Success"), "", "text-success"},
      ColorRoleSample{_("Warning"), "", "text-warning"},
      ColorRoleSample{_("Info"), "", "text-info"},
  };
  auto *icon_heading = label(context, _("Material Symbols Outlined"),
                             PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *icon_row = plainroot_ui_wrap_create_v1(context, 20.0F, 12.0F, 0.0F);
  const std::string_view icon_buttons_name = _("Icon buttons");
  auto *icon_buttons_heading =
      label(context, icon_buttons_name.data(), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *icon_buttons_toolbar = plainroot_ui_toolbar_create_v1(
      context, icon_buttons_name.data(),
      static_cast<uint32_t>(icon_buttons_name.size()), 0.0F);
  auto *toolbar_destinations = plainroot_ui_button_group_create_v1(
      context, 0, nullptr, nullptr);
  auto *fab_heading =
      label(context, _("Floating action buttons"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *fab_detail = label(
      context,
      _("FABs highlight a screen's primary action. Use Tab, then Enter or Space."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *fab_row = plainroot_ui_wrap_create_v1(context, 12.0F, 12.0F, 0.0F);
  auto *fab_status = label(context, _("Try a floating action button."),
                           PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const std::string_view home_name = _("Home");
  const std::string_view settings_name = _("Settings");
  auto *stacked_tile = plainroot_ui_selection_tile_create_v1(
      context, PLAINROOT_UI_ICON_HOME, home_name.data(),
      static_cast<uint32_t>(home_name.size()), 1, 1, 0.0F, nullptr, nullptr);
  auto *list_tile = plainroot_ui_selection_tile_create_v1(
      context, PLAINROOT_UI_ICON_SETTINGS, settings_name.data(),
      static_cast<uint32_t>(settings_name.size()), 0, 0, 0.0F, nullptr, nullptr);
  auto *tile_row = plainroot_ui_wrap_create_v1(context, 12.0F, 12.0F, 0.0F);
  auto *more_button = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_MORE, _("More options"),
      static_cast<uint32_t>(std::string_view(_("More options")).size()), 0.0F,
      nullptr, nullptr);
  const std::string_view image_name = _("Image icon button");
  auto *raster_button = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_INFO, image_name.data(),
      static_cast<uint32_t>(image_name.size()), 0.0F, nullptr, nullptr);
  auto *favorite_button = plainroot_ui_toggle_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_FAVORITE, _("Favorite"),
      static_cast<uint32_t>(std::string_view(_("Favorite")).size()), 0, 0.0F,
      nullptr, nullptr);
  auto *standard_fab = plainroot_ui_fab_create_v1(
      context, PLAINROOT_UI_ICON_ADD, _("Add item"),
      static_cast<uint32_t>(std::string_view(_("Add item")).size()),
      PLAINROOT_UI_FAB_SIZE_STANDARD, 0.0F, activate_fab, fab_status);
  auto *large_fab = plainroot_ui_fab_create_v1(
      context, PLAINROOT_UI_ICON_EDIT, _("Create note"),
      static_cast<uint32_t>(std::string_view(_("Create note")).size()),
      PLAINROOT_UI_FAB_SIZE_LARGE, 0.0F, activate_fab, fab_status);
  auto *extended_fab = plainroot_ui_extended_fab_create_v1(
      context, PLAINROOT_UI_ICON_ADD, _("Create note"),
      static_cast<uint32_t>(std::string_view(_("Create note")).size()),
      0.0F, activate_fab, fab_status);
  auto *text_fab = plainroot_ui_extended_fab_create_v1(
      context, 0, open.data(), static_cast<uint32_t>(open.size()),
      0.0F, activate_fab, fab_status);
  const std::array icons{
      std::pair{PLAINROOT_UI_ICON_HOME, _("Home")},
      std::pair{PLAINROOT_UI_ICON_SEARCH, _("Search")},
      std::pair{PLAINROOT_UI_ICON_SETTINGS, _("Settings")},
      std::pair{PLAINROOT_UI_ICON_ADD, _("Add")},
      std::pair{PLAINROOT_UI_ICON_CHECK, _("Confirm")},
      std::pair{PLAINROOT_UI_ICON_CLOSE, _("Close")},
      std::pair{PLAINROOT_UI_ICON_MORE, _("More options")},
      std::pair{PLAINROOT_UI_ICON_ARROW_FORWARD, _("Next")},
  };
  std::array<plainroot_ui_widget *, icons.size()> icon_widgets{};
  for (size_t index = 0; index < icons.size(); ++index) {
    const auto [icon, name] = icons[index];
    icon_widgets[index] = plainroot_ui_icon_create_v1(
        context, icon, 24.0F, PLAINROOT_UI_COLOR_PRIMARY_V3, name,
        static_cast<uint32_t>(std::string_view(name).size()), 0.0F);
  }
  const std::string_view unread_notifications =
      _("3 unread notifications");
  const std::string_view new_notifications = _("New notifications available");
  if (content == nullptr || title == nullptr || detail == nullptr ||
      button_heading == nullptr || button_row == nullptr || filled == nullptr ||
      tonal == nullptr || elevated == nullptr || outlined == nullptr ||
      text == nullptr || disabled == nullptr ||
      button_roles_heading == nullptr || button_roles_rows == nullptr ||
      text_roles_heading == nullptr ||
      text_roles_row == nullptr || icon_heading == nullptr ||
      icon_row == nullptr ||
      icon_buttons_heading == nullptr || icon_buttons_toolbar == nullptr ||
      fab_heading == nullptr || fab_detail == nullptr || fab_row == nullptr ||
      fab_status == nullptr || tile_row == nullptr || stacked_tile == nullptr ||
      list_tile == nullptr || more_button == nullptr ||
      favorite_button == nullptr || raster_button == nullptr || standard_fab == nullptr ||
      large_fab == nullptr || extended_fab == nullptr || text_fab == nullptr ||
      std::any_of(icon_widgets.begin(), icon_widgets.end(),
                  [](const auto *widget) { return widget == nullptr; }) ||
      plainroot_ui_label_set_typography_v1(
          title, PLAINROOT_UI_LABEL_TITLE_LARGE) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          filled, PLAINROOT_UI_BUTTON_STYLE_FILLED) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          open_button, PLAINROOT_UI_BUTTON_STYLE_FILLED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_leading_icon_v1(
          open_button, PLAINROOT_UI_ICON_FOLDER_OPEN) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          tonal, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(elevated,
                                       PLAINROOT_UI_BUTTON_STYLE_ELEVATED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(outlined,
                                       PLAINROOT_UI_BUTTON_STYLE_OUTLINED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(text, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          disabled, PLAINROOT_UI_BUTTON_STYLE_OUTLINED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_enabled_v1(disabled, 0) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_badge_v1(
          icon_widgets[0], PLAINROOT_UI_BADGE_LABEL, "3", 1,
          unread_notifications.data(),
          static_cast<uint32_t>(unread_notifications.size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_badge_v1(
          icon_widgets[1], PLAINROOT_UI_BADGE_DOT, nullptr, 0,
          new_notifications.data(),
          static_cast<uint32_t>(new_notifications.size())) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(parent, content, error) || !add_child(content, title, error) ||
      !add_child(content, detail, error) ||
      !add_child(content, button_heading, error) ||
      !add_child(content, button_row, error) ||
      !add_child(button_row, filled, error) ||
      !add_child(button_row, open_button, error) ||
      !add_child(button_row, tonal, error) ||
      !add_child(button_row, elevated, error) ||
      !add_child(button_row, outlined, error) ||
      !add_child(button_row, text, error) ||
      !add_child(button_row, disabled, error) ||
      !add_child(content, button_roles_heading, error) ||
      !add_child(content, button_roles_rows, error) ||
      !add_child(content, text_roles_heading, error) ||
      !add_child(content, text_roles_row, error) ||
      !add_child(content, icon_heading, error) ||
      !add_child(content, icon_row, error) ||
      !std::all_of(icon_widgets.begin(), icon_widgets.end(),
                   [icon_row, error](auto *widget) {
                     return add_child(icon_row, widget, error);
                   }) ||
      !add_child(content, icon_buttons_heading, error) ||
      !add_child(content, icon_buttons_toolbar, error) ||
      !add_child(icon_buttons_toolbar, more_button, error) ||
      !add_child(icon_buttons_toolbar, favorite_button, error) ||
      !add_child(icon_buttons_toolbar, raster_button, error) ||
      !add_child(icon_buttons_toolbar, toolbar_destinations, error) ||
      plainroot_ui_toolbar_set_end_slot_v1(icon_buttons_toolbar, 1) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(content, tile_row, error) ||
      !add_child(tile_row, stacked_tile, error) ||
      !add_child(tile_row, list_tile, error) ||
      !add_child(content, fab_heading, error) ||
      !add_child(content, fab_detail, error) ||
      !add_child(content, fab_row, error) ||
      !add_child(fab_row, standard_fab, error) ||
      !add_child(fab_row, large_fab, error) ||
      !add_child(fab_row, extended_fab, error) ||
      !add_child(fab_row, text_fab, error) ||
      !add_child(content, fab_status, error))
    return false;

  plainroot_ui_widget_set_rubber_band_handler_v1(tile_row,
      [](void *, plainroot_ui_widget *area, const plainroot_ui_rect_v1 *bounds, uint32_t) {
        size_t count = 0;
        plainroot_ui_widget_accessibility_child_count_v1(area, &count);
        for (size_t i = 0; i < count; ++i) {
          const plainroot_ui_widget *tile = nullptr;
          if (plainroot_ui_widget_accessibility_child_at_v1(area, i, &tile) == PLAINROOT_UI_RESULT_OK)
            plainroot_ui_selection_tile_set_selected_v1(const_cast<plainroot_ui_widget *>(tile),
                plainroot::toolkit::browser_band_hits(*bounds, tile));
        }
      }, nullptr);
  auto *tile_menu = plainroot_ui_menu_create_v1(context, list_tile, 0);
  const std::string_view context_action = _("Details");
  if (tile_menu == nullptr ||
      plainroot_ui_menu_set_owner_v1(tile_menu, tile_row) != PLAINROOT_UI_RESULT_OK ||
      !add_child(tile_menu, plainroot_ui_menu_item_create_v1(
          context, context_action.data(), static_cast<uint32_t>(context_action.size()),
          0, activate_fab, fab_status), error) ||
      plainroot_ui_widget_set_click_handler_v2(list_tile,
          [](void *, plainroot_ui_widget *tile, uint32_t modifiers, uint32_t count) {
            const bool select = count == 1 && !(modifiers & PLAINROOT_UI_MODIFIER_CONTROL);
            (void)plainroot_ui_selection_tile_set_selected_v1(tile, select);
          }, nullptr) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_context_menu_handler_v1(list_tile,
          [](void *menu, plainroot_ui_widget *) {
            (void)plainroot_ui_menu_set_open_v1(static_cast<plainroot_ui_widget *>(menu), 1);
          }, tile_menu) != PLAINROOT_UI_RESULT_OK)
    return false;

  const std::string_view home = _("Home");
  const std::string_view settings = _("Settings");
  if (!add_child(toolbar_destinations, plainroot_ui_button_group_option_create_v2(
          context, home.data(), static_cast<uint32_t>(home.size()), 0,
          PLAINROOT_UI_ICON_HOME, 0), error) ||
      !add_child(toolbar_destinations, plainroot_ui_button_group_option_create_v2(
          context, settings.data(), static_cast<uint32_t>(settings.size()), 1,
          PLAINROOT_UI_ICON_SETTINGS, 0), error) ||
      plainroot_ui_button_group_set_value_v1(toolbar_destinations, 0) !=
          PLAINROOT_UI_RESULT_OK)
    return false;

  for (const auto &sample : button_role_samples)
    if (!append_button_role_row(context, button_roles_rows, sample,
                                button_style_samples, error))
      return false;
  for (const auto &sample : text_role_samples)
    if (!append_color_label(context, text_roles_row, sample, error))
      return false;
  *image_button = raster_button;
  return true;
}

} // namespace showcase

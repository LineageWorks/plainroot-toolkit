#include "demo_icons_buttons.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <array>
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

} // namespace

bool append_icons_buttons_view(plainroot_ui_context *context,
                               plainroot_ui_widget *parent,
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
  auto *button_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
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
  auto *icon_heading = label(context, _("Material Symbols Outlined"),
                             PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *icon_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 20.0F, 0.0F);
  auto *icon_buttons_heading =
      label(context, _("Icon buttons"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *icon_buttons_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto *more_button = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_MORE, _("More options"),
      static_cast<uint32_t>(std::string_view(_("More options")).size()), 0.0F,
      nullptr, nullptr);
  auto *favorite_button = plainroot_ui_toggle_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_FAVORITE, _("Favorite"),
      static_cast<uint32_t>(std::string_view(_("Favorite")).size()), 0, 0.0F,
      nullptr, nullptr);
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
  if (content == nullptr || title == nullptr || detail == nullptr ||
      button_heading == nullptr || button_row == nullptr || filled == nullptr ||
      tonal == nullptr || elevated == nullptr || outlined == nullptr ||
      text == nullptr || icon_heading == nullptr || icon_row == nullptr ||
      icon_buttons_heading == nullptr || icon_buttons_row == nullptr ||
      more_button == nullptr || favorite_button == nullptr ||
      std::any_of(icon_widgets.begin(), icon_widgets.end(),
                  [](const auto *widget) { return widget == nullptr; }) ||
      plainroot_ui_button_set_style_v1(
          filled, PLAINROOT_UI_BUTTON_STYLE_FILLED) != PLAINROOT_UI_RESULT_OK ||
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
      !add_child(parent, content, error) || !add_child(content, title, error) ||
      !add_child(content, detail, error) ||
      !add_child(content, button_heading, error) ||
      !add_child(content, button_row, error) ||
      !add_child(button_row, filled, error) ||
      !add_child(button_row, tonal, error) ||
      !add_child(button_row, elevated, error) ||
      !add_child(button_row, outlined, error) ||
      !add_child(button_row, text, error) ||
      !add_child(content, icon_heading, error) ||
      !add_child(content, icon_row, error) ||
      !std::all_of(icon_widgets.begin(), icon_widgets.end(),
                   [icon_row, error](auto *widget) {
                     return add_child(icon_row, widget, error);
                   }) ||
      !add_child(content, icon_buttons_heading, error) ||
      !add_child(content, icon_buttons_row, error) ||
      !add_child(icon_buttons_row, more_button, error) ||
      !add_child(icon_buttons_row, favorite_button, error))
    return false;
  return true;
}

} // namespace showcase

#include "demo_menus.hpp"
#include "i18n.hpp"

#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to build the menus and tooltips showcase");
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()), role,
      0.0F);
}

void show_action_menu(void *user_data, plainroot_ui_widget *) {
  auto *menu = static_cast<plainroot_ui_widget *>(user_data);
  uint32_t open = 0;
  if (menu != nullptr &&
      plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK)
    (void)plainroot_ui_menu_set_open_v1(menu, open == 0 ? 1U : 0U);
}

void show_positioned_menu(void *user_data, plainroot_ui_widget *trigger) {
  auto *menu = static_cast<plainroot_ui_widget *>(user_data);
  if (menu == nullptr || trigger == nullptr)
    return;
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  if (plainroot_ui_widget_bounds_v1(trigger, &bounds) != PLAINROOT_UI_RESULT_OK)
    return;
  if (plainroot_ui_menu_set_position_v1(
          menu, bounds.x, bounds.y + bounds.height) == PLAINROOT_UI_RESULT_OK)
    (void)plainroot_ui_menu_set_open_v1(menu, 1);
}

void menu_action(void *user_data, plainroot_ui_widget *item) {
  auto *status = static_cast<plainroot_ui_widget *>(user_data);
  if (status == nullptr || item == nullptr)
    return;
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  if (plainroot_ui_widget_accessibility_v1(item, &information) !=
      PLAINROOT_UI_RESULT_OK)
    return;
  std::string message = _("Selected action: ");
  message.append(information.name_utf8, information.name_length);
  (void)plainroot_ui_widget_set_text_v1(status, message.data(),
                                        static_cast<uint32_t>(message.size()));
}

bool add_menu_item(plainroot_ui_context *context, plainroot_ui_widget *menu,
                   const char *text, plainroot_ui_widget *status,
                   std::string *error) {
  auto *item = plainroot_ui_menu_item_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()), 0.0F,
      menu_action, status);
  return item != nullptr && add_child(menu, item, error);
}

} // namespace

bool append_menus_view(plainroot_ui_context *context,
                       plainroot_ui_widget *parent, std::string *error) {
  auto *content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *title =
      label(context, _("Menus and tooltips"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = label(
      context,
      _("Menus group related actions on a temporary surface. Hover an icon or "
        "move keyboard focus to reveal its tooltip."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *menu_heading =
      label(context, _("Action menu"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *menu_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto *status = label(context, _("Choose a menu item."),
                       PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *menu = plainroot_ui_menu_create_v1(context, nullptr, 0.0F);
  auto *trigger = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_MORE, _("File actions"),
      static_cast<uint32_t>(std::string_view(_("File actions")).size()), 0.0F,
      show_action_menu, menu);
  auto *positioned_menu = plainroot_ui_menu_create_v1(context, nullptr, 0.0F);
  auto *positioned_trigger = plainroot_ui_button_create_v1(
      context, _("Open positioned menu"),
      static_cast<uint32_t>(std::string_view(_("Open positioned menu")).size()),
      0.0F, show_positioned_menu, positioned_menu);
  auto *positioned_detail = label(context,
                                  _("Menus can also open at logical pointer "
                                    "coordinates for context actions."),
                                  PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *tooltip_heading =
      label(context, _("Tooltips"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *tooltip_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto *search = plainroot_ui_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_SEARCH, _("Search files"),
      static_cast<uint32_t>(std::string_view(_("Search files")).size()), 0.0F,
      nullptr, nullptr);
  auto *favorite = plainroot_ui_toggle_icon_button_create_v1(
      context, PLAINROOT_UI_ICON_FAVORITE, _("Favorite"),
      static_cast<uint32_t>(std::string_view(_("Favorite")).size()), 0, 0.0F,
      nullptr, nullptr);
  auto *export_report = plainroot_ui_button_create_v1(
      context, _("Export report"),
      static_cast<uint32_t>(std::string_view(_("Export report")).size()),
      0.0F, nullptr, nullptr);
  auto *tooltip_detail = label(context,
                               _("Tooltips add a brief hint; each control "
                                 "still has its own accessible name."),
                               PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);

  if (content == nullptr || title == nullptr || detail == nullptr ||
      menu_heading == nullptr || menu_row == nullptr || status == nullptr ||
      menu == nullptr || trigger == nullptr || positioned_menu == nullptr ||
      positioned_trigger == nullptr || positioned_detail == nullptr ||
      tooltip_heading == nullptr || tooltip_row == nullptr ||
      search == nullptr || favorite == nullptr || export_report == nullptr ||
      tooltip_detail == nullptr ||
      plainroot_ui_menu_set_anchor_v1(menu, trigger) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(
          trigger, _("Open file actions"),
          static_cast<uint32_t>(
              std::string_view(_("Open file actions")).size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(
          search, _("Search for files and folders"),
          static_cast<uint32_t>(
              std::string_view(_("Search for files and folders")).size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(
          favorite, _("Add or remove from favorites"),
          static_cast<uint32_t>(
              std::string_view(_("Add or remove from favorites")).size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_rich_tooltip_v1(
          export_report, _("Export report"),
          static_cast<uint32_t>(std::string_view(_("Export report")).size()),
          _("Create a PDF copy with the current charts and source data."),
          static_cast<uint32_t>(std::string_view(_(
              "Create a PDF copy with the current charts and source data."
          )).size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_anchor_v1(positioned_menu, positioned_trigger) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(parent, content, error) || !add_child(content, title, error) ||
      !add_child(content, detail, error) ||
      !add_child(content, menu_heading, error) ||
      !add_child(content, menu_row, error) ||
      !add_child(menu_row, trigger, error) ||
      !add_child(menu_row, positioned_trigger, error) ||
      !add_child(content, status, error) ||
      !add_child(content, positioned_detail, error) ||
      !add_child(content, tooltip_heading, error) ||
      !add_child(content, tooltip_row, error) ||
      !add_child(tooltip_row, search, error) ||
      !add_child(tooltip_row, favorite, error) ||
      !add_child(tooltip_row, export_report, error) ||
      !add_child(content, tooltip_detail, error) ||
      !add_menu_item(context, menu, _("Open"), status, error) ||
      !add_menu_item(context, menu, _("Duplicate"), status, error))
    return false;
  auto *separator = plainroot_ui_menu_separator_create_v1(context, 0.0F);
  return separator != nullptr && add_child(menu, separator, error) &&
         add_menu_item(context, menu, _("Delete"), status, error) &&
         add_menu_item(context, positioned_menu, _("Paste"), status, error) &&
         add_menu_item(context, positioned_menu, _("Select all"), status,
                       error) &&
         add_menu_item(context, positioned_menu, _("Preferences"), status,
                       error);
}

} // namespace showcase

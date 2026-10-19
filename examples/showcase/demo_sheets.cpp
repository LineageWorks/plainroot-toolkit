#include "demo_sheets.hpp"
#include "i18n.hpp"

#include <plainroot/ui/content.h>

#include <string_view>

namespace showcase {
namespace {

void set_error(std::string *error) {
  if (error != nullptr) *error = _("unable to build the sheets showcase");
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error);
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget *paragraph(plainroot_ui_context *context,
                               const char *text) {
  auto *widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr ||
      plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr,
          nullptr) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget *button(plainroot_ui_context *context, const char *text,
                            plainroot_ui_button_activated_fn activated,
                            void *user_data) {
  return plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
}

plainroot_ui_widget *make_sheet(plainroot_ui_context *context,
                                const char *title_text,
                                const char *detail_text,
                                const char *action_text,
                                plainroot_ui_button_activated_fn action,
                                void *user_data) {
  auto *root = plainroot_ui_padding_create_v1(
      context, 24.0F, 24.0F, 24.0F, 24.0F, 0.0F);
  auto *sheet = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = paragraph(context, detail_text);
  auto *actions = plainroot_ui_alignment_create_v1(
      context, PLAINROOT_UI_ALIGN_END,
      PLAINROOT_UI_ALIGN_CENTER, 0.0F);
  auto *close = button(context, action_text, action, user_data);
  if (root == nullptr || sheet == nullptr || title == nullptr ||
      detail == nullptr ||
      actions == nullptr || close == nullptr ||
      plainroot_ui_button_set_style_v1(
          close, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(actions, close) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(sheet, title) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(sheet, detail) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(sheet, actions) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  if (plainroot_ui_widget_add_child_v1(root, sheet) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return root;
}

bool append_card(plainroot_ui_context *context, plainroot_ui_widget *parent,
                 const char *title_text, const char *detail_text,
                 const char *button_text,
                 plainroot_ui_button_activated_fn activated, void *user_data,
                 std::string *error) {
  auto *card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = paragraph(context, detail_text);
  auto *launch = button(context, button_text, activated, user_data);
  return card != nullptr && title != nullptr && detail != nullptr &&
         launch != nullptr &&
         plainroot_ui_button_set_style_v1(
             launch, PLAINROOT_UI_BUTTON_STYLE_OUTLINED) ==
             PLAINROOT_UI_RESULT_OK &&
         add_child(parent, card, error) &&
         add_child(card, title, error) && add_child(card, detail, error) &&
         add_child(card, launch, error);
}

} // namespace

bool append_sheets_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    plainroot_ui_button_activated_fn show_bottom_sheet,
    plainroot_ui_button_activated_fn show_end_sheet,
    plainroot_ui_button_activated_fn bottom_action,
    plainroot_ui_button_activated_fn end_action, void *user_data,
    plainroot_ui_widget **bottom_sheet, plainroot_ui_widget **end_sheet,
    plainroot_ui_widget **status_label, std::string *error) {
  if (context == nullptr || parent == nullptr || show_bottom_sheet == nullptr ||
      show_end_sheet == nullptr || bottom_sheet == nullptr ||
      bottom_action == nullptr || end_action == nullptr || end_sheet == nullptr ||
      status_label == nullptr) {
    set_error(error);
    return false;
  }

  auto *content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *sheet_cards = plainroot_ui_adaptive_grid_create_v1(
      context, 280.0F, 2, 16.0F, 16.0F, 0.0F);
  auto *heading = label(context, _("Sheets"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *introduction = paragraph(
      context, _("Sheets present supplementary content in a focused surface. "
                 "Use a bottom sheet for a compact task and an end sheet for "
                 "details alongside the current page."));
  auto *status = label(context, _("Choose a sheet example."),
                       PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *bottom = make_sheet(
      context, _("Share this item"),
      _("Choose how you would like to share this item. This is a showcase "
        "example; no data will be sent."),
      _("Copy link"), bottom_action, user_data);
  auto *end = make_sheet(
      context, _("Item details"),
      _("This side sheet keeps supplementary information close to the page "
        "while giving it room to breathe."),
      _("Done"), end_action, user_data);
  if (content == nullptr || sheet_cards == nullptr || heading == nullptr ||
      introduction == nullptr || status == nullptr || bottom == nullptr ||
      end == nullptr ||
      !add_child(parent, content, error) ||
      !add_child(content, heading, error) ||
      !add_child(content, introduction, error) ||
      !add_child(content, status, error) ||
      !add_child(content, sheet_cards, error) ||
      !append_card(context, sheet_cards, _("Bottom sheet"),
                   _("A modal sheet rises from the bottom for a focused, "
                     "short task."),
                   _("Show bottom sheet"), show_bottom_sheet, user_data,
                   error) ||
      !append_card(context, sheet_cards, _("Side sheet"),
                   _("A modal sheet enters from the logical end edge for "
                     "supplementary details."),
                   _("Show side sheet"), show_end_sheet, user_data, error))
    return false;

  *bottom_sheet = bottom;
  *end_sheet = end;
  *status_label = status;
  return true;
}

} // namespace showcase

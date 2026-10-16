#include "demo_cards.hpp"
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
    *error = _("unable to build the Cards showcase");
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

void chip_activated(void *user_data, plainroot_ui_widget *chip) {
  auto *feedback = static_cast<plainroot_ui_widget *>(user_data);
  if (feedback == nullptr || chip == nullptr)
    return;
  uint32_t selected = 0;
  const char *message = _("Action chip activated");
  if (plainroot_ui_chip_get_selected_v1(chip, &selected) ==
      PLAINROOT_UI_RESULT_OK)
    message = selected ? _("Filter selected") : _("Filter cleared");
  (void)plainroot_ui_widget_set_text_v1(
      feedback, message,
      static_cast<uint32_t>(std::string_view(message).size()));
}

bool append_chip(plainroot_ui_context *context, plainroot_ui_widget *parent,
                 uint32_t type, const char *text, uint32_t selected,
                 plainroot_ui_widget *feedback, std::string *error) {
  auto *chip = plainroot_ui_chip_create_v1(
      context, type, text, static_cast<uint32_t>(std::string_view(text).size()),
      selected, 0.0F, chip_activated, feedback);
  return chip != nullptr && add_child(parent, chip, error);
}

void input_chip_removed(void *user_data, plainroot_ui_widget *chip) {
  auto *parent = static_cast<plainroot_ui_widget *>(user_data);
  if (parent != nullptr && chip != nullptr)
    (void)plainroot_ui_widget_remove_child_v1(parent, chip);
}

bool append_input_chip(plainroot_ui_context *context,
                       plainroot_ui_widget *parent, const char *text,
                       std::string *error) {
  auto *chip = plainroot_ui_input_chip_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, input_chip_removed, parent);
  const char *tooltip = _("Remove token");
  const char *description =
      _("Press Enter, Space, Backspace, or Delete to remove this token.");
  return chip != nullptr &&
         plainroot_ui_widget_set_tooltip_v1(
             chip, tooltip,
             static_cast<uint32_t>(std::string_view(tooltip).size())) ==
             PLAINROOT_UI_RESULT_OK &&
         plainroot_ui_widget_set_accessible_description_v1(
             chip, description,
             static_cast<uint32_t>(std::string_view(description).size())) ==
             PLAINROOT_UI_RESULT_OK &&
         add_child(parent, chip, error);
}

bool append_card(plainroot_ui_context *context, plainroot_ui_widget *parent,
                 uint32_t variant, const char *title_text,
                 const char *description_text, std::string *error) {
  auto *card = plainroot_ui_card_create_v1(context, variant, 0.0F);
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *description = label(context, description_text,
                            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  return card != nullptr && title != nullptr && description != nullptr &&
         add_child(parent, card, error) && add_child(card, title, error) &&
         add_child(card, description, error);
}

} // namespace

bool append_cards_view(plainroot_ui_context *context,
                       plainroot_ui_widget *parent, std::string *error) {
  const char *introduction_text =
      _("Cards group related content. These non-interactive examples show the "
        "three Material 3 surface treatments.");
  auto *heading = label(context, _("Cards"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *introduction = plainroot_ui_label_create_v1(
      context, introduction_text,
      static_cast<uint32_t>(std::string_view(introduction_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto *examples = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto *chips_heading =
      label(context, _("Chips"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  const char *chips_introduction_text =
      _("Assist and suggestion chips perform actions. Filter chips toggle "
        "criteria on or off.");
  auto *chips_introduction = plainroot_ui_label_create_v1(
      context, chips_introduction_text,
      static_cast<uint32_t>(std::string_view(chips_introduction_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto *assist_heading =
      label(context, _("Assist"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *assist_chips = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto *filters_heading =
      label(context, _("Filters"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *filter_chips = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto *suggestions_heading =
      label(context, _("Suggestions"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *suggestion_chips =
      plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto *input_heading =
      label(context, _("Input chips"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  const char *input_introduction_text =
      _("Click the close icon, or focus a token and press Enter, Space, "
        "Backspace, or Delete to remove it.");
  auto *input_introduction = plainroot_ui_label_create_v1(
      context, input_introduction_text,
      static_cast<uint32_t>(std::string_view(input_introduction_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto *input_chips = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  const char *initial_feedback =
      _("Activate a chip to see its action or filter state here.");
  auto *feedback = plainroot_ui_label_create_v1(
      context, initial_feedback,
      static_cast<uint32_t>(std::string_view(initial_feedback).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (heading == nullptr || introduction == nullptr || examples == nullptr ||
      chips_heading == nullptr || chips_introduction == nullptr ||
      assist_heading == nullptr || assist_chips == nullptr ||
      filters_heading == nullptr || filter_chips == nullptr ||
      suggestions_heading == nullptr || suggestion_chips == nullptr ||
      input_heading == nullptr || input_introduction == nullptr ||
      input_chips == nullptr || feedback == nullptr ||
      !add_child(parent, heading, error) ||
      !add_child(parent, introduction, error) ||
      !add_child(parent, examples, error) ||
      !append_card(context, examples, PLAINROOT_UI_CARD_ELEVATED, _("Elevated"),
                   _("Uses the low surface container with a subtle shadow."),
                   error) ||
      !append_card(context, examples, PLAINROOT_UI_CARD_FILLED, _("Filled"),
                   _("Uses a higher surface container for emphasis."), error) ||
      !append_card(context, examples, PLAINROOT_UI_CARD_OUTLINED, _("Outlined"),
                   _("Uses the surface with an outline variant boundary."),
                   error) ||
      !add_child(parent, chips_heading, error) ||
      !add_child(parent, chips_introduction, error) ||
      !add_child(parent, assist_heading, error) ||
      !add_child(parent, assist_chips, error) ||
      !append_chip(context, assist_chips, PLAINROOT_UI_CHIP_ASSIST,
                   _("Add reminder"), 0, feedback, error) ||
      !append_chip(context, assist_chips, PLAINROOT_UI_CHIP_ASSIST,
                   _("Schedule event"), 0, feedback, error) ||
      !add_child(parent, filters_heading, error) ||
      !add_child(parent, filter_chips, error) ||
      !append_chip(context, filter_chips, PLAINROOT_UI_CHIP_FILTER, _("Work"),
                   1, feedback, error) ||
      !append_chip(context, filter_chips, PLAINROOT_UI_CHIP_FILTER,
                   _("Personal"), 0, feedback, error) ||
      !append_chip(context, filter_chips, PLAINROOT_UI_CHIP_FILTER, _("Travel"),
                   0, feedback, error) ||
      !add_child(parent, suggestions_heading, error) ||
      !add_child(parent, suggestion_chips, error) ||
      !append_chip(context, suggestion_chips, PLAINROOT_UI_CHIP_SUGGESTION,
                   _("Search nearby"), 0, feedback, error) ||
      !append_chip(context, suggestion_chips, PLAINROOT_UI_CHIP_SUGGESTION,
                   _("Try another query"), 0, feedback, error) ||
      !add_child(parent, input_heading, error) ||
      !add_child(parent, input_introduction, error) ||
      !add_child(parent, input_chips, error) ||
      !append_input_chip(context, input_chips, _("Work"), error) ||
      !append_input_chip(context, input_chips, _("Personal"), error) ||
      !append_input_chip(context, input_chips, _("Travel"), error) ||
      !add_child(parent, feedback, error))
    return false;
  return true;
}

} // namespace showcase

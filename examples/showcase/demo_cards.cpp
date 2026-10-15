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
  if (heading == nullptr || introduction == nullptr || examples == nullptr ||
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
                   error))
    return false;
  return true;
}

} // namespace showcase

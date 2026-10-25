#include "demo_motion.hpp"
#include "i18n.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/motion.h>

#include <string_view>

namespace showcase {
namespace {

void set_error(std::string* error) {
  if (error != nullptr) *error = _("unable to build the motion showcase");
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error);
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget* paragraph(plainroot_ui_context* context,
                               const char* text) {
  auto* widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr ||
      plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0U, nullptr, 0U, nullptr,
          nullptr) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget* button(plainroot_ui_context* context, const char* text,
                            plainroot_ui_button_activated_fn activated,
                            void* user_data, uint32_t style) {
  auto* widget = plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
  if (widget == nullptr ||
      plainroot_ui_button_set_style_v1(widget, style) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

bool add_adaptive_action_row(
    plainroot_ui_context* context, plainroot_ui_widget* parent,
    const char* first_label, plainroot_ui_button_activated_fn first_action,
    const char* second_label, plainroot_ui_button_activated_fn second_action,
    void* user_data, std::string* error) {
  auto* row = plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      520.0F, 8.0F, 0.0F);
  auto* first = button(context, first_label, first_action, user_data,
                       PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  auto* second = button(context, second_label, second_action, user_data,
                        PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  return row != nullptr && first != nullptr && second != nullptr &&
         add_child(parent, row, error) && add_child(row, first, error) &&
         add_child(row, second, error);
}

}  // namespace

bool append_motion_view(
    plainroot_ui_context* context, plainroot_ui_widget* parent,
    plainroot_ui_button_activated_fn fade_in,
    plainroot_ui_button_activated_fn fade_out,
    plainroot_ui_button_activated_fn crossfade,
    plainroot_ui_button_activated_fn navigate_forward,
    plainroot_ui_button_activated_fn navigate_backward,
    plainroot_ui_value_changed_fn reduced_motion_changed,
    plainroot_ui_value_changed_fn duration_scale_changed, void* user_data,
    plainroot_ui_widget** presence_sample,
    plainroot_ui_widget** crossfade_switcher_out, std::string* error) {
  if (context == nullptr || parent == nullptr || fade_in == nullptr ||
      fade_out == nullptr || crossfade == nullptr ||
      navigate_forward == nullptr || navigate_backward == nullptr ||
      reduced_motion_changed == nullptr || duration_scale_changed == nullptr ||
      presence_sample == nullptr || crossfade_switcher_out == nullptr) {
    set_error(error);
    return false;
  }

  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto* heading = label(context, _("Motion and transitions"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* introduction = paragraph(
      context,
      _("Destination changes use fade-through. Use these controls to replay a local fade or move through related pages with a shared-axis transition."));
  auto* motion_settings_card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* motion_settings_heading = label(
      context, _("Transition preview settings"),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* motion_settings_detail = paragraph(
      context,
      _("These controls affect the samples below only. A scale of 0 switches instantly; larger values run slower. The theme's reduced-motion setting is always respected."));
  auto* motion_settings_controls = plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      520.0F, 8.0F, 0.0F);
  const char* reduce_motion_label = _("Reduce motion for samples");
  auto* reduce_motion_switch = plainroot_ui_switch_create_v1(
      context, reduce_motion_label,
      static_cast<uint32_t>(std::string_view(reduce_motion_label).size()),
      0U, 1.0F, reduced_motion_changed, user_data);
  const char* duration_scale_label = _("Duration scale");
  auto* duration_scale_stepper = plainroot_ui_number_stepper_create_v1(
      context, duration_scale_label,
      static_cast<uint32_t>(std::string_view(duration_scale_label).size()),
      0.0, 2.0, 0.25, 1.0, 1.0F, duration_scale_changed, user_data);
  auto* presence_section = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* presence_heading = label(context, _("Fade visibility"),
                                 PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* presence_detail = paragraph(
      context,
      _("The sample stays in layout while fading out, then returns with the same retained state."));
  auto* presence = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* sample_title = label(context, _("A retained sample card"),
                             PLAINROOT_UI_COLOR_PRIMARY_V3);
  auto* sample_detail = paragraph(
      context,
      _("Replay either direction to inspect the transition more than once."));
  auto* navigation_card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* navigation_heading = label(context, _("Shared-axis navigation"),
                                   PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* navigation_detail = paragraph(
      context,
      _("Forward and backward are explicit intents. The inline motion mirrors for right-to-left locales."));
  auto* crossfade_card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* crossfade_heading = label(context, _("Crossfade between pages"),
                                  PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* crossfade_detail = paragraph(
      context,
      _("The current page fades out while the next one fades in."));
  auto* crossfade_switcher = plainroot_ui_view_switcher_create_v1(context, 0.0F);
  auto* first_sample = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* first_sample_title = label(context, _("First sample"),
                                   PLAINROOT_UI_COLOR_PRIMARY_V3);
  auto* second_sample = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto* second_sample_title = label(context, _("Second sample"),
                                    PLAINROOT_UI_COLOR_SECONDARY_V3);
  auto* crossfade_button = button(context, _("Switch sample"), crossfade,
                                   user_data,
                                   PLAINROOT_UI_BUTTON_STYLE_OUTLINED);

  if (content == nullptr || heading == nullptr || introduction == nullptr ||
      motion_settings_card == nullptr || motion_settings_heading == nullptr ||
      motion_settings_detail == nullptr || motion_settings_controls == nullptr ||
      reduce_motion_switch == nullptr || duration_scale_stepper == nullptr ||
      presence_section == nullptr || presence_heading == nullptr ||
      presence_detail == nullptr || presence == nullptr ||
      sample_title == nullptr || sample_detail == nullptr ||
      navigation_card == nullptr || navigation_heading == nullptr ||
      navigation_detail == nullptr || crossfade_card == nullptr ||
      crossfade_heading == nullptr || crossfade_detail == nullptr ||
      crossfade_switcher == nullptr || first_sample == nullptr ||
      first_sample_title == nullptr || second_sample == nullptr ||
      second_sample_title == nullptr || crossfade_button == nullptr ||
      !add_child(parent, content, error) || !add_child(content, heading, error) ||
      !add_child(content, introduction, error) ||
      !add_child(content, motion_settings_card, error) ||
      !add_child(motion_settings_card, motion_settings_heading, error) ||
      !add_child(motion_settings_card, motion_settings_detail, error) ||
      !add_child(motion_settings_card, motion_settings_controls, error) ||
      !add_child(motion_settings_controls, reduce_motion_switch, error) ||
      !add_child(motion_settings_controls, duration_scale_stepper, error) ||
      !add_child(content, presence_section, error) ||
      !add_child(presence_section, presence_heading, error) ||
      !add_child(presence_section, presence_detail, error) ||
      !add_child(presence_section, presence, error) ||
      !add_child(presence, sample_title, error) ||
      !add_child(presence, sample_detail, error) ||
      !add_adaptive_action_row(context, presence_section, _("Fade in"), fade_in,
                               _("Fade out"), fade_out, user_data, error) ||
      !add_child(content, navigation_card, error) ||
      !add_child(navigation_card, navigation_heading, error) ||
      !add_child(navigation_card, navigation_detail, error) ||
      !add_adaptive_action_row(context, navigation_card,
                               _("Forward to dialogs"), navigate_forward,
                               _("Back to icons and buttons"),
                               navigate_backward, user_data, error) ||
      !add_child(content, crossfade_card, error) ||
      !add_child(crossfade_card, crossfade_heading, error) ||
      !add_child(crossfade_card, crossfade_detail, error) ||
      !add_child(crossfade_card, crossfade_switcher, error) ||
      !add_child(crossfade_switcher, first_sample, error) ||
      !add_child(first_sample, first_sample_title, error) ||
      !add_child(crossfade_switcher, second_sample, error) ||
      !add_child(second_sample, second_sample_title, error) ||
      !add_child(crossfade_card, crossfade_button, error))
    return false;

  *presence_sample = presence;
  *crossfade_switcher_out = crossfade_switcher;
  return true;
}

}  // namespace showcase

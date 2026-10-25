#include "demo_motion.hpp"
#include "i18n.hpp"

#include <plainroot/render/render.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/motion.h>
#include <plainroot/ui/widgets.h>

#include <string_view>

namespace showcase {
namespace {

struct OverlapDrawingProfile {
  bool rounded_rectangles;
};

OverlapDrawingProfile kCircleDrawingProfile{false};
OverlapDrawingProfile kRectangleDrawingProfile{true};

bool append_shape(plainroot_render_command_list_v2* commands,
                  const plainroot_ui_theme_v1* theme, uint32_t type,
                  uint32_t color_role, float x, float y, float width,
                  float height, float opacity, float corner_radius = 0.0F) {
  if (commands == nullptr || theme == nullptr ||
      color_role >= PLAINROOT_UI_COLOR_ROLE_COUNT)
    return false;
  plainroot_render_command_v2 command{};
  command.struct_size = sizeof(command);
  command.base.struct_size = sizeof(command.base);
  command.base.type = type;
  command.base.x = x;
  command.base.y = y;
  command.base.width = width;
  command.base.height = height;
  command.base.corner_radius = corner_radius;
  for (size_t channel = 0; channel < 4; ++channel)
    command.base.color[channel] = theme->colors[color_role][channel];
  command.base.color[3] *= opacity;
  return plainroot_render_command_list_v2_emit(commands, &command) != 0;
}

int render_overlapping_shapes(void* user_data,
                              const plainroot_ui_rect_v1* bounds,
                              const plainroot_ui_theme_v1* theme,
                              plainroot_render_command_list_v2* commands) {
  if (user_data == nullptr || bounds == nullptr || theme == nullptr ||
      commands == nullptr)
    return 0;
  const auto* profile = static_cast<const OverlapDrawingProfile*>(user_data);
  const float size = profile->rounded_rectangles ? 42.0F : 46.0F;
  const float step = profile->rounded_rectangles ? 28.0F : 30.0F;
  const float y = bounds->y + (bounds->height - size) * 0.5F;
  const uint32_t type = profile->rounded_rectangles
                            ? PLAINROOT_RENDER_COMMAND_RECTANGLE
                            : PLAINROOT_RENDER_COMMAND_ELLIPSE;
  const float radius = profile->rounded_rectangles ? 11.0F : 0.0F;
  if (!append_shape(commands, theme, type, PLAINROOT_UI_COLOR_ACCENT,
                    bounds->x + 2.0F,
                    y + (profile->rounded_rectangles ? 0.0F : 5.0F), size, size,
                    0.78F, radius) ||
      !append_shape(commands, theme, type, PLAINROOT_UI_COLOR_DANGER,
                    bounds->x + 2.0F + step, y, size, size, 0.78F, radius) ||
      !append_shape(commands, theme, type, PLAINROOT_UI_COLOR_FOCUS,
                    bounds->x + 2.0F + step * 2.0F,
                    y + (profile->rounded_rectangles ? 0.0F : 5.0F), size, size,
                    0.78F, radius))
    return 0;

  plainroot_render_command_v2 arc{};
  arc.struct_size = sizeof(arc);
  arc.base.struct_size = sizeof(arc.base);
  arc.base.type = PLAINROOT_RENDER_COMMAND_ARC;
  arc.base.x = bounds->x + 35.0F;
  arc.base.y = bounds->y + 2.0F;
  arc.base.width = 42.0F;
  arc.base.height = 42.0F;
  arc.base.corner_radius = 3.0F;
  for (size_t channel = 0; channel < 4; ++channel)
    arc.base.color[channel] =
        theme->colors[PLAINROOT_UI_COLOR_TEXT_PRIMARY][channel];
  arc.uv[0] = 0.08F;
  arc.uv[1] = 0.7F;
  return plainroot_render_command_list_v2_emit(commands, &arc) != 0;
}

plainroot_ui_widget* overlapping_shapes_widget(plainroot_ui_context* context,
                                               OverlapDrawingProfile* profile) {
  auto* widget = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.0F, 0.0F);
  if (widget == nullptr ||
      plainroot_ui_widget_set_minimum_size_v1(widget, 116.0F, 56.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          widget, render_overlapping_shapes, profile) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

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
  auto* crossfade_card =
      plainroot_ui_card_create_v1(context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* crossfade_heading = label(context, _("Crossfade between pages"),
                                  PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* crossfade_detail =
      paragraph(context, _("The retained pages crossfade. Each card includes "
                           "overlapping custom-drawn shapes."));
  auto* crossfade_switcher =
      plainroot_ui_view_switcher_create_v1(context, 0.0F);
  auto* first_sample =
      plainroot_ui_card_create_v1(context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* first_sample_title = label(context, _("First sample"),
                                   PLAINROOT_UI_COLOR_PRIMARY_V3);
  auto* first_overlap_shapes =
      overlapping_shapes_widget(context, &kCircleDrawingProfile);
  auto* second_sample = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto* second_sample_title = label(context, _("Second sample"),
                                    PLAINROOT_UI_COLOR_SECONDARY_V3);
  auto* second_overlap_shapes =
      overlapping_shapes_widget(context, &kRectangleDrawingProfile);
  auto* crossfade_button = button(context, _("Switch sample"), crossfade,
                                   user_data,
                                   PLAINROOT_UI_BUTTON_STYLE_OUTLINED);

  if (content == nullptr || heading == nullptr || introduction == nullptr ||
      motion_settings_card == nullptr || motion_settings_heading == nullptr ||
      motion_settings_detail == nullptr ||
      motion_settings_controls == nullptr || reduce_motion_switch == nullptr ||
      duration_scale_stepper == nullptr || presence_section == nullptr ||
      presence_heading == nullptr || presence_detail == nullptr ||
      presence == nullptr || sample_title == nullptr ||
      sample_detail == nullptr || navigation_card == nullptr ||
      navigation_heading == nullptr || navigation_detail == nullptr ||
      crossfade_card == nullptr || crossfade_heading == nullptr ||
      crossfade_detail == nullptr || crossfade_switcher == nullptr ||
      first_sample == nullptr || first_sample_title == nullptr ||
      first_overlap_shapes == nullptr || second_sample == nullptr ||
      second_sample_title == nullptr || second_overlap_shapes == nullptr ||
      crossfade_button == nullptr || !add_child(parent, content, error) ||
      !add_child(content, heading, error) ||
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
      !add_child(first_sample, first_overlap_shapes, error) ||
      !add_child(crossfade_switcher, second_sample, error) ||
      !add_child(second_sample, second_sample_title, error) ||
      !add_child(second_sample, second_overlap_shapes, error) ||
      !add_child(crossfade_card, crossfade_button, error))
    return false;

  *presence_sample = presence;
  *crossfade_switcher_out = crossfade_switcher;
  return true;
}

}  // namespace showcase

#include "demo_status.hpp"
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
    *error = _("unable to build the progress and feedback showcase");
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget *button(plainroot_ui_context *context, const char *text,
                            plainroot_ui_button_activated_fn activated,
                            void *user_data) {
  return plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
}

bool set_accessible_name(plainroot_ui_widget *widget, const char *name) {
  return plainroot_ui_widget_set_accessible_name_v1(
             widget, name,
             static_cast<uint32_t>(std::string_view(name).size())) ==
         PLAINROOT_UI_RESULT_OK;
}

} // namespace

plainroot_ui_result_v1 set_feedback_status_message(
    plainroot_ui_context *context, plainroot_ui_widget *status_label,
    const char *message, bool announce) {
  if (context == nullptr || status_label == nullptr || message == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;

  const auto message_length =
      static_cast<uint32_t>(std::string_view(message).size());
  const auto text_result = plainroot_ui_widget_set_text_v1(
      status_label, message, message_length);
  if (text_result != PLAINROOT_UI_RESULT_OK || !announce)
    return text_result;

  return plainroot_ui_context_announce_accessibility_v1(
      context, status_label, message, message_length,
      PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
}

bool append_status_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    plainroot_ui_button_activated_fn show_action,
    plainroot_ui_button_activated_fn show_persistent,
    plainroot_ui_button_activated_fn dismiss,
    plainroot_ui_button_activated_fn snackbar_action,
    plainroot_ui_button_activated_fn toggle_indeterminate_progress,
    plainroot_ui_button_activated_fn stop_indeterminate_progress,
    plainroot_ui_button_activated_fn toggle_progress,
    plainroot_ui_button_activated_fn restart_progress, void *user_data,
    plainroot_ui_widget **action_snackbar,
    plainroot_ui_widget **persistent_snackbar,
    plainroot_ui_widget **status_label,
    plainroot_ui_widget **indeterminate_toggle_button,
    plainroot_ui_widget **indeterminate_linear_indicator,
    plainroot_ui_widget **indeterminate_circular_indicator,
    plainroot_ui_widget **indeterminate_wavy_linear_indicator,
    plainroot_ui_widget **indeterminate_wavy_circular_indicator,
    plainroot_ui_widget **progress_indicator,
    plainroot_ui_widget **determinate_circular_indicator,
    plainroot_ui_widget **determinate_wavy_linear_indicator,
    plainroot_ui_widget **determinate_wavy_circular_indicator,
    plainroot_ui_widget **progress_label,
    plainroot_ui_widget **wavy_progress_label,
    plainroot_ui_widget **progress_toggle_button, std::string *error) {
  if (context == nullptr || parent == nullptr || show_action == nullptr ||
      show_persistent == nullptr || dismiss == nullptr ||
      snackbar_action == nullptr || toggle_indeterminate_progress == nullptr ||
      stop_indeterminate_progress == nullptr || toggle_progress == nullptr ||
      restart_progress == nullptr ||
      action_snackbar == nullptr || persistent_snackbar == nullptr ||
      status_label == nullptr || indeterminate_toggle_button == nullptr ||
      indeterminate_linear_indicator == nullptr ||
      indeterminate_circular_indicator == nullptr ||
      indeterminate_wavy_linear_indicator == nullptr ||
      indeterminate_wavy_circular_indicator == nullptr ||
      progress_indicator == nullptr ||
      determinate_circular_indicator == nullptr ||
      determinate_wavy_linear_indicator == nullptr ||
      determinate_wavy_circular_indicator == nullptr ||
      progress_label == nullptr || wavy_progress_label == nullptr ||
      progress_toggle_button == nullptr)
    return false;

  auto *content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *title = label(context, _("Progress and feedback"),
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *detail = label(
      context,
      _("Progress indicators show task status without adding another blocking dialog."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *progress_heading = label(context, _("Progress indicators"),
                                 PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *indeterminate_heading = label(context, _("Indeterminate progress"),
                                      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *indeterminate_standard_heading = label(
      context, _("Standard"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *indeterminate_linear = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_LINEAR, 0U, 0.0F, 1.0F);
  auto *indeterminate_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto *indeterminate_circular = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_CIRCULAR, 0U, 0.0F, 0.0F);
  auto *wavy_indeterminate_heading = label(
      context, _("Wavy"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *wavy_indeterminate_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto *indeterminate_wavy_linear = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_LINEAR, 0U, 0.0F, 1.0F);
  auto *indeterminate_wavy_circular =
      plainroot_ui_progress_indicator_create_v1(
          context, PLAINROOT_UI_PROGRESS_CIRCULAR, 0U, 0.0F, 0.0F);
  auto *wavy_determinate_heading = label(
      context, _("Wavy"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *wavy_determinate_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto *determinate_wavy_linear = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_LINEAR, 1U, 0.0F, 1.0F);
  auto *wavy_progress_value_label = label(context, "0%",
                                          PLAINROOT_UI_COLOR_PRIMARY_V3);
  auto *determinate_wavy_circular = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_CIRCULAR, 1U, 0.0F, 0.0F);
  auto *indeterminate_actions =
      plainroot_ui_wrap_create_v1(context, 12.0F, 8.0F, 0.0F);
  auto *toggle_indeterminate_button = button(
      context, _("Pause"), toggle_indeterminate_progress, user_data);
  auto *stop_indeterminate_button = button(context, _("Stop"),
                                           stop_indeterminate_progress,
                                           user_data);
  auto *determinate_heading = label(context, _("Determinate progress"),
                                    PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *determinate_standard_heading = label(
      context, _("Standard"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *determinate_linear = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_LINEAR, 1U, 0.0F, 1.0F);
  auto *progress_value_label = label(context, "0%",
                                     PLAINROOT_UI_COLOR_PRIMARY_V3);
  auto *determinate_row = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  auto *progress_actions = plainroot_ui_wrap_create_v1(
      context, 12.0F, 8.0F, 0.0F);
  auto *toggle_progress_button = button(context, _("Start progress"),
                                        toggle_progress, user_data);
  auto *restart_progress_button = button(context, _("Restart progress"),
                                         restart_progress, user_data);
  auto *determinate_circular = plainroot_ui_progress_indicator_create_v1(
      context, PLAINROOT_UI_PROGRESS_CIRCULAR, 1U, 0.0F, 0.0F);
  auto *snackbar_heading = label(context, _("Snackbars"),
                                  PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *snackbar_detail = label(
      context,
      _("Snackbars provide brief updates and allow a single optional action."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *actions = plainroot_ui_wrap_create_v1(context, 12.0F, 8.0F, 0.0F);
  auto *show_action_button = button(context, _("Show snackbar with action"),
                                    show_action, user_data);
  auto *show_persistent_button = button(
      context, _("Show persistent snackbar"), show_persistent, user_data);
  auto *dismiss_button = button(context, _("Dismiss snackbar"), dismiss,
                                user_data);
  *action_snackbar = plainroot_ui_snackbar_create_v1(
      context, _("File saved"),
      static_cast<uint32_t>(std::string_view(_("File saved")).size()),
      _("Undo"), static_cast<uint32_t>(std::string_view(_("Undo")).size()),
      snackbar_action, user_data);
  *persistent_snackbar = plainroot_ui_snackbar_create_v1(
      context, _("Synchronization complete"),
      static_cast<uint32_t>(
          std::string_view(_("Synchronization complete")).size()),
      nullptr, 0U, nullptr, nullptr);
  *status_label = label(context, _("Choose a snackbar example."),
                        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);

  if (content == nullptr || title == nullptr || detail == nullptr ||
      progress_heading == nullptr || determinate_heading == nullptr ||
      determinate_linear == nullptr || progress_value_label == nullptr ||
      indeterminate_standard_heading == nullptr ||
      determinate_standard_heading == nullptr ||
      wavy_progress_value_label == nullptr ||
      determinate_row == nullptr || progress_actions == nullptr ||
      toggle_progress_button == nullptr || restart_progress_button == nullptr ||
      determinate_circular == nullptr || indeterminate_heading == nullptr ||
      indeterminate_linear == nullptr || indeterminate_row == nullptr ||
      indeterminate_circular == nullptr || indeterminate_actions == nullptr ||
      wavy_indeterminate_heading == nullptr ||
      wavy_indeterminate_row == nullptr || indeterminate_wavy_linear == nullptr ||
      indeterminate_wavy_circular == nullptr ||
      wavy_determinate_heading == nullptr || wavy_determinate_row == nullptr ||
      determinate_wavy_linear == nullptr || determinate_wavy_circular == nullptr ||
      toggle_indeterminate_button == nullptr ||
      stop_indeterminate_button == nullptr || snackbar_heading == nullptr ||
      snackbar_detail == nullptr || actions == nullptr ||
      show_action_button == nullptr || show_persistent_button == nullptr ||
      dismiss_button == nullptr || *action_snackbar == nullptr ||
      *persistent_snackbar == nullptr || *status_label == nullptr ||
      !set_accessible_name(determinate_linear,
                           _("Sample task progress, linear")) ||
      !set_accessible_name(determinate_circular,
                           _("Sample task progress, circular")) ||
      !set_accessible_name(indeterminate_linear, _("Loading progress")) ||
      !set_accessible_name(indeterminate_circular, _("Background task progress")) ||
      plainroot_ui_progress_indicator_set_style_v1(
          indeterminate_wavy_linear, PLAINROOT_UI_PROGRESS_STYLE_WAVY) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_progress_indicator_set_style_v1(
          indeterminate_wavy_circular, PLAINROOT_UI_PROGRESS_STYLE_WAVY) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_progress_indicator_set_style_v1(
          determinate_wavy_linear, PLAINROOT_UI_PROGRESS_STYLE_WAVY) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_progress_indicator_set_style_v1(
          determinate_wavy_circular, PLAINROOT_UI_PROGRESS_STYLE_WAVY) !=
          PLAINROOT_UI_RESULT_OK ||
      !set_accessible_name(indeterminate_wavy_linear,
                           _("Wavy loading progress")) ||
      !set_accessible_name(indeterminate_wavy_circular,
                           _("Wavy background task progress")) ||
      !set_accessible_name(determinate_wavy_linear,
                           _("Wavy sample task progress, linear")) ||
      !set_accessible_name(determinate_wavy_circular,
                           _("Wavy sample task progress, circular")) ||
      !add_child(parent, content, error) || !add_child(content, title, error) ||
      !add_child(content, detail, error) ||
      !add_child(content, progress_heading, error) ||
      !add_child(content, indeterminate_heading, error) ||
      !add_child(content, indeterminate_standard_heading, error) ||
      !add_child(content, indeterminate_row, error) ||
      !add_child(indeterminate_row, indeterminate_linear, error) ||
      !add_child(indeterminate_row, indeterminate_circular, error) ||
      !add_child(content, wavy_indeterminate_heading, error) ||
      !add_child(content, wavy_indeterminate_row, error) ||
      !add_child(wavy_indeterminate_row, indeterminate_wavy_linear, error) ||
      !add_child(wavy_indeterminate_row, indeterminate_wavy_circular, error) ||
      !add_child(content, indeterminate_actions, error) ||
      !add_child(indeterminate_actions, toggle_indeterminate_button, error) ||
      !add_child(indeterminate_actions, stop_indeterminate_button, error) ||
      !add_child(content, determinate_heading, error) ||
      !add_child(content, determinate_standard_heading, error) ||
      !add_child(content, determinate_row, error) ||
      !add_child(determinate_row, determinate_linear, error) ||
      !add_child(determinate_row, progress_value_label, error) ||
      !add_child(determinate_row, determinate_circular, error) ||
      !add_child(content, wavy_determinate_heading, error) ||
      !add_child(content, wavy_determinate_row, error) ||
      !add_child(wavy_determinate_row, determinate_wavy_linear, error) ||
      !add_child(wavy_determinate_row, wavy_progress_value_label, error) ||
      !add_child(wavy_determinate_row, determinate_wavy_circular, error) ||
      !add_child(content, progress_actions, error) ||
      !add_child(progress_actions, toggle_progress_button, error) ||
      !add_child(progress_actions, restart_progress_button, error) ||
      !add_child(content, snackbar_heading, error) ||
      !add_child(content, snackbar_detail, error) ||
      !add_child(content, actions, error) ||
      !add_child(actions, show_action_button, error) ||
      !add_child(actions, show_persistent_button, error) ||
      !add_child(actions, dismiss_button, error) ||
      !add_child(content, *status_label, error))
    return false;
  *indeterminate_linear_indicator = indeterminate_linear;
  *indeterminate_circular_indicator = indeterminate_circular;
  *indeterminate_toggle_button = toggle_indeterminate_button;
  *indeterminate_wavy_linear_indicator = indeterminate_wavy_linear;
  *indeterminate_wavy_circular_indicator = indeterminate_wavy_circular;
  *progress_indicator = determinate_linear;
  *determinate_circular_indicator = determinate_circular;
  *determinate_wavy_linear_indicator = determinate_wavy_linear;
  *determinate_wavy_circular_indicator = determinate_wavy_circular;
  *progress_label = progress_value_label;
  *wavy_progress_label = wavy_progress_value_label;
  *progress_toggle_button = toggle_progress_button;
  return true;
}

} // namespace showcase

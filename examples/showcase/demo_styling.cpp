#include "demo_styling.hpp"
#include "i18n.hpp"

#include <plainroot/core/filesystem.hpp>
#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>

#include <array>
#include <cstdlib>
#include <string>
#include <string_view>

#ifndef SHOWCASE_STYLESHEET_PATH
#define SHOWCASE_STYLESHEET_PATH "examples/showcase/styles/showcase.css"
#endif

namespace showcase {
namespace {

constexpr size_t kMaxStylesheetBytes = 1024 * 1024;

constexpr std::string_view kCardCss =
    ".style-card {\n"
    "  background-color: var(--plainroot-color-surface-container);\n"
    "  border-color: var(--plainroot-color-outline);\n"
    "  border-width: 1px;\n"
    "  border-radius: 14px;\n"
    "  padding: var(--plainroot-space-4);\n"
    "}\n"
    "\n"
    ".style-card:hover {\n"
    "  background-color: var(--plainroot-color-surface);\n"
    "}\n";

constexpr std::string_view kButtonCss =
    "button.style-action {\n"
    "  color: var(--plainroot-color-on-primary);\n"
    "  background-color: var(--plainroot-color-primary);\n"
    "  border-color: var(--plainroot-color-outline);\n"
    "  border-width: 1px;\n"
    "  border-radius: 12px;\n"
    "}\n"
    "\n"
    "button.style-action:hover {\n"
    "  color: var(--plainroot-color-on-surface);\n"
    "  background-color: var(--plainroot-color-surface);\n"
    "}\n"
    "\n"
    "button.style-action:focus {\n"
    "  border-width: 3px;\n"
    "}\n"
    "\n"
    "button.style-action:active {\n"
    "  color: var(--plainroot-color-on-surface);\n"
    "  background-color: var(--plainroot-color-surface-container);\n"
    "}\n";

constexpr std::string_view kColorRolesCss =
    "button.role-primary {\n"
    "  color: var(--plainroot-color-on-primary);\n"
    "  background-color: var(--plainroot-color-primary);\n"
    "}\n"
    "button.role-secondary {\n"
    "  color: var(--plainroot-color-on-secondary);\n"
    "  background-color: var(--plainroot-color-secondary);\n"
    "}\n"
    "button.role-tertiary {\n"
    "  color: var(--plainroot-color-on-tertiary);\n"
    "  background-color: var(--plainroot-color-tertiary);\n"
    "}\n"
    "button.role-danger {\n"
    "  color: var(--plainroot-color-on-danger);\n"
    "  background-color: var(--plainroot-color-danger);\n"
    "}\n"
    "button.role-success {\n"
    "  color: var(--plainroot-color-on-success);\n"
    "  background-color: var(--plainroot-color-success);\n"
    "}\n"
    "button.role-warning {\n"
    "  color: var(--plainroot-color-on-warning);\n"
    "  background-color: var(--plainroot-color-warning);\n"
    "}\n"
    "button.role-info {\n"
    "  color: var(--plainroot-color-on-info);\n"
    "  background-color: var(--plainroot-color-info);\n"
    "}\n"
    "label.text-on-surface {\n"
    "  color: var(--plainroot-color-on-surface);\n"
    "}\n"
    "label.text-on-surface-variant {\n"
    "  color: var(--plainroot-color-on-surface-variant);\n"
    "}\n"
    "label.text-primary {\n"
    "  color: var(--plainroot-color-primary);\n"
    "}\n"
    "label.text-tertiary {\n"
    "  color: var(--plainroot-color-tertiary);\n"
    "}\n"
    "label.text-danger {\n"
    "  color: var(--plainroot-color-danger);\n"
    "}\n"
    "label.text-success {\n"
    "  color: var(--plainroot-color-success);\n"
    "}\n"
    "label.text-warning {\n"
    "  color: var(--plainroot-color-warning);\n"
    "}\n"
    "label.text-info {\n"
    "  color: var(--plainroot-color-info);\n"
    "}\n";

constexpr std::string_view kSpacingCss = ".style-stack {\n"
                                         "  gap: var(--plainroot-space-4);\n"
                                         "}\n";

constexpr std::string_view kResponsiveCss =
    "@media (width < 600px) {\n"
    "  .responsive-card { padding: var(--plainroot-space-2); }\n"
    "}\n"
    "@media (width >= 600px) and (width < 840px) {\n"
    "  .responsive-card { padding: var(--plainroot-space-4); }\n"
    "}\n"
    "@media (min-width: 840px) {\n"
    "  .responsive-card { padding: var(--plainroot-space-6); }\n"
    "}\n";

constexpr std::string_view kTypographyMotionCss =
    "label.style-title-large {\n"
    "  font-role: var(--plainroot-type-title-large);\n"
    "}\n"
    "label.style-body-small {\n"
    "  font-role: var(--plainroot-type-body-small);\n"
    "}\n"
    "button.style-motion {\n"
    "  opacity: 1;\n"
    "  transition: opacity var(--plainroot-motion-duration-short) "
    "var(--plainroot-motion-easing-standard);\n"
    "}\n"
    "button.style-motion:hover { opacity: 0.72; }\n";

bool read_stylesheet(std::string *stylesheet, std::string *error) {
  const char *override_path =
      std::getenv("PLAINROOT_TOOLKIT_SHOWCASE_STYLESHEET");
  const char *path = override_path != nullptr && override_path[0] != '\0'
                         ? override_path
                         : SHOWCASE_STYLESHEET_PATH;
  plainroot::core::filesystem::Buffer buffer;
  const auto result = plainroot::core::filesystem::read_bytes(
      path, buffer,
      plainroot::core::filesystem::ReadOptions{kMaxStylesheetBytes});
  if (result == PLAINROOT_CORE_FS_TOO_LARGE) {
    if (error != nullptr)
      *error = _("showcase stylesheet is too large");
    return false;
  }
  if (result != PLAINROOT_CORE_FS_OK) {
    if (error != nullptr)
      *error = _("unable to open showcase stylesheet: ");
    if (error != nullptr)
      error->append(path);
    return false;
  }
  stylesheet->assign(buffer.text());
  return true;
}

void set_error(std::string *error, std::string_view message) {
  if (error != nullptr)
    *error = message;
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error, _("unable to build the styling showcase"));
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
  std::string_view style_class;
};

bool append_color_button(plainroot_ui_context *context,
                         plainroot_ui_widget *parent,
                         const ColorRoleSample &sample, std::string *error) {
  const std::string_view text(sample.text);
  auto *button = plainroot_ui_button_create_v1(
      context, text.data(), static_cast<uint32_t>(text.size()), 0.0F, nullptr,
      nullptr);
  if (button == nullptr ||
      plainroot_ui_button_set_style_v1(
          button, PLAINROOT_UI_BUTTON_STYLE_FILLED) != PLAINROOT_UI_RESULT_OK ||
      !set_classes(button, sample.style_class)) {
    set_error(error, _("unable to build the styling showcase"));
    return false;
  }
  return add_child(parent, button, error);
}

bool append_color_label(plainroot_ui_context *context,
                        plainroot_ui_widget *parent,
                        const ColorRoleSample &sample, std::string *error) {
  auto *text = label(context, sample.text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  if (text == nullptr || !set_classes(text, sample.style_class)) {
    set_error(error, _("unable to build the styling showcase"));
    return false;
  }
  return add_child(parent, text, error);
}

plainroot_ui_widget *code(plainroot_ui_context *context,
                          std::string_view snippet) {
  return plainroot_ui_code_block_create_v1(
      context, snippet.data(), static_cast<uint32_t>(snippet.size()), 0.0F, 8,
      0.0F);
}

bool append_example(plainroot_ui_context *context, plainroot_ui_widget *parent,
                    const char *title_text, const char *description_text,
                    plainroot_ui_widget *preview, std::string_view snippet,
                    std::string *error) {
  auto *card = plainroot_ui_padding_create_v1(context, 16, 16, 16, 16, 0.0F);
  auto *body = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL,
                                          8.0F, 0.0F);
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *description = label(context, description_text,
                            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *preview_code = plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL, 900.0F,
      12.0F, 0.0F);
  auto *preview_column = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto *code_column = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto *snippet_widget = code(context, snippet);
  if (preview_code == nullptr || preview_column == nullptr ||
      code_column == nullptr || snippet_widget == nullptr ||
      !add_child(parent, card, error) || !add_child(card, body, error) ||
      !add_child(body, title, error) || !add_child(body, description, error) ||
      !add_child(body, preview_code, error) ||
      !add_child(preview_code, preview_column, error) ||
      !add_child(preview_code, code_column, error) ||
      !add_child(preview_column, preview, error) ||
      !add_child(code_column, snippet_widget, error))
    return false;
  return true;
}

} // namespace

bool configure_styling(plainroot_ui_context *context, std::string *error) {
  std::string stylesheet;
  if (!read_stylesheet(&stylesheet, error))
    return false;
  if (plainroot_ui_context_set_stylesheet_v1(context, stylesheet.data(),
                                             stylesheet.size()) ==
      PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to parse showcase stylesheet");
  return false;
}

bool append_styling_view(plainroot_ui_context *context,
                         plainroot_ui_widget *parent, std::string *error) {
  auto *heading = label(context, _("Style the toolkit with CSS"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *introduction = label(
      context,
      _("Each example pairs a live widget with the CSS rules that style it. "
        "Theme variables keep colors and spacing consistent across themes."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *examples = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);

  auto *card_preview =
      plainroot_ui_padding_create_v1(context, 0, 0, 0, 0, 0.0F);
  auto *card_label =
      label(context, _("Surface container"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *card_detail = label(
      context, _("Semantic colors, a subtle outline, and theme-based padding."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *card_preview_content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);

  auto *button_preview =
      plainroot_ui_wrap_create_v1(context, 12.0F, 8.0F, 0.0F);
  auto *action = plainroot_ui_button_create_v1(
      context, _("Try hover, focus, or press"),
      static_cast<uint32_t>(
          std::string_view(_("Try hover, focus, or press")).size()),
      0.0F, nullptr, nullptr);
  auto *button_hint = label(context, _("Tab to focus the button"),
                            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);

  auto *spacing_preview =
      plainroot_ui_wrap_create_v1(context, 0.0F, 0.0F, 0.0F);
  auto *spacing_one = plainroot_ui_button_create_v1(
      context, _("First"),
      static_cast<uint32_t>(std::string_view(_("First")).size()), 0.0F, nullptr,
      nullptr);
  auto *spacing_two = plainroot_ui_button_create_v1(
      context, _("Second"),
      static_cast<uint32_t>(std::string_view(_("Second")).size()), 0.0F,
      nullptr, nullptr);
  auto *spacing_three = plainroot_ui_button_create_v1(
      context, _("Third"),
      static_cast<uint32_t>(std::string_view(_("Third")).size()), 0.0F, nullptr,
      nullptr);

  auto *responsive_preview = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto *responsive_label = label(
      context, _("Resize the window to see the card padding change."),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3);

  auto *typography_motion_preview = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto *title_role = label(context, _("Title large"),
                           PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *body_role = label(context, _("Body small"),
                          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *motion_button = plainroot_ui_button_create_v1(
      context, _("Hover to see opacity transition"),
      static_cast<uint32_t>(
          std::string_view(_("Hover to see opacity transition")).size()),
      0.0F, nullptr, nullptr);

  auto *color_roles_preview = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto *button_roles_heading =
      label(context, _("Button color roles"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *button_roles_row =
      plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto *text_roles_heading =
      label(context, _("Text color roles"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *text_roles_row = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);

  const std::array button_role_samples{
      ColorRoleSample{_("Primary"), "role-primary"},
      ColorRoleSample{_("Secondary"), "role-secondary"},
      ColorRoleSample{_("Tertiary"), "role-tertiary"},
      ColorRoleSample{_("Danger"), "role-danger"},
      ColorRoleSample{_("Success"), "role-success"},
      ColorRoleSample{_("Warning"), "role-warning"},
      ColorRoleSample{_("Info"), "role-info"},
  };
  const std::array text_role_samples{
      ColorRoleSample{_("On surface"), "text-on-surface"},
      ColorRoleSample{_("On surface variant"), "text-on-surface-variant"},
      ColorRoleSample{_("Primary"), "text-primary"},
      ColorRoleSample{_("Tertiary"), "text-tertiary"},
      ColorRoleSample{_("Error"), "text-danger"},
      ColorRoleSample{_("Success"), "text-success"},
      ColorRoleSample{_("Warning"), "text-warning"},
      ColorRoleSample{_("Info"), "text-info"},
  };

  if (heading == nullptr || introduction == nullptr || examples == nullptr ||
      card_preview == nullptr || card_label == nullptr ||
      card_detail == nullptr || card_preview_content == nullptr ||
      button_preview == nullptr || action == nullptr ||
      button_hint == nullptr || spacing_preview == nullptr ||
      spacing_one == nullptr || spacing_two == nullptr ||
      spacing_three == nullptr || responsive_preview == nullptr ||
      responsive_label == nullptr || typography_motion_preview == nullptr ||
      title_role == nullptr || body_role == nullptr || motion_button == nullptr ||
      color_roles_preview == nullptr ||
      button_roles_heading == nullptr || button_roles_row == nullptr ||
      text_roles_heading == nullptr || text_roles_row == nullptr ||
      !set_classes(card_preview, "style-card") ||
      !set_classes(card_preview_content, "style-stack") ||
      !set_classes(action, "style-action") ||
      !set_classes(spacing_preview, "style-stack") ||
      !set_classes(responsive_preview, "responsive-card") ||
      !set_classes(title_role, "style-title-large") ||
      !set_classes(body_role, "style-body-small") ||
      !set_classes(motion_button, "style-motion") ||
      !add_child(parent, heading, error) ||
      !add_child(parent, introduction, error) ||
      !add_child(parent, examples, error) ||
      !add_child(card_preview, card_preview_content, error) ||
      !add_child(card_preview_content, card_label, error) ||
      !add_child(card_preview_content, card_detail, error) ||
      !add_child(button_preview, action, error) ||
      !add_child(button_preview, button_hint, error) ||
      !add_child(spacing_preview, spacing_one, error) ||
      !add_child(spacing_preview, spacing_two, error) ||
      !add_child(spacing_preview, spacing_three, error) ||
      !add_child(responsive_preview, responsive_label, error) ||
      !add_child(typography_motion_preview, title_role, error) ||
      !add_child(typography_motion_preview, body_role, error) ||
      !add_child(typography_motion_preview, motion_button, error) ||
      !append_example(context, examples, _("Cards and theme tokens"),
                      _("Use semantic color and spacing variables to adapt "
                        "with the active theme."),
                      card_preview, kCardCss, error) ||
      !append_example(context, examples, _("Button interaction states"),
                      _("State selectors let hover, keyboard focus, and press "
                        "each have clear feedback."),
                      button_preview, kButtonCss, error) ||
      !append_example(context, examples, _("Consistent spacing"),
                      _("A single gap rule keeps controls evenly spaced as "
                        "content changes."),
                      spacing_preview, kSpacingCss, error) ||
      !append_example(context, examples, _("Window-size media rules"),
                      _("Spacing changes at compact, medium, and expanded "
                        "logical widths."),
                      responsive_preview, kResponsiveCss, error) ||
      !append_example(context, examples, _("Typography and motion tokens"),
                      _("Semantic type roles adapt to width. Opacity feedback "
                        "uses the active motion and reduced-motion settings."),
                      typography_motion_preview, kTypographyMotionCss, error))
    return false;

  if (!add_child(color_roles_preview, button_roles_heading, error) ||
      !add_child(color_roles_preview, button_roles_row, error) ||
      !add_child(color_roles_preview, text_roles_heading, error) ||
      !add_child(color_roles_preview, text_roles_row, error))
    return false;
  for (const auto &sample : button_role_samples)
    if (!append_color_button(context, button_roles_row, sample, error))
      return false;
  for (const auto &sample : text_role_samples)
    if (!append_color_label(context, text_roles_row, sample, error))
      return false;
  return append_example(
      context, examples, _("Semantic color roles"),
      _("Pair button labels with their matching on-colors. Keep regular text "
        "on surface roles; use error for destructive actions. Success, "
        "warning, and info are additional Plainroot status roles."),
      color_roles_preview, kColorRolesCss, error);
}

} // namespace showcase

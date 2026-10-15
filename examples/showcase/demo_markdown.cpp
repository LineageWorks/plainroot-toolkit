#include "demo_markdown.hpp"
#include "i18n.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/mdviewer.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>

#ifndef SHOWCASE_TOOLKIT_README_PATH
#define SHOWCASE_TOOLKIT_README_PATH "plainroot-toolkit/README.md"
#endif

namespace showcase {
namespace {

void set_error(std::string *error, std::string_view message) {
  if (error != nullptr)
    *error = message;
}

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error, _("unable to build the Markdown showcase view"));
  return false;
}

void link_activated(void *, const char *uri, uint32_t length) {
  std::fprintf(stderr, "%s %.*s\n", _("Markdown link:"),
               static_cast<int>(length), uri);
}

bool read_toolkit_readme(std::string *source, std::string *error) {
  std::ifstream file(SHOWCASE_TOOLKIT_README_PATH, std::ios::binary);
  if (!file) {
    set_error(error, _("unable to open plainroot-toolkit/README.md"));
    return false;
  }
  source->assign(std::istreambuf_iterator<char>(file),
                 std::istreambuf_iterator<char>());
  if (file.bad() || source->empty()) {
    set_error(error, _("unable to read plainroot-toolkit/README.md"));
    return false;
  }
  if (source->size() > std::numeric_limits<uint32_t>::max()) {
    set_error(error, _("plainroot-toolkit/README.md is too large to display"));
    return false;
  }
  return true;
}

} // namespace

bool append_markdown_view(plainroot_ui_context *context,
                          plainroot_ui_widget *parent, std::string *error) {
  std::string source;
  if (!read_toolkit_readme(&source, error))
    return false;

  const char *description_text = _("Browse the toolkit README as Markdown "
                                   "source or as a rendered document.");
  auto *heading = plainroot_ui_label_create_v1(
      context, _("Markdown viewer"),
      static_cast<uint32_t>(std::string_view(_("Markdown viewer")).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto *description = plainroot_ui_label_create_v1(
      context, description_text,
      static_cast<uint32_t>(std::string_view(description_text).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto *tabs = plainroot_ui_tabs_create_v1(context, 0.0F);
  auto *source_tab = plainroot_ui_tab_create_v1(
      context, _("Source"),
      static_cast<uint32_t>(std::string_view(_("Source")).size()));
  auto *preview_tab = plainroot_ui_tab_create_v1(
      context, _("Preview"),
      static_cast<uint32_t>(std::string_view(_("Preview")).size()));
  auto *source_page = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto *preview_page = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto *code = plainroot_ui_code_block_create_v1(
      context, source.data(), static_cast<uint32_t>(source.size()), 0.0F, 14,
      0.0F);

  plainroot_ui_widget *preview = nullptr;
  plainroot_ui_mdviewer_options_v1 options{};
  options.struct_size = sizeof(options);
  options.extensions =
      PLAINROOT_UI_MDVIEWER_TABLES | PLAINROOT_UI_MDVIEWER_STRIKETHROUGH |
      PLAINROOT_UI_MDVIEWER_TASK_LISTS | PLAINROOT_UI_MDVIEWER_ADMONITIONS;
  options.block_spacing = 10.0F;
  options.code_viewport_width = 540.0F;
  options.code_visible_lines = 5;
  options.link_activated = link_activated;

  if (plainroot_ui_mdviewer_create_v1(
          context, source.data(), static_cast<uint32_t>(source.size()),
          &options, &preview) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to render plainroot-toolkit/README.md"));
    return false;
  }

  return heading != nullptr && description != nullptr && tabs != nullptr &&
         source_tab != nullptr && preview_tab != nullptr &&
         source_page != nullptr && preview_page != nullptr && code != nullptr &&
         preview != nullptr && add_child(parent, heading, error) &&
         add_child(parent, description, error) &&
         add_child(parent, tabs, error) && add_child(tabs, source_tab, error) &&
         add_child(tabs, preview_tab, error) &&
         add_child(source_tab, source_page, error) &&
         add_child(preview_tab, preview_page, error) &&
         add_child(source_page, code, error) &&
         add_child(preview_page, preview, error);
}

} // namespace showcase

#include "demo_markdown.hpp"
#include "i18n.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/mdviewer.h>
#include <plainroot/core/filesystem.hpp>

#include <cstdio>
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

std::string markdown_translation_tag(std::string_view path) {
  const size_t filename_start = path.find_last_of("/\\");
  const std::string_view filename = filename_start == std::string_view::npos
      ? path : path.substr(filename_start + 1);
  const size_t translated_suffix = filename.rfind(".md.");
  if (translated_suffix != std::string_view::npos)
    return std::string(filename.substr(translated_suffix + 4));
  if (!filename.ends_with(".md")) return {};
  const auto base = filename.substr(0, filename.size() - 3);
  const size_t language_separator = base.find_last_of('.');
  return language_separator == std::string_view::npos
      ? std::string{} : std::string(base.substr(language_separator + 1));
}

uint32_t markdown_text_direction(std::string_view path) {
  const auto language = markdown_translation_tag(path);
  return language.empty() ||
                 plainroot_i18n_get_layout_direction_for_tag_v1(
                     language.c_str()) != PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
      ? PLAINROOT_UI_TEXT_LTR : PLAINROOT_UI_TEXT_RTL;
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

bool read_markdown_file(std::string_view path, std::string *source,
                        std::string *error) {
  plainroot::core::filesystem::Buffer buffer;
  const auto result = plainroot::core::filesystem::read_bytes(
      path, buffer,
      plainroot::core::filesystem::ReadOptions{
          std::numeric_limits<uint32_t>::max()});
  if (result == PLAINROOT_CORE_FS_TOO_LARGE) {
    set_error(error, _("plainroot-toolkit/README.md is too large to display"));
    return false;
  }
  if (result != PLAINROOT_CORE_FS_OK) {
    set_error(error, _("unable to open plainroot-toolkit/README.md"));
    return false;
  }
  const auto contents = buffer.text();
  if (contents.empty()) {
    set_error(error, _("unable to read plainroot-toolkit/README.md"));
    return false;
  }
  source->assign(contents);
  return true;
}

bool append_markdown_document(plainroot_ui_context *context,
                              plainroot_ui_widget *documents,
                              std::string_view path,
                              std::string_view language_name,
                              std::string *error) {
  std::string source;
  if (!read_markdown_file(path, &source, error)) return false;

  auto *document_tab = plainroot_ui_tab_create_v1(
      context, language_name.data(),
      static_cast<uint32_t>(language_name.size()));
  auto *source_preview_tabs = plainroot_ui_tabs_create_v1(context, 0.0F);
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

  const uint32_t text_direction = markdown_text_direction(path);
  const std::string_view source_caption = _("Source");
  if (document_tab == nullptr || source_preview_tabs == nullptr ||
      source_tab == nullptr || preview_tab == nullptr || source_page == nullptr ||
      preview_page == nullptr || code == nullptr || preview == nullptr ||
      plainroot_ui_widget_set_accessible_name_v1(code, source_caption.data(),
          static_cast<uint32_t>(source_caption.size())) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(code, text_direction) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(preview, text_direction) !=
          PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("unable to build the Markdown showcase view"));
    return false;
  }

  return add_child(documents, document_tab, error) &&
         add_child(document_tab, source_preview_tabs, error) &&
         add_child(source_preview_tabs, source_tab, error) &&
         add_child(source_preview_tabs, preview_tab, error) &&
         add_child(source_tab, source_page, error) &&
         add_child(preview_tab, preview_page, error) &&
         add_child(source_page, code, error) &&
         add_child(preview_page, preview, error);
}

} // namespace

bool append_markdown_view(plainroot_ui_context *context,
                          plainroot_ui_widget *parent, std::string *error) {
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
  auto *documents = plainroot_ui_tabs_create_v1(context, 0.0F);
  const std::string base_path = SHOWCASE_TOOLKIT_README_PATH;
  return heading != nullptr && description != nullptr && documents != nullptr &&
         add_child(parent, heading, error) &&
         add_child(parent, description, error) &&
         add_child(parent, documents, error) &&
         append_markdown_document(context, documents, base_path, "English",
                                  error) &&
         append_markdown_document(context, documents, base_path + ".de",
                                  "Deutsch", error) &&
         append_markdown_document(context, documents, base_path + ".ru",
                                  "Русский", error) &&
         append_markdown_document(context, documents, base_path + ".ar",
                                  "العربية", error) &&
         append_markdown_document(context, documents, base_path + ".he",
                                  "עברית", error);
}

} // namespace showcase

#include "../tasks_presentation.hpp"
#include "i18n.hpp"
#include "todo_list.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace {

struct ApplicationResources {
  plainroot_ui_context* context = nullptr;
  plainroot_toolkit_application* application = nullptr;
  plainroot_toolkit_window* window = nullptr;

  ~ApplicationResources() {
    if (window != nullptr) plainroot_toolkit_window_destroy(window);
    if (application != nullptr)
      plainroot_toolkit_application_destroy(application);
    if (context != nullptr) plainroot_ui_context_destroy(context);
  }
};

plainroot_ui_context* create_ui_context(const char* language_tag,
                                        const char* font_path) {
  plainroot_ui_theme_v3 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v3(PLAINROOT_UI_THEME_DARK, &theme) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;

  plainroot_ui_context_options_v1 options_v1{};
  options_v1.struct_size = sizeof(options_v1);
  options_v1.text_direction =
      plainroot_i18n_get_layout_direction_for_tag_v1(language_tag) ==
              PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
          ? PLAINROOT_UI_TEXT_RTL
          : PLAINROOT_UI_TEXT_LTR;
  options_v1.language = language_tag;
  plainroot_ui_context_options_v2 options_v2{};
  options_v2.struct_size = sizeof(options_v2);
  options_v2.base = options_v1;
  plainroot_ui_context_options_v3 options_v3{};
  options_v3.struct_size = sizeof(options_v3);
  options_v3.base = options_v2;
  options_v3.theme = &theme.base;
  plainroot_ui_context_options_v4 options_v4{};
  options_v4.struct_size = sizeof(options_v4);
  options_v4.base = options_v3;
  options_v4.theme = &theme;
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language_tag;
  font_options.font_file_utf8 = font_path;
  auto* fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0) {
    plainroot_toolkit_font_set_destroy(fonts);
    return nullptr;
  }
  plainroot_ui_context_options_v5 options_v5{};
  options_v5.struct_size = sizeof(options_v5);
  options_v5.base = options_v4;
  auto* context =
      plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options_v5);
  plainroot_toolkit_font_set_destroy(fonts);
  return context;
}

}  // namespace

int main(int argc, char** argv) {
  std::array<char, 512> error{};
  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  if (plainroot_i18n_initialize_v1(&i18n_options, error.data(), error.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n", error.data());
    return 1;
  }
  if (plainroot_i18n_bind_domain_v1("plainroot-toolkit-todos", nullptr,
                                    error.data(), error.size()) !=
      PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n", error.data());
    return 1;
  }

  if (argc > 2 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
    std::fputs(_("Usage: plainroot-toolkit-todos [FONT_PATH]\n"), stderr);
    return argc == 2 ? 0 : 2;
  }

  const char* language_tag = plainroot_i18n_language_tag_v1();
  if (language_tag == nullptr) language_tag = "en";
  todos::TodoListView todo_list;
  ApplicationResources resources;
  resources.context = create_ui_context(
      language_tag, argc == 2 ? argv[1] : nullptr);
  if (resources.context == nullptr) {
    std::fprintf(stderr, "%s\n",
                 _("Unable to create a UI context for the active language."));
    return 1;
  }

  auto* scroll_area = plainroot_ui_vertical_scroll_area_create_v1(
      resources.context, 0.0F, 0.0F, 1.0F);
  auto* content = plainroot_ui_padding_create_v1(
      resources.context, 24.0F, 24.0F, 24.0F, 24.0F, 1.0F);
  auto* page = plainroot_ui_box_create_v1(
      resources.context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
  if (scroll_area == nullptr || content == nullptr || page == nullptr ||
      plainroot_ui_widget_add_child_v1(scroll_area, content) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(content, page) !=
          PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "%s\n", _("Unable to create the task list layout."));
    return 1;
  }

  std::string view_error;
  if (!todo_list.append(resources.context, page, &view_error) ||
      plainroot_ui_widget_set_style_classes_v1(scroll_area, "tasks-page", 10) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_set_root_v1(resources.context, scroll_area) !=
          PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n",
                 view_error.empty() ? _("Unable to create the task list view.")
                                    : view_error.c_str());
    return 1;
  }

  if (!plainroot::toolkit::tasks::apply_styles(resources.context)) {
    std::fprintf(stderr, "%s\n", _("Unable to create the task list view."));
    return 1;
  }

  plainroot_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  resources.application = plainroot_toolkit_application_create_v1(
      &application_options, error.data(), error.size());
  if (resources.application == nullptr) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n", error.data());
    return 1;
  }
  if (plainroot_toolkit_application_follow_active_theme_v1(
          resources.application, resources.context, error.data(),
          error.size()) != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n",
                 error[0] == '\0' ? _("Unable to follow the active theme.")
                                   : error.data());

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = _("Tasks");
  window_options.app_id = "org.plainroot.Tasks";
  window_options.initial_width = 1024;
  window_options.initial_height = 720;
  window_options.minimum_width = 320;
  window_options.minimum_height = 320;
  window_options.maximum_width = 1600;
  window_options.maximum_height = 1200;
  window_options.content_max_width = 960.0F;
  window_options.ui_context = resources.context;
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;
  if (plainroot_toolkit_window_create_v1(
          resources.application, &window_options, nullptr, nullptr,
          &resources.window, error.data(), error.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n", error.data());
    return 1;
  }

  const auto result = plainroot_toolkit_application_run_v1(
      resources.application, error.data(), error.size());
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-toolkit-todos: %s\n",
                 error[0] == '\0' ? _("The Tasks application stopped.")
                                   : error.data());
    return 1;
  }
  return 0;
}

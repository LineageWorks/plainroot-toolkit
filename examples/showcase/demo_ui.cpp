#include "demo_ui.hpp"
#include "demo_markdown.hpp"
#include "demo_side_panel.hpp"
#include "demo_system_info.hpp"
#include "demo_styling.hpp"
#include "demo_text_content.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string_view>

namespace showcase {
namespace {

void set_error(std::string* error, std::string_view message) {
  if (error != nullptr) *error = message;
}

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  set_error(error, "unable to add a widget to the showcase window");
  return false;
}

void navigation_changed(void* user_data, lattice_ui_widget* navigation) {
  auto* views = static_cast<lattice_ui_widget*>(user_data);
  int32_t selected = 0;
  uint32_t has_selection = 0;
  if (lattice_ui_list_box_get_value_v1(navigation, &selected, &has_selection) ==
          LATTICE_UI_RESULT_OK && has_selection != 0 && selected >= 0)
    (void)lattice_ui_view_switcher_set_active_v1(
        views, static_cast<uint32_t>(selected));
}

} // namespace

DemoUi::~DemoUi() {
  if (context_ != nullptr) lattice_ui_context_destroy(context_);
}

lattice_ui_result_v1 DemoUi::set_image_resource(
    lattice_render_image_id image_id) {
  image_id_ = image_id;
  return image_widget_ == nullptr
      ? LATTICE_UI_RESULT_OK
      : lattice_ui_image_set_resource_v1(image_widget_, image_id_, 96, 64);
}

void DemoUi::update_system_info(
    const lattice_system_info_snapshot_v1& snapshot) {
  showcase::update_system_info_labels(
      cpu_info_label_, memory_info_label_, snapshot.valid_fields,
      snapshot.cpu_usage_percent, snapshot.memory_used_bytes,
      snapshot.memory_total_bytes);
}

bool DemoUi::start_media(lattice_toolkit_application* application,
                         lattice_toolkit_window* window) {
  return media_view_.start(application, window);
}

void DemoUi::stop_media() { media_view_.stop(); }

bool DemoUi::show_dialog(std::string* error) {
  return apply_action(Action::open_dialog, error);
}

bool DemoUi::close_dialog(std::string* error) {
  return apply_action(Action::close_dialog, error);
}

bool DemoUi::initialize(const std::string& font_path, std::string* error) {
  std::ifstream font(font_path, std::ios::binary);
  if (!font) {
    if (error != nullptr) *error = "unable to open the UI font: " + font_path;
    return false;
  }
  font_data_.assign(std::istreambuf_iterator<char>(font),
                    std::istreambuf_iterator<char>());
  if (font_data_.empty()) {
    set_error(error, "the UI font file is empty");
    return false;
  }

  lattice_ui_theme_v3 theme{};
  theme.struct_size = sizeof(theme);
  if (lattice_ui_theme_default_v3(theme_preset_, &theme) !=
      LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to create the default UI theme");
    return false;
  }
  lattice_ui_context_options_v1 options_v1{};
  options_v1.struct_size = sizeof(options_v1);
  options_v1.font_data = font_data_.data();
  options_v1.font_data_size = font_data_.size();
  options_v1.text_direction = LATTICE_UI_TEXT_LTR;
  options_v1.language = "en-US";
  lattice_ui_context_options_v2 options_v2{};
  options_v2.struct_size = sizeof(options_v2);
  options_v2.base = options_v1;
  lattice_ui_context_options_v3 options_v3{};
  options_v3.struct_size = sizeof(options_v3);
  options_v3.base = options_v2;
  options_v3.theme = &theme.base;
  lattice_ui_context_options_v4 options_v4{};
  options_v4.struct_size = sizeof(options_v4);
  options_v4.base = options_v3;
  options_v4.theme = &theme;
  context_ = lattice_ui_context_create_v4(&options_v4);
  if (context_ == nullptr) {
    set_error(error, "unable to create the UI context");
    return false;
  }
  if (!showcase::configure_styling(context_, error)) return false;
  if (build_screen(error)) return true;
  if (error != nullptr && error->empty())
    *error = "unable to build the showcase UI screen";
  return false;
}

void DemoUi::button_activated(void* data, lattice_ui_widget*) {
  auto* binding = static_cast<ButtonBinding*>(data);
  std::string error;
  if (!binding->owner->apply_action(binding->action, &error))
    std::fprintf(stderr, "lattice-toolkit-showcase: %s\n", error.c_str());
}

bool DemoUi::create_button(lattice_ui_widget* parent, const char* text,
                           Action action, std::string* error) {
  auto binding = std::make_unique<ButtonBinding>(ButtonBinding{this, action});
  const auto* label = text == nullptr ? "" : text;
  const auto length = static_cast<uint32_t>(std::string_view(label).size());
  auto* button = lattice_ui_button_create_v1(context_, label, length, 0.0F,
                                             button_activated, binding.get());
  if (button == nullptr || !add_child(parent, button, error)) return false;
  button_bindings_.push_back(std::move(binding));
  return true;
}

bool DemoUi::build_screen(std::string* error) {
  if (lattice_ui_context_clear(context_) != LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to clear the previous UI screen");
    return false;
  }
  button_bindings_.clear();
  image_widget_ = nullptr;
  cpu_info_label_ = nullptr;
  memory_info_label_ = nullptr;
  auto* root = lattice_ui_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  auto* page_padding =
      lattice_ui_padding_create_v1(context_, 24.0F, 16.0F, 24.0F, 16.0F, 1.0F);
  auto* content =
      lattice_ui_box_create_v1(context_, LATTICE_UI_AXIS_VERTICAL, 14.0F, 1.0F);
  if (root == nullptr || page_padding == nullptr || content == nullptr ||
      !add_child(root, page_padding, error) ||
      !add_child(page_padding, content, error)) {
    set_error(error, "unable to create the showcase window layout");
    return false;
  }

  const char* heading = "Lattice Toolkit Showcase";
  const char* description = "Choose a section from the sidebar to browse "
                            "widgets and toolkit features.";
  auto* title = lattice_ui_label_create_v1(
      context_, heading,
      static_cast<uint32_t>(std::string_view(heading).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* detail = lattice_ui_label_create_v1(
      context_, description,
      static_cast<uint32_t>(std::string_view(description).size()),
      LATTICE_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!add_child(content, title, error) || !add_child(content, detail, error))
    return false;

  auto* workspace = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_HORIZONTAL, 20.0F, 1.0F);
  auto* navigation_panel = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* navigation_heading = lattice_ui_label_create_v1(
      context_, "Sections", 8, LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* views = lattice_ui_view_switcher_create_v1(context_, 1.0F);
  auto* navigation = lattice_ui_list_box_create_v1(
      context_, 4.0F, 0.0F, navigation_changed, views);
  auto* forms_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* choices_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* range_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* side_panel_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* text_content_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* markdown_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* system_info_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* styling_page = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* forms_columns = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto* forms_left = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* forms_right = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto* choices_columns = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto* choices_left = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* choices_right = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  auto* range_columns = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_HORIZONTAL, 24.0F, 0.0F);
  auto* range_left = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* range_right = lattice_ui_box_create_v1(
      context_, LATTICE_UI_AXIS_VERTICAL, 10.0F, 1.0F);
  if (workspace == nullptr || navigation_panel == nullptr ||
      navigation_heading == nullptr || navigation == nullptr || views == nullptr ||
      forms_page == nullptr || choices_page == nullptr || range_page == nullptr ||
      side_panel_page == nullptr || text_content_page == nullptr ||
      markdown_page == nullptr ||
      system_info_page == nullptr || styling_page == nullptr ||
      forms_columns == nullptr || forms_left == nullptr ||
      forms_right == nullptr || choices_columns == nullptr ||
      choices_left == nullptr || choices_right == nullptr ||
      range_columns == nullptr || range_left == nullptr || range_right == nullptr ||
      !add_child(content, workspace, error) ||
      !add_child(workspace, navigation_panel, error) ||
      !add_child(workspace, views, error) ||
      !add_child(navigation_panel, navigation_heading, error) ||
      !add_child(navigation_panel, navigation, error) ||
      !add_child(views, forms_page, error) ||
      !add_child(views, choices_page, error) ||
      !add_child(views, range_page, error) ||
      !add_child(views, side_panel_page, error) ||
      !add_child(views, text_content_page, error) ||
      !add_child(views, markdown_page, error) ||
      !add_child(views, system_info_page, error) ||
      !add_child(views, styling_page, error) ||
      !add_child(forms_page, forms_columns, error) ||
      !add_child(forms_columns, forms_left, error) ||
      !add_child(forms_columns, forms_right, error) ||
      !add_child(choices_page, choices_columns, error) ||
      !add_child(choices_columns, choices_left, error) ||
      !add_child(choices_columns, choices_right, error) ||
      !add_child(range_page, range_columns, error) ||
      !add_child(range_columns, range_left, error) ||
      !add_child(range_columns, range_right, error) ||
      !showcase::append_side_panel_view(context_, side_panel_page, error) ||
      !showcase::append_text_content_view(context_, text_content_page, error) ||
      !showcase::append_markdown_view(context_, markdown_page, error) ||
      !showcase::append_system_info_view(context_, system_info_page,
                                         &cpu_info_label_,
                                         &memory_info_label_, error) ||
      !media_view_.append(context_, range_right, error))
    return false;
  if (!showcase::append_styling_view(context_, styling_page, error))
    return false;

  const auto add_navigation_option = [&](const char* label, int32_t value) {
    auto* option = lattice_ui_list_box_option_create_v1(
        context_, label, static_cast<uint32_t>(std::string_view(label).size()),
        value, 0.0F);
    return add_child(navigation, option, error);
  };
  if (!add_navigation_option("Text & forms", 0) ||
      !add_navigation_option("Choices", 1) ||
      !add_navigation_option("Range & media", 2) ||
      !add_navigation_option("Side panel", 3) ||
      !add_navigation_option("Text content", 4) ||
      !add_navigation_option("Markdown", 5) ||
      !add_navigation_option("System info", 6) ||
      !add_navigation_option("Styling", 7) ||
      lattice_ui_list_box_set_value_v1(navigation, 0) !=
          LATTICE_UI_RESULT_OK)
    return false;

  const char* name_label = "Display name";
  const char* name_help = "Enter a name for this device.";
  const char* name_hint = "e.g. Workstation";
  auto* name_field = lattice_ui_form_field_create_v1(
      context_, name_label, static_cast<uint32_t>(std::string_view(name_label).size()),
      name_help, static_cast<uint32_t>(std::string_view(name_help).size()),
      6.0F, 0.0F);
  auto* text_input = lattice_ui_text_field_create_v1(
      context_, "", 0, name_hint,
      static_cast<uint32_t>(std::string_view(name_hint).size()), 128, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_left, name_field, error) ||
      !add_child(name_field, text_input, error))
    return false;

  const char* notes_label = "Notes";
  const char* notes_help =
      "Scroll to browse all lines. Double-click a word or triple-click a line, "
      "then drag to extend the selection.";
  const char* notes_hint = "Write a few lines...";
  const char* notes_text =
      "First line\nSecond line\nThird line\nFourth line\nFifth line\n"
      "Sixth line\nSeventh line\nEighth line";
  auto* notes_field = lattice_ui_form_field_create_v1(
      context_, notes_label,
      static_cast<uint32_t>(std::string_view(notes_label).size()), notes_help,
      static_cast<uint32_t>(std::string_view(notes_help).size()), 6.0F, 0.0F);
  auto* notes_area = lattice_ui_text_area_create_v1(
      context_, notes_text,
      static_cast<uint32_t>(std::string_view(notes_text).size()), notes_hint,
      static_cast<uint32_t>(std::string_view(notes_hint).size()), 2048, 4,
      0.0F, nullptr, nullptr);
  if (!add_child(forms_left, notes_field, error) ||
      !add_child(notes_field, notes_area, error))
    return false;

  const char* checkbox_label = "Start with the desktop";
  auto* checkbox = lattice_ui_checkbox_create_v1(
      context_, checkbox_label,
      static_cast<uint32_t>(std::string_view(checkbox_label).size()), 1, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_right, checkbox, error)) return false;

  const char* switch_label = "Enable notifications";
  auto* toggle = lattice_ui_switch_create_v1(
      context_, switch_label,
      static_cast<uint32_t>(std::string_view(switch_label).size()), 1, 0.0F,
      nullptr, nullptr);
  if (!add_child(forms_right, toggle, error)) return false;

  const char* volume_label = "Volume";
  auto* volume = lattice_ui_slider_create_v1(
      context_, volume_label,
      static_cast<uint32_t>(std::string_view(volume_label).size()), 0.0, 100.0,
      1.0, 65.0, 0.0F, nullptr, nullptr);
  if (!add_child(range_left, volume, error)) return false;

  const char* scale_label = "Scale";
  auto* scale = lattice_ui_number_stepper_create_v1(
      context_, scale_label,
      static_cast<uint32_t>(std::string_view(scale_label).size()), 0.5, 3.0,
      0.1, 1.0, 0.0F, nullptr, nullptr);
  if (!add_child(range_left, scale, error)) return false;

  const char* list_heading = "Startup behavior";
  auto* list_label = lattice_ui_label_create_v1(
      context_, list_heading,
      static_cast<uint32_t>(std::string_view(list_heading).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* list_box = lattice_ui_list_box_create_v1(
      context_, 4.0F, 0.0F, nullptr, nullptr);
  auto* list_item_a = lattice_ui_list_box_option_create_v1(
      context_, "Restore last session", 20, 1, 0.0F);
  auto* list_item_b = lattice_ui_list_box_option_create_v1(
      context_, "Open a clean session", 20, 2, 0.0F);
  if (!add_child(choices_left, list_label, error) ||
      !add_child(choices_left, list_box, error) ||
      !add_child(list_box, list_item_a, error) ||
      !add_child(list_box, list_item_b, error) ||
      lattice_ui_list_box_set_value_v1(list_box, 1) != LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to create the list box example");
    return false;
  }

  const char* dropdown_heading = "Appearance preset";
  auto* dropdown_label = lattice_ui_label_create_v1(
      context_, dropdown_heading,
      static_cast<uint32_t>(std::string_view(dropdown_heading).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* dropdown = lattice_ui_dropdown_create_v1(
      context_, "Choose a preset", 15, 0.0F, nullptr, nullptr);
  const char* presets[] = {"Wallpaper colors", "Dark", "Light"};
  if (!add_child(choices_left, dropdown_label, error) ||
      !add_child(choices_left, dropdown, error))
    return false;
  for (int32_t index = 0; index < 3; ++index) {
    const auto* preset = presets[index];
    auto* option = lattice_ui_list_box_option_create_v1(
        context_, preset,
        static_cast<uint32_t>(std::string_view(preset).size()), index, 0.0F);
    if (!add_child(dropdown, option, error)) return false;
  }
  if (lattice_ui_dropdown_set_value_v1(dropdown, 0) != LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to select the initial dropdown option");
    return false;
  }

  const char* password_label = "Password";
  const char* password_help = "The value is masked while editing.";
  auto* password_field = lattice_ui_form_field_create_v1(
      context_, password_label,
      static_cast<uint32_t>(std::string_view(password_label).size()),
      password_help,
      static_cast<uint32_t>(std::string_view(password_help).size()),
      6.0F, 0.0F);
  auto* password_input = lattice_ui_password_field_create_v1(
      context_, "", 0, "Enter a password", 16, 128, 0.0F, nullptr, nullptr);
  if (!add_child(forms_left, password_field, error) ||
      !add_child(password_field, password_input, error))
    return false;

  const char* search_label = "Search";
  const char* search_help = "Search fields use the same UTF-8 editing contract.";
  auto* search_field = lattice_ui_search_field_create_v1(
      context_, "", 0, "Search settings", 15, 256, 0.0F, nullptr, nullptr);
  auto* search_form_field = lattice_ui_form_field_create_v1(
      context_, search_label,
      static_cast<uint32_t>(std::string_view(search_label).size()),
      search_help,
      static_cast<uint32_t>(std::string_view(search_help).size()),
      6.0F, 0.0F);
  if (!add_child(forms_left, search_form_field, error) ||
      !add_child(search_form_field, search_field, error))
    return false;

  const char* radio_heading = "Color preference";
  auto* radio_label = lattice_ui_label_create_v1(
      context_, radio_heading,
      static_cast<uint32_t>(std::string_view(radio_heading).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* radio_group = lattice_ui_radio_group_create_v1(
      context_, 6.0F, 0.0F, nullptr, nullptr);
  if (!add_child(choices_right, radio_label, error) ||
      !add_child(choices_right, radio_group, error))
    return false;
  const char* choices[] = {"System", "Light", "Dark"};
  for (int32_t index = 0; index < 3; ++index) {
    const auto* choice = choices[index];
    auto* option = lattice_ui_radio_button_create_v1(
        context_, choice, static_cast<uint32_t>(std::string_view(choice).size()),
        index, 0.0F);
    if (!add_child(radio_group, option, error)) return false;
  }
  if (lattice_ui_radio_group_set_value_v1(radio_group, 0) !=
      LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to select the initial color preference");
    return false;
  }

  const char* preview_label = "Image widget";
  auto* preview_heading = lattice_ui_label_create_v1(
      context_, preview_label,
      static_cast<uint32_t>(std::string_view(preview_label).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char* preview_accessible_name = "Color gradient preview";
  image_widget_ = lattice_ui_image_create_v1(
      context_, image_id_, 96, 64, 180.0F, 120.0F,
      LATTICE_UI_IMAGE_FIT_CONTAIN, preview_accessible_name,
      static_cast<uint32_t>(std::string_view(preview_accessible_name).size()),
      0.0F);
  if (!add_child(range_right, preview_heading, error) ||
      !add_child(range_right, image_widget_, error))
    return false;

  if (!create_button(range_right, "Open dialog", Action::open_dialog, error) ||
      !create_button(range_right, "Change theme", Action::change_theme,
                      error)) {
    return false;
  }
  if (lattice_ui_context_set_root_v1(context_, root) != LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to set the showcase window content");
    return false;
  }
  return true;
}

bool DemoUi::build_dialog(std::string* error) {
  if (modal_root_ != nullptr) return true;
  modal_root_ =
      lattice_ui_box_create_v1(context_, LATTICE_UI_AXIS_VERTICAL, 14.0F, 0.0F);
  if (modal_root_ == nullptr) {
    set_error(error, "unable to create the showcase modal dialog");
    return false;
  }
  const char* heading = "About this demo";
  const char* description =
      "This in-window modal keeps focus here until you close it.";
  auto* title = lattice_ui_label_create_v1(
      context_, heading,
      static_cast<uint32_t>(std::string_view(heading).size()),
      LATTICE_UI_COLOR_ON_SURFACE_V3, 0.0F);
  auto* detail = lattice_ui_label_create_v1(
      context_, description,
      static_cast<uint32_t>(std::string_view(description).size()),
      LATTICE_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!add_child(modal_root_, title, error) ||
      !add_child(modal_root_, detail, error) ||
      !create_button(modal_root_, "Close dialog", Action::close_dialog, error))
    return false;
  return true;
}

bool DemoUi::apply_action(Action action, std::string* error) {
  switch (action) {
    case Action::open_dialog:
      if (!build_dialog(error)) return false;
      {
        lattice_ui_modal_options_v1 options{};
        options.struct_size = sizeof(options);
        options.dismiss_on_escape = 1;
        options.dismiss_on_backdrop = 0;
        if (lattice_ui_context_show_modal_v1(context_, modal_root_, &options,
                                             nullptr,
                                             nullptr) != LATTICE_UI_RESULT_OK) {
          set_error(error, "unable to show the showcase modal dialog");
          return false;
        }
      }
      return true;
    case Action::close_dialog:
      if (lattice_ui_context_dismiss_modal_v1(context_) !=
          LATTICE_UI_RESULT_OK) {
        set_error(error, "unable to close the showcase modal dialog");
        return false;
      }
      return true;
    case Action::change_theme: {
      theme_preset_ = theme_preset_ == LATTICE_UI_THEME_DARK
                          ? LATTICE_UI_THEME_LIGHT
                      : theme_preset_ == LATTICE_UI_THEME_LIGHT
                          ? LATTICE_UI_THEME_HIGH_CONTRAST
                          : LATTICE_UI_THEME_DARK;
      lattice_ui_theme_v3 theme{};
      theme.struct_size = sizeof(theme);
      if (lattice_ui_theme_default_v3(theme_preset_, &theme) !=
              LATTICE_UI_RESULT_OK ||
          lattice_ui_context_set_theme_v3(context_, &theme) !=
              LATTICE_UI_RESULT_OK) {
        set_error(error, "unable to apply the selected theme");
        return false;
      }
      return true;
    }
  }
  return false;
}

} // namespace showcase

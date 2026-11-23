#include "demo_adaptive_content.hpp"

#include "demo_text.hpp"
#include "i18n.hpp"

#include <array>
#include <string>
#include <string_view>

namespace showcase {
namespace {

struct ContentItem {
  const char* title;
  const char* summary;
};

const std::array<ContentItem, 3>& content_items() {
  static const std::array items = {
      ContentItem{_("Recent files"), _("Updated just now")},
      ContentItem{_("Workspace"), _("Plainroot Toolkit")},
      ContentItem{_("Release notes"), _("Updated yesterday")},
  };
  return items;
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to build the adaptive content showcase");
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                           uint32_t color_role, float flex_weight = 0.0F) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, flex_weight);
}

bool set_accessible_name(plainroot_ui_widget* widget, const char* name) {
  return plainroot_ui_widget_set_accessible_name_v1(
             widget, name,
             static_cast<uint32_t>(std::string_view(name).size())) ==
         PLAINROOT_UI_RESULT_OK;
}

void preview_zoom_changed(void* data, plainroot_ui_widget* group) {
  auto* stage = static_cast<plainroot_ui_widget*>(data);
  int32_t percentage = 0;
  uint32_t selected = 0;
  if (plainroot_ui_button_group_get_value_v1(group, &percentage, &selected) ==
          PLAINROOT_UI_RESULT_OK && selected)
    (void)plainroot_ui_scroll_area_set_content_scale_v1(
        stage, static_cast<float>(percentage) / 100.0F);
}

bool append_fixed_preview(plainroot_ui_context* context, plainroot_ui_widget* parent,
                          std::string* error) {
  auto* stage = plainroot_ui_scroll_area_create_v1(context, 0, 116, 0);
  auto* page = plainroot_ui_card_create_v1(context, PLAINROOT_UI_CARD_FILLED, 0);
  auto* zoom = plainroot_ui_button_group_create_v1(context, 0, preview_zoom_changed, stage);
  if (!add_child(parent, zoom, error) || !set_accessible_name(zoom, _("Zoom")) ||
      !add_child(zoom, plainroot_ui_button_group_option_create_v1(context, "100%", 4, 100, 0), error) ||
      !add_child(zoom, plainroot_ui_button_group_option_create_v1(context, "150%", 4, 150, 0), error) ||
      !add_child(parent, stage, error) || !add_child(stage, page, error) ||
      !set_accessible_name(stage, _("Preview")) ||
      plainroot_ui_scroll_area_set_content_size_v1(stage, 390, 100) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_group_set_value_v1(zoom, 100) != PLAINROOT_UI_RESULT_OK)
    return false;
  return add_child(page, label(context, _("Preview"), PLAINROOT_UI_COLOR_ON_SURFACE_V3), error) &&
      add_child(page, label(context, "390 × 100", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3), error);
}

plainroot_ui_widget* make_scroll_pane(plainroot_ui_context* context,
                                      const char* accessible_name,
                                      std::string* error) {
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(
      context, 0.0F, 0.0F, 1.0F);
  if (scroll == nullptr || !set_accessible_name(scroll, accessible_name)) {
    if (error != nullptr)
      *error = _("unable to build the adaptive content showcase");
    return nullptr;
  }
  return scroll;
}

bool append_list(plainroot_ui_context* context, plainroot_ui_widget* scroll,
                 AdaptiveContentShowcase* owner,
                 AdaptiveContentShowcase::ItemBinding* bindings,
                 std::string* error) {
  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* heading = label(context, _("List rows"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* list = plainroot_ui_list_create_v1(context, 0.0F);
  if (content == nullptr || heading == nullptr || list == nullptr ||
      !add_child(scroll, content, error) || !add_child(content, heading, error) ||
      !add_child(content, list, error))
    return false;

  for (uint32_t index = 0; index < content_items().size(); ++index) {
    const auto& item = content_items()[index];
    auto* row = plainroot_ui_list_item_create_v1(context, 0.0F);
    auto* text_stack = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 2.0F, 1.0F);
    auto* action = plainroot_ui_button_create_v1(
        context, item.title,
        static_cast<uint32_t>(std::string_view(item.title).size()), 0.0F,
        AdaptiveContentShowcase::item_activated, &bindings[index]);
    auto* summary = label(context, item.summary,
                          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
    if (row == nullptr || text_stack == nullptr || action == nullptr ||
        summary == nullptr ||
        plainroot_ui_list_item_set_variant_v1(
            row, PLAINROOT_UI_LIST_ITEM_TWO_LINE) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_button_set_style_v1(
            action, PLAINROOT_UI_BUTTON_STYLE_TEXT) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_button_set_text_alignment_v1(
            action, PLAINROOT_UI_ALIGN_START) != PLAINROOT_UI_RESULT_OK ||
        !add_child(list, row, error) || !add_child(row, text_stack, error) ||
        !add_child(text_stack, action, error) ||
        !add_child(text_stack, summary, error))
      return false;
    bindings[index] = {owner, index};
  }
  return true;
}

plainroot_ui_widget* make_detail_panel(
    plainroot_ui_context* context, const char* heading_text,
    plainroot_ui_widget** title_output,
    plainroot_ui_widget** summary_output, std::string* error) {
  auto* scroll = make_scroll_pane(context, heading_text, error);
  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* heading = label(context, heading_text,
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* title = label(context, content_items()[0].title,
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* summary = label(context, content_items()[0].summary,
                        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* explanation = ::showcase::detail::make_paragraph(
      context, _("Selected item details appear here."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (scroll == nullptr || content == nullptr || heading == nullptr ||
      title == nullptr || summary == nullptr || explanation == nullptr ||
      !add_child(scroll, content, error) || !add_child(content, heading, error) ||
      !add_child(content, title, error) || !add_child(content, summary, error) ||
      !add_child(content, explanation, error))
    return nullptr;
  *title_output = title;
  *summary_output = summary;
  return scroll;
}

plainroot_ui_widget* make_supporting_panel(plainroot_ui_context* context,
                                          std::string* error) {
  auto* scroll = make_scroll_pane(context, _("Related information"), error);
  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
  auto* heading = label(context, _("Related information"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* explanation = ::showcase::detail::make_paragraph(
      context,
      _("Related context stays beside the selected item when space permits."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  return scroll != nullptr && content != nullptr && heading != nullptr &&
                 explanation != nullptr && add_child(scroll, content, error) &&
                 add_child(content, heading, error) &&
                 add_child(content, explanation, error)
             ? scroll
             : nullptr;
}

bool append_feed(plainroot_ui_context* context, plainroot_ui_widget* branch,
                 AdaptiveContentShowcase* owner,
                 AdaptiveContentShowcase::ItemBinding* bindings,
                 std::string* error) {
  auto* feed = plainroot_ui_adaptive_grid_create_v1(
      context, 260.0F, 1U, 0.0F, 12.0F, 1.0F);
  if (feed == nullptr || !add_child(branch, feed, error)) return false;
  for (uint32_t index = 0; index < content_items().size(); ++index) {
    const auto& item = content_items()[index];
    auto* card = plainroot_ui_card_create_v1(
        context, PLAINROOT_UI_CARD_FILLED, 0.0F);
    auto* content = plainroot_ui_box_create_v1(
        context, PLAINROOT_UI_AXIS_VERTICAL, 6.0F, 0.0F);
    auto* title = label(context, item.title,
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
    auto* summary = label(context, item.summary,
                          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
    auto* action = plainroot_ui_button_create_v1(
        context, _("View details"),
        static_cast<uint32_t>(std::string_view(_("View details")).size()),
        0.0F, AdaptiveContentShowcase::compact_item_activated,
        &bindings[index]);
    std::string accessible_name = _("Open details for %s");
    const size_t title_placeholder = accessible_name.find("%s");
    if (title_placeholder == std::string::npos) {
      accessible_name += " ";
      accessible_name += item.title;
    } else {
      accessible_name.replace(title_placeholder, 2, item.title);
    }
    if (card == nullptr || content == nullptr || title == nullptr ||
        summary == nullptr || action == nullptr ||
        !set_accessible_name(action, accessible_name.c_str()) ||
        plainroot_ui_button_set_style_v1(
            action, PLAINROOT_UI_BUTTON_STYLE_TEXT) != PLAINROOT_UI_RESULT_OK ||
        !add_child(feed, card, error) || !add_child(card, content, error) ||
        !add_child(content, title, error) ||
        !add_child(content, summary, error) ||
        !add_child(content, action, error))
      return false;
    bindings[index] = {owner, index};
  }
  return true;
}

plainroot_ui_widget* make_compact_details_sheet(
    plainroot_ui_context* context, AdaptiveContentShowcase* owner,
    plainroot_ui_widget** title_output,
    plainroot_ui_widget** summary_output, std::string* error) {
  auto* sheet = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto* heading = label(context, _("Details"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* title = label(context, content_items()[0].title,
                      PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* summary = label(context, content_items()[0].summary,
                        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* close = plainroot_ui_button_create_v1(
      context, _("Close"), static_cast<uint32_t>(std::string_view(_("Close")).size()),
      0.0F, AdaptiveContentShowcase::compact_sheet_close_activated, owner);
  if (sheet == nullptr || heading == nullptr || title == nullptr ||
      summary == nullptr || close == nullptr ||
      !set_accessible_name(sheet, _("Item details")) ||
      plainroot_ui_button_set_style_v1(
          close, PLAINROOT_UI_BUTTON_STYLE_TEXT) != PLAINROOT_UI_RESULT_OK ||
      !add_child(sheet, heading, error) || !add_child(sheet, title, error) ||
      !add_child(sheet, summary, error) || !add_child(sheet, close, error)) {
    if (error != nullptr && error->empty())
      *error = _("unable to build the adaptive content showcase");
    return nullptr;
  }
  *title_output = title;
  *summary_output = summary;
  return sheet;
}

}  // namespace

void AdaptiveContentShowcase::item_activated(
    void* user_data, plainroot_ui_widget* button) {
  (void)button;
  auto* binding = static_cast<ItemBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->select_item(binding->index);
}

void AdaptiveContentShowcase::compact_item_activated(
    void* user_data, plainroot_ui_widget* button) {
  (void)button;
  auto* binding = static_cast<ItemBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->show_compact_details(binding->index);
}

void AdaptiveContentShowcase::compact_sheet_close_activated(
    void* user_data, plainroot_ui_widget* button) {
  (void)button;
  auto* owner = static_cast<AdaptiveContentShowcase*>(user_data);
  if (owner != nullptr) owner->close_compact_details();
}

void AdaptiveContentShowcase::show_compact_details(uint32_t index) {
  if (context_ == nullptr || compact_sheet_ == nullptr ||
      index >= content_items().size())
    return;
  select_item(index);
  plainroot_ui_modal_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  (void)plainroot_ui_context_show_sheet_v1(
      context_, compact_sheet_, PLAINROOT_UI_SHEET_BOTTOM, &options, nullptr,
      nullptr);
}

void AdaptiveContentShowcase::close_compact_details() {
  if (context_ != nullptr)
    (void)plainroot_ui_context_dismiss_modal_v1(context_);
}

void AdaptiveContentShowcase::select_item(uint32_t index) {
  if (index >= content_items().size()) return;
  const auto& item = content_items()[index];
  const auto update = [](plainroot_ui_widget* widget, const char* text) {
    if (widget != nullptr && text != nullptr)
      (void)plainroot_ui_widget_set_text_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()));
  };
  update(medium_detail_title_, item.title);
  update(medium_detail_summary_, item.summary);
  update(wide_detail_title_, item.title);
  update(wide_detail_summary_, item.summary);
  update(compact_sheet_title_, item.title);
  update(compact_sheet_summary_, item.summary);
}

bool AdaptiveContentShowcase::append(plainroot_ui_context* context,
                                     plainroot_ui_widget* parent,
                                     std::string* error) {
  if (context == nullptr || parent == nullptr) return false;
  context_ = context;
  for (uint32_t index = 0; index < item_bindings_.size(); ++index)
    item_bindings_[index] = {this, index};

  auto* introduction = ::showcase::detail::make_paragraph(
      context,
      _("The layout changes from a single feed to list and detail panes, then "
        "adds supporting content as the window grows."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* responsive = plainroot_ui_responsive_view_create_v1(context, 1.0F);
  auto* compact = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* medium = plainroot_ui_split_pane_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.36F, 200.0F, 260.0F, 1.0F,
      1.0F);
  auto* wide = plainroot_ui_split_pane_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.34F, 220.0F, 420.0F, 1.0F,
      1.0F);
  auto* nested_wide = plainroot_ui_split_pane_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 0.68F, 250.0F, 160.0F, 1.0F,
      1.0F);
  auto* medium_list = make_scroll_pane(context, _("List rows"), error);
  auto* medium_details = make_detail_panel(
      context, _("Details"), &medium_detail_title_, &medium_detail_summary_,
      error);
  auto* wide_list = make_scroll_pane(context, _("List rows"), error);
  auto* wide_details = make_detail_panel(
      context, _("Details"), &wide_detail_title_, &wide_detail_summary_, error);
  auto* supporting = make_supporting_panel(context, error);
  compact_sheet_ = make_compact_details_sheet(
      context, this, &compact_sheet_title_, &compact_sheet_summary_, error);
  if (introduction == nullptr || responsive == nullptr ||
      compact == nullptr || medium == nullptr || wide == nullptr ||
      nested_wide == nullptr ||
      medium_list == nullptr || medium_details == nullptr || wide_list == nullptr ||
      wide_details == nullptr || supporting == nullptr ||
      compact_sheet_ == nullptr) {
    if (error != nullptr)
      *error = _("unable to build the adaptive content showcase");
    return false;
  }

  if (!add_child(parent, introduction, error) ||
      !append_fixed_preview(context, parent, error) ||
      !add_child(parent, responsive, error) ||
      !add_child(responsive, compact, error) ||
      !add_child(responsive, medium, error) ||
      !add_child(responsive, wide, error) ||
      !append_feed(context, compact, this, item_bindings_.data(), error) ||
      !add_child(medium, medium_list, error) ||
      !add_child(medium, medium_details, error) ||
      !append_list(context, medium_list, this, item_bindings_.data(), error) ||
      !add_child(wide, wide_list, error) ||
      !add_child(wide, nested_wide, error) ||
      !append_list(context, wide_list, this, item_bindings_.data(), error) ||
      !add_child(nested_wide, wide_details, error) ||
      !add_child(nested_wide, supporting, error))
    return false;

  plainroot_ui_responsive_rule_v1 compact_rule{};
  compact_rule.struct_size = sizeof(compact_rule);
  compact_rule.constraint_flags = PLAINROOT_UI_RESPONSIVE_MAX_WIDTH;
  compact_rule.max_width = 720.0F;
  plainroot_ui_responsive_rule_v1 wide_rule{};
  wide_rule.struct_size = sizeof(wide_rule);
  wide_rule.constraint_flags = PLAINROOT_UI_RESPONSIVE_MIN_WIDTH |
                               PLAINROOT_UI_RESPONSIVE_MIN_HEIGHT;
  wide_rule.min_width = 960.0F;
  wide_rule.min_height = 480.0F;
  if (plainroot_ui_responsive_view_add_rule_v1(
          responsive, compact, &compact_rule) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_responsive_view_add_rule_v1(
          responsive, wide, &wide_rule) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_responsive_view_set_default_v1(responsive, medium) !=
          PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr)
      *error = _("unable to configure the adaptive content showcase");
    return false;
  }
  return true;
}

}  // namespace showcase

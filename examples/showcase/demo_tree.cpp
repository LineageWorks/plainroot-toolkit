#include "demo_tree.hpp"
#include "demo_text.hpp"
#include "i18n.hpp"

#include <array>
#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child,
               std::string *error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to build the Tree showcase");
  return false;
}

plainroot_ui_widget *label(plainroot_ui_context *context, const char *text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_tree_node_v1
node(uint64_t id, uint64_t parent_id, uint64_t order, const char *text,
     uint32_t icon, bool enabled, bool can_have_children, bool expanded,
     uint32_t children_state,
     const plainroot_ui_tree_action_v1 *actions = nullptr,
     size_t action_count = 0) {
  plainroot_ui_tree_node_v1 result{};
  result.struct_size = sizeof(result);
  result.id = id;
  result.parent_id = parent_id;
  result.sibling_order = order;
  result.label_utf8 = text;
  result.label_length = static_cast<uint32_t>(std::string_view(text).size());
  result.icon = icon;
  result.enabled = enabled ? 1U : 0U;
  result.visible = 1;
  result.selectable = 1;
  result.can_have_children = can_have_children ? 1U : 0U;
  result.expanded = expanded ? 1U : 0U;
  result.children_state = children_state;
  result.actions = actions;
  result.action_count = action_count;
  return result;
}

plainroot_ui_tree_action_v1 text_action(uint64_t id, const char *label_text,
                                        const char *accessible_name) {
  plainroot_ui_tree_action_v1 result{};
  result.struct_size = sizeof(result);
  result.id = id;
  result.label_utf8 = label_text;
  result.label_length =
      static_cast<uint32_t>(std::string_view(label_text).size());
  result.accessible_name_utf8 = accessible_name;
  result.accessible_name_length =
      static_cast<uint32_t>(std::string_view(accessible_name).size());
  result.flags =
      PLAINROOT_UI_TREE_ACTION_ENABLED | PLAINROOT_UI_TREE_ACTION_VISIBLE;
  return result;
}

plainroot_ui_tree_action_v1 icon_action(uint64_t id, uint32_t icon,
                                        const char *accessible_name) {
  plainroot_ui_tree_action_v1 result{};
  result.struct_size = sizeof(result);
  result.id = id;
  result.icon = icon;
  result.accessible_name_utf8 = accessible_name;
  result.accessible_name_length =
      static_cast<uint32_t>(std::string_view(accessible_name).size());
  result.flags =
      PLAINROOT_UI_TREE_ACTION_ENABLED | PLAINROOT_UI_TREE_ACTION_VISIBLE;
  return result;
}

} // namespace

bool TreeShowcaseDemo::append(plainroot_ui_context *context,
                              plainroot_ui_widget *parent, std::string *error) {
  if (context == nullptr || parent == nullptr)
    return false;
  const char *title_text = _("Tree view");
  const char *explanation_text = _(
      "Browse nested items with the keyboard or pointer. Expand lazy nodes to "
      "see loading, error, and retry behavior.");
  const char *keyboard_text =
      _("Up/Down moves focus · Left/Right collapses or expands · Space selects "
        "· Enter activates · F2 toggles row actions · Left/Right moves between actions");
  auto *title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto *explanation = detail::make_paragraph(
      context, explanation_text, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto *keyboard = detail::make_paragraph(
      context, keyboard_text, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const char *initial_status = _("Select a row or expand a folder.");
  status_ = detail::make_paragraph(
      context, initial_status, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  const char *accessible_name = _("Project files tree");
  tree_ = plainroot_ui_tree_create_v1(
      context, accessible_name,
      static_cast<uint32_t>(std::string_view(accessible_name).size()), 1.0F,
      on_tree_event, this);
  if (title == nullptr || explanation == nullptr || keyboard == nullptr ||
      status_ == nullptr || tree_ == nullptr ||
      plainroot_ui_widget_set_minimum_size_v1(tree_, 0.0F, 420.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(parent, title, error) ||
      !add_child(parent, explanation, error) ||
      !add_child(parent, keyboard, error) ||
      !add_child(parent, status_, error) || !add_child(parent, tree_, error))
    return false;

  const char *open_text = _("Open");
  const char *open_name = _("Open file");
  const char *more_name = _("More file actions");
  std::array file_actions{text_action(1, open_text, open_name),
                          icon_action(2, PLAINROOT_UI_ICON_MORE, more_name)};
  std::array nodes{
      node(1, 0, 0, _("plainroot-desktop"), PLAINROOT_UI_ICON_FOLDER, true,
           true, true, PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(2, 1, 0, _("plainroot-ui"), PLAINROOT_UI_ICON_FOLDER, true, true,
           true, PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(3, 2, 0, _("include/plainroot/ui/tree.h"),
           PLAINROOT_UI_ICON_INSERT_DRIVE_FILE, true, false, false,
           PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(4, 2, 1, _("src/widget_tree_view.cpp"),
           PLAINROOT_UI_ICON_INSERT_DRIVE_FILE, true, false, false,
           PLAINROOT_UI_TREE_CHILDREN_LOADED, file_actions.data(),
           file_actions.size()),
      node(5, 2, 2, _("src/widget_tree_view_input.cpp"),
           PLAINROOT_UI_ICON_INSERT_DRIVE_FILE, true, false, false,
           PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(6, 1, 1, _("examples"), PLAINROOT_UI_ICON_FOLDER, true, true, false,
           PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(7, 6, 0, _("Tree showcase"), PLAINROOT_UI_ICON_INSERT_DRIVE_FILE,
           true, false, false, PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(8, 1, 2, _("third_party (load on demand)"), PLAINROOT_UI_ICON_FOLDER,
           true, true, false, PLAINROOT_UI_TREE_CHILDREN_UNLOADED),
      node(9, 1, 3, _("Remote archive (fails once)"), PLAINROOT_UI_ICON_FOLDER,
           true, true, false, PLAINROOT_UI_TREE_CHILDREN_UNLOADED),
      node(10, 1, 4, _("Empty folder"), PLAINROOT_UI_ICON_FOLDER, true, true,
           true, PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(11, 1, 5, _("Disabled example"), PLAINROOT_UI_ICON_INSERT_DRIVE_FILE,
           false, false, false, PLAINROOT_UI_TREE_CHILDREN_LOADED),
      node(12, 1, 6,
           _("A deliberately long label that should remain inside the row "
             "and ellipsize before trailing actions"),
           PLAINROOT_UI_ICON_INSERT_DRIVE_FILE, true, false, false,
           PLAINROOT_UI_TREE_CHILDREN_LOADED)};
  if (plainroot_ui_tree_apply_nodes_v1(tree_, nodes.data(), nodes.size()) !=
      PLAINROOT_UI_RESULT_OK) {
    if (error != nullptr)
      *error = _("unable to populate the Tree showcase");
    return false;
  }
  return true;
}

void TreeShowcaseDemo::on_tree_event(void *user_data, plainroot_ui_widget *tree,
                                     const plainroot_ui_tree_event_v1 *event) {
  auto *self = static_cast<TreeShowcaseDemo *>(user_data);
  if (self != nullptr)
    self->handle_tree_event(tree, event);
}

void TreeShowcaseDemo::handle_tree_event(
    plainroot_ui_widget *tree, const plainroot_ui_tree_event_v1 *event) {
  if (event == nullptr)
    return;
  switch (event->kind) {
  case PLAINROOT_UI_TREE_EVENT_NODE_ACTIVATED:
    set_status(_("Primary tree row activated."));
    break;
  case PLAINROOT_UI_TREE_EVENT_ACTION_ACTIVATED:
    set_status(_("Trailing row action activated."));
    break;
  case PLAINROOT_UI_TREE_EVENT_SELECTION_CHANGED:
    set_status(_("Tree selection changed."));
    break;
  case PLAINROOT_UI_TREE_EVENT_ROW_ENTERED:
    set_status(_("Pointer is over a tree row."));
    break;
  case PLAINROOT_UI_TREE_EVENT_CHILDREN_REQUESTED: {
    if (event->node_id == 9 && !reported_load_error_) {
      const char *message =
          _("The example source is unavailable. Expand to retry.");
      uint8_t accepted = 0;
      (void)plainroot_ui_tree_complete_children_v1(
          tree, event->node_id, event->request_token, nullptr, 0,
          PLAINROOT_UI_TREE_CHILDREN_ERROR, message,
          static_cast<uint32_t>(std::string_view(message).size()), &accepted);
      reported_load_error_ = accepted != 0;
      set_status(_("Simulated load error. Expand the row again to retry."));
      break;
    }

    const uint64_t parent_id = event->node_id;
    const bool retry = parent_id == 9;
    const char *first_label = retry ? _("Archive index") : _("LICENSES");
    const char *second_label = retry ? _("Source files") : _("patches");
    std::array children{
        node(parent_id * 10, parent_id, 0, first_label,
             retry ? PLAINROOT_UI_ICON_INSERT_DRIVE_FILE
                   : PLAINROOT_UI_ICON_INSERT_DRIVE_FILE,
             true, false, false, PLAINROOT_UI_TREE_CHILDREN_LOADED),
        node(parent_id * 10 + 1, parent_id, 1, second_label,
             retry ? PLAINROOT_UI_ICON_FOLDER : PLAINROOT_UI_ICON_FOLDER, true,
             false, false, PLAINROOT_UI_TREE_CHILDREN_LOADED)};
    uint8_t accepted = 0;
    (void)plainroot_ui_tree_complete_children_v1(
        tree, parent_id, event->request_token, children.data(), children.size(),
        PLAINROOT_UI_TREE_CHILDREN_LOADED, nullptr, 0, &accepted);
    if (accepted != 0) {
      set_status(retry ? _("Retry loaded successfully.")
                       : _("Lazy children loaded successfully."));
    }
    break;
  }
  default:
    break;
  }
}

void TreeShowcaseDemo::set_status(const char *message) {
  if (status_ == nullptr || message == nullptr)
    return;
  if (plainroot_ui_rich_text_clear_v1(status_) == PLAINROOT_UI_RESULT_OK)
    (void)plainroot_ui_rich_text_append_v1(
        status_, message, static_cast<uint32_t>(std::string_view(message).size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr, nullptr);
}

} // namespace showcase

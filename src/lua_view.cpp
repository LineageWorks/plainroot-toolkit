#include <plainroot/toolkit_lua/toolkit_lua.h>

#include "application_manifest_internal.hpp"
#include "model_collection_internal.hpp"

#include <plainroot/config/config.hpp>
#include <plainroot/core/log.h>
#include <plainroot/state/form.h>
#include <plainroot/state/state.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/validation/validation.hpp>
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/motion.h>
#include <plainroot/ui/style.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

struct plainroot_toolkit_lua_view;

struct LuaViewLifetime {
  std::atomic<plainroot_toolkit_lua_view *> view{nullptr};
};

struct plainroot_toolkit_lua_action_request {
  std::atomic<uint32_t> references{1};
  std::atomic<bool> completed{false};
  std::shared_ptr<LuaViewLifetime> lifetime;
  plainroot_toolkit_application *application = nullptr;
  std::string action_id;
  uint64_t id = 0;
};

struct plainroot_toolkit_lua_state_link {
  plainroot_toolkit_lua_view *view = nullptr;
  plainroot_toolkit_application *application = nullptr;
  plainroot_state_store *store = nullptr;
  plainroot_state_subscription *subscription = nullptr;
  bool attached = false;

  ~plainroot_toolkit_lua_state_link();
};

struct plainroot_toolkit_lua_state_condition {
  std::string state_key_name;
  plainroot_state_key_v1 state_key{};
  bool value = false;
  std::vector<plainroot_ui_widget *> visible_widgets;
  std::vector<plainroot_ui_widget *> enabled_widgets;
};

struct RowField {
  std::string name;
  uint32_t type = 0;
  std::string collection;
  std::string row_id;
  plainroot::toolkit::model::ModelScalar key;
};

struct plainroot_toolkit_lua_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  std::optional<RowField> row_field;
  std::string value;
  std::string initial_value;
  std::string state_key_name;
  plainroot_state_key_v1 state_key{};
  bool value_from_field = false;
  bool password = false;
  bool dirty = false;
  std::vector<plainroot_ui_widget *> widgets;
};

struct plainroot_toolkit_lua_boolean_binding {
  struct Widget {
    plainroot_ui_widget *widget;
    decltype(&plainroot_ui_switch_set_checked_v1) set_checked;
  };
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  std::optional<RowField> row_field;
  bool value = false;
  bool initial_value = false;
  std::string state_key_name;
  plainroot_state_key_v1 state_key{};
  bool dirty = false;
  bool updating_widgets = false;
  std::vector<Widget> widgets;
};

struct plainroot_toolkit_lua_number_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  std::string id;
  std::optional<RowField> row_field;
  double value = 0.0;
  double initial_value = 0.0;
  std::string state_key_name;
  plainroot_state_key_v1 state_key{};
  double minimum = 0.0;
  double maximum = 0.0;
  double step = 0.0;
  bool selection = false;
  std::vector<int32_t> selection_values;
  bool dirty = false;
  bool updating_widgets = false;
  std::vector<std::pair<plainroot_ui_widget *, bool>> widgets;
};

struct plainroot_toolkit_lua_action_binding {
  plainroot_toolkit_lua_view *view = nullptr;
  plainroot_ui_widget *widget = nullptr;
  std::string action_id;
  std::string destination;
  struct Argument {
    std::string name;
    uint32_t value_type = 0;
    std::variant<std::string, bool, int64_t, uint64_t, double> value;
  };
  std::vector<Argument> arguments;
  plainroot_toolkit_lua_action_binding *secondary = nullptr;
  std::vector<std::pair<int32_t, plainroot_toolkit_lua_action_binding *>> drawer_actions;
};

struct plainroot_toolkit_lua_action_definition {
  struct Argument {
    std::string name;
    uint32_t value_type = 0;
  };
  std::string action_id;
  std::vector<Argument> arguments;
};

struct plainroot_toolkit_lua_route_definition {
  std::string route_id;
};

struct LuaNavigationTab {
  std::string page_id;
  std::string label;
};

struct LuaNavigationDestination {
  uint32_t destination_id = 0;
  std::string route_id;
  std::string label;
  uint32_t icon = 0;
  std::string page_id;
  std::vector<LuaNavigationTab> tabs;
};

struct LuaNavigationAction {
  std::string action_id;
  std::string label;
  std::string destination_route;
  uint32_t icon = 0;
};

struct LuaNavigationManifest {
  std::string application_title;
  std::string open_navigation;
  std::string close_navigation;
  std::string start_destination;
  std::vector<LuaNavigationDestination> destinations;
  std::vector<LuaNavigationAction> actions;
};

struct LuaDialogFragment {
  std::string id;
  plainroot_ui_widget *widget = nullptr;
};

struct plainroot_toolkit_lua_form_field;

struct FormControllerDeleter {
  void operator()(plainroot_state_form *form) const noexcept {
    plainroot_state_form_release_v1(form);
  }
};

using plainroot::toolkit::model::ModelCollection;
using plainroot::toolkit::model::ModelItem;
using plainroot::toolkit::model::ModelScalar;

struct ManifestRelease {
  void operator()(const plainroot_toolkit_lua_application_manifest *manifest) const noexcept {
    plainroot::toolkit::lua::release_manifest(manifest);
  }
};

struct plainroot_toolkit_lua_view {
  plainroot_toolkit_lua_view() = default;
  plainroot_toolkit_lua_view(const plainroot_toolkit_lua_view &) = delete;
  plainroot_toolkit_lua_view &
  operator=(const plainroot_toolkit_lua_view &) = delete;
  plainroot_toolkit_lua_view(plainroot_toolkit_lua_view &&) noexcept = default;
  plainroot_toolkit_lua_view &
  operator=(plainroot_toolkit_lua_view &&) noexcept = default;
  plainroot_ui_context *context = nullptr;
  plainroot_ui_widget *parent = nullptr;
  plainroot_ui_widget *root = nullptr;
  std::string source_path;
  std::unique_ptr<const plainroot_toolkit_lua_application_manifest, ManifestRelease> manifest;
  std::string resource_id;
  uint32_t maximum_nodes = 0;
  uint32_t maximum_depth = 0;
  plainroot_toolkit_lua_translate_fn translate = nullptr;
  plainroot_toolkit_lua_action_fn action = nullptr;
  plainroot_toolkit_lua_action_event_fn action_event = nullptr;
  plainroot_toolkit_lua_action_event_v2_fn action_event_v2 = nullptr;
  plainroot_toolkit_lua_action_result_fn action_result = nullptr;
  plainroot_toolkit_lua_route_fn route = nullptr;
  plainroot_toolkit_lua_row_edit_fn row_edit = nullptr;
  bool dispatching_row_edit = false;
  std::vector<plainroot_toolkit_lua_action_definition> action_definitions;
  std::vector<plainroot_toolkit_lua_route_definition> route_definitions;
  LuaNavigationManifest navigation;
  std::vector<LuaDialogFragment> dialogs;
  std::unordered_map<std::string, plainroot_ui_widget *> host_slots;
  struct PageBinding {
    plainroot_ui_widget *widget = nullptr;
    bool crossfade = false;
    bool native_paging = false;
  };
  std::map<std::string, PageBinding, std::less<>> page_bindings;
  std::map<std::string, plainroot_ui_widget *, std::less<>> progress_indicators;
  std::map<std::string, plainroot_ui_widget *, std::less<>> date_time_pickers;
  struct ImageBinding {
    std::string resource;
    plainroot_ui_widget* widget;
    plainroot_ui_widget* model_row;
  };
  std::vector<ImageBinding> images;
  std::shared_ptr<LuaViewLifetime> lifetime;
  struct ModelRowWidget {
    std::string collection;
    std::string repeat_id;
    ModelScalar key;
    size_t item_index = 0;
    plainroot_ui_widget *widget = nullptr;
    plainroot_ui_widget *parent = nullptr;
  };
  struct ModelRepeatWidget {
    std::string id;
    plainroot_ui_widget *widget = nullptr;
    plainroot_ui_widget *parent = nullptr;
  };
  std::vector<ModelCollection> model_collections;
  std::vector<ModelRowWidget> model_rows;
  // Includes hidden controls omitted from accessibility traversal.
  std::unordered_map<plainroot_ui_widget *, plainroot_ui_widget *> widget_rows;
  std::vector<ModelRepeatWidget> model_repeats;
  std::unordered_map<std::string, std::string> model_repeat_templates;
  void *user_data = nullptr;
  plainroot_toolkit_lua_string_changed_fn string_changed = nullptr;
  void *string_changed_user_data = nullptr;
  plainroot_toolkit_lua_boolean_changed_fn boolean_changed = nullptr;
  void *boolean_changed_user_data = nullptr;
  plainroot_toolkit_lua_number_changed_fn number_changed = nullptr;
  void *number_changed_user_data = nullptr;
  plainroot_toolkit_application *application = nullptr;
  plainroot_state_store *state_store = nullptr;
  bool applying_external_state = false;
  std::vector<plainroot_toolkit_lua_state_condition> state_conditions;
  std::vector<std::unique_ptr<plainroot_toolkit_lua_action_binding>> actions;
  std::unordered_map<std::string,
                     std::unique_ptr<plainroot_toolkit_lua_binding>>
      bindings;
  std::unordered_map<std::string,
                     std::unique_ptr<plainroot_toolkit_lua_boolean_binding>>
      boolean_bindings;
  std::unordered_map<std::string,
                     std::unique_ptr<plainroot_toolkit_lua_number_binding>>
      number_bindings;
  std::vector<std::unique_ptr<plainroot_toolkit_lua_form_field>> form_fields;
  std::unique_ptr<plainroot_state_form, FormControllerDeleter> form_controller;
  bool external_form_controller = false;
  bool validation_attempted = false;
  std::unique_ptr<plainroot_toolkit_lua_state_link> state_link;
};

plainroot_toolkit_lua_state_link::~plainroot_toolkit_lua_state_link() {
  if (subscription != nullptr && store != nullptr) {
    (void)plainroot_state_subscription_unsubscribe_v1(store, subscription);
    plainroot_state_subscription_release_v1(subscription);
    subscription = nullptr;
  }
  if (attached && application != nullptr && store != nullptr) {
    (void)plainroot_toolkit_application_detach_state_store_v1(application,
                                                              store);
    attached = false;
  }
}

namespace {

constexpr uint32_t kDefaultMaximumNodes = 1024;
constexpr uint32_t kHardMaximumNodes = 4096;
constexpr uint32_t kDefaultMaximumDepth = 24;
constexpr uint32_t kHardMaximumDepth = 32;
constexpr uint32_t kMaximumComponentDefinitions = 64;
constexpr uint32_t kMaximumComponentParameters = 32;
constexpr uint32_t kMaximumNavigationDestinations = 64;
constexpr uint32_t kMaximumNavigationTabs = 32;
std::atomic<uint64_t> next_action_request_id{1};
constexpr size_t kMaximumTextBytes = 4096;
constexpr size_t kMaximumClassBytes = 256;
constexpr size_t kMaximumActionBytes = 128;
constexpr uint32_t kMaximumActionDefinitions = 128;
constexpr uint32_t kMaximumRouteDefinitions = 128;
constexpr uint32_t kMaximumActionArguments = 16;
constexpr size_t kMaximumActionArgumentNameBytes = 64;
constexpr size_t kMaximumActionArgumentTextBytes = 4096;
constexpr size_t kMaximumExpandedModelBytes = 4 * 1024 * 1024;
constexpr size_t kMaximumBindingBytes = 128;
constexpr size_t kMaximumComponentNameBytes = 64;
constexpr size_t kMaximumParameterNameBytes = 64;
constexpr size_t kMaximumStateKeyBytes = PLAINROOT_STATE_MAX_KEY_NAME_BYTES;
constexpr uint32_t kMaximumFormRules = 16;
constexpr uint32_t kMaximumRuleLength = 4096;
constexpr uint32_t kMaximumRulePatternBytes = 2048;

using Value = plainroot::config::ValueView;
using plainroot::toolkit::model::copy_model_collections;
using plainroot::toolkit::model::find_model_field;
using plainroot::toolkit::model::focused_widget_in_subtree;
using plainroot::toolkit::model::focus_adjacent_widget;
using plainroot::toolkit::model::model_value_view;
using plainroot::toolkit::model::same_model_schema;
using plainroot::toolkit::model::try_focus_subtree;
using plainroot::toolkit::model::widget_in_subtree;
using plainroot::toolkit::model::valid_identifier;
using plainroot::toolkit::model::valid_utf8;

using ModelRowWidget = plainroot_toolkit_lua_view::ModelRowWidget;
using ModelRepeatWidget = plainroot_toolkit_lua_view::ModelRepeatWidget;

enum class NodeType {
  column,
  row,
  host_slot,
  adaptive_grid,
  grid,
  wrap,
  adaptive_box,
  alignment,
  centered_row,
  overlay,
  toolbar,
  split_pane,
  tabs,
  tab_page,
  view_switcher,
  disclosure,
  responsive_view,
  vertical_scroll,
  horizontal_scroll,
  scroll_area,
  padding,
  card,
  callout,
  divider,
  label,
  paragraph,
  link,
  rich_text,
  image,
  icon,
  code_block,
  progress_indicator,
  icon_button,
  toggle_icon_button,
  assist_chip,
  filter_chip,
  suggestion_chip,
  input_chip,
  fab,
  extended_fab,
  split_button,
  form_field,
  pagination,
  carousel,
  list,
  list_item,
  date_picker,
  time_picker,
  text_field,
  search_field,
  password_field,
  text_area,
  switch_control,
  checkbox,
  slider_control,
  number_stepper,
  dropdown,
  radio_group,
  list_box,
  button_group,
  button,
  table,
  repeat,
  row_selection,
  navigation_drawer,
  menu_button,
  app_bar
};

bool is_boolean_control(NodeType type) {
  return type == NodeType::switch_control || type == NodeType::checkbox ||
      type == NodeType::toggle_icon_button || type == NodeType::filter_chip;
}

bool is_action_button(NodeType type) {
  return type == NodeType::button || type == NodeType::row_selection || type == NodeType::icon_button || type == NodeType::fab ||
      type == NodeType::extended_fab || type == NodeType::split_button ||
      type == NodeType::assist_chip || type == NodeType::suggestion_chip || type == NodeType::input_chip;
}

bool is_paged_widget(NodeType type) {
  return type == NodeType::pagination || type == NodeType::carousel;
}

bool is_date_time_picker(NodeType type) {
  return type == NodeType::date_picker || type == NodeType::time_picker;
}

bool is_field_variant(NodeType type) {
  return type == NodeType::search_field || type == NodeType::password_field;
}

bool is_text_input(NodeType type) {
  return type == NodeType::text_field || type == NodeType::text_area || is_field_variant(type);
}

bool is_selection_control(NodeType type) {
  return type == NodeType::dropdown || type == NodeType::radio_group ||
      type == NodeType::list_box || type == NodeType::button_group;
}

bool is_scroll_area(NodeType type) {
  return type == NodeType::vertical_scroll || type == NodeType::horizontal_scroll ||
      type == NodeType::scroll_area;
}

enum class TextRuleType {
  required,
  nonblank,
  email,
  length,
  maximum_bytes,
  pattern,
};

struct TextRule {
  TextRuleType type = TextRuleType::required;
  std::string message;
  uint32_t minimum = 0;
  uint32_t maximum = 0;
  plainroot::validation::CompiledPattern pattern;
};

struct SelectionOption {
  std::string label;
  int32_t value = 0;
  uint32_t icon = 0;
  std::string action;
};

enum class MenuEntryType { command, separator, submenu };

struct MenuEntry {
  MenuEntryType type = MenuEntryType::command;
  std::string label;
  std::string action;
  bool enabled = true;
  std::vector<MenuEntry> children;
};

struct BarAction {
  uint32_t id = 0;
  uint32_t icon = 0;
  std::string label;
  std::string action;
  std::optional<std::vector<MenuEntry>> menu;
  bool enabled = true;
};

struct AppBar {
  std::optional<BarAction> leading;
  std::vector<BarAction> trailing;
};

struct TableColumn {
  std::string field;
  std::string header;
  float width_weight = 1.0F;
};

struct ResponsiveRule {
  uint32_t branch_index = 0;
  plainroot_ui_responsive_rule_v1 rule{};
};

struct ActionArgumentLiteral {
  std::string name;
  uint32_t value_type = 0;
  std::variant<std::string, bool, int64_t, uint64_t, double> value;
  std::string model_field;
  bool model_key = false;
};

struct DatePicker {
  plainroot_core_civil_date_v1 value{};
  plainroot_core_civil_date_v1 minimum{};
  plainroot_core_civil_date_v1 maximum{};
  plainroot_core_civil_date_v1 today{};
  uint32_t calendar = PLAINROOT_UI_CALENDAR_GREGORIAN;
  uint32_t first_weekday = PLAINROOT_UI_DATE_PICKER_FIRST_WEEKDAY_LOCALE;
};

struct TimePicker {
  plainroot_core_time_of_day_v1 value{};
  plainroot_core_time_of_day_v1 minimum{};
  plainroot_core_time_of_day_v1 maximum{};
  uint32_t mode = PLAINROOT_UI_TIME_PICKER_DIAL;
  bool use_24_hour_time = true;
  std::string am_label;
  std::string pm_label;
  std::string dial_label;
  std::string input_label;
};

struct RichTextSpan {
  std::string id;
  std::string text;
  std::string action;
  uint32_t decoration = 0;
};

struct Media {
  std::string resource;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t size = 24;
  uint32_t fit = PLAINROOT_UI_IMAGE_FIT_CONTAIN;
  uint32_t color = PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  bool decorative = false;
};

struct Node {
  NodeType type = NodeType::column;
  std::string text;
  std::string slot_id;
  uint32_t progress_shape = PLAINROOT_UI_PROGRESS_LINEAR;
  bool progress_indeterminate = false;
  uint32_t icon = 0;
  uint32_t fab_size = PLAINROOT_UI_FAB_SIZE_STANDARD;
  std::string placeholder;
  std::string accessible_name;
  std::string tooltip_text;
  std::string tooltip_details;
  std::string badge_label;
  std::string badge_description;
  std::string description;
  std::string action;
  std::string secondary_action;
  std::string destination;
  std::string binding;
  std::string state_key;
  std::string visible_state_key;
  std::string enabled_state_key;
  std::string classes;
  std::string model_collection;
  std::string repeat_id;
  std::string model_repeat_id;
  std::string model_text_field;
  std::string model_accessible_name_field;
  std::string model_checked_field;
  std::string visible_field, enabled_field;
  bool row_visible = true, row_enabled = true;
  std::optional<RowField> row_field;
  std::optional<ModelScalar> model_key;
  std::optional<size_t> model_item_index;
  float flex = 0.0F;
  float spacing = 0.0F;
  float row_spacing = 12.0F;
  float breakpoint = 600.0F;
  uint32_t compact_axis = PLAINROOT_UI_AXIS_VERTICAL;
  uint32_t expanded_axis = PLAINROOT_UI_AXIS_HORIZONTAL;
  uint32_t horizontal_alignment = PLAINROOT_UI_ALIGN_STRETCH;
  uint32_t vertical_alignment = PLAINROOT_UI_ALIGN_STRETCH;
  uint32_t split_axis = PLAINROOT_UI_AXIS_HORIZONTAL;
  uint32_t first_percent = 50;
  uint32_t first_minimum = 0;
  uint32_t second_minimum = 0;
  uint32_t divider_size = 8;
  uint32_t toolbar_end = 0;
  std::optional<uint32_t> initial_tab_index;
  std::string page_binding;
  std::string previous_label;
  std::string next_label;
  uint32_t page_count = 0;
  uint32_t page_index = 0;
  bool page_crossfade = false;
  std::optional<uint32_t> header_action_index;
  bool expanded = false;
  float min_column_width = 0.0F;
  uint32_t max_columns = 1;
  std::optional<uint32_t> responsive_default_index;
  bool has_text = false;
  bool checked = false;
  bool show_selection_indicator = true;
  double minimum = 0.0;
  double maximum = 0.0;
  double step = 0.0;
  double number_value = 0.0;
  std::vector<SelectionOption> options;
  bool compact_drawer = false;
  std::variant<std::monostate, std::vector<MenuEntry>, AppBar> chrome;
  std::vector<TableColumn> table_columns;
  std::vector<ResponsiveRule> responsive_rules;
  uint32_t style = PLAINROOT_UI_BUTTON_STYLE_FILLED;
  uint32_t typography = PLAINROOT_UI_LABEL_BODY;
  uint32_t card_variant = PLAINROOT_UI_CARD_FILLED;
  uint32_t list_item_variant = PLAINROOT_UI_LIST_ITEM_ONE_LINE;
  uint32_t callout_color = PLAINROOT_UI_COLOR_INFO_V5;
  uint32_t divider_axis = PLAINROOT_UI_AXIS_HORIZONTAL;
  uint32_t viewport_width = 0;
  uint32_t viewport_height = 0;
  uint32_t content_width = 0;
  uint32_t content_height = 0;
  uint32_t visible_lines = 3;
  uint32_t maximum_bytes = static_cast<uint32_t>(kMaximumTextBytes);
  std::vector<TextRule> validation_rules;
  std::vector<ActionArgumentLiteral> action_arguments;
  std::vector<RichTextSpan> spans;
  Media media;
  std::variant<std::monostate, DatePicker, TimePicker> picker;
  std::vector<Node> children;
};

void append_node_signature_part(std::string *signature,
                                std::string_view value) {
  signature->append(std::to_string(value.size()));
  signature->push_back(':');
  signature->append(value);
}

void append_node_signature_number(std::string *signature, uint64_t value) {
  append_node_signature_part(signature, std::to_string(value));
}

void append_node_signature_scalar(std::string *signature,
                                  const ModelScalar &value) {
  append_node_signature_number(signature, value.index());
  std::visit([signature](const auto &item) {
    using T = std::decay_t<decltype(item)>;
    if constexpr (std::is_same_v<T, std::string>) {
      append_node_signature_part(signature, item);
    } else if constexpr (std::is_same_v<T, bool>) {
      append_node_signature_number(signature, item ? 1U : 0U);
    } else if constexpr (std::is_same_v<T, double>) {
      append_node_signature_number(signature, std::bit_cast<uint64_t>(item));
    } else {
      append_node_signature_part(signature, std::to_string(item));
    }
  }, value);
}

void append_node_signature(std::string *signature, const Node &node) {
  append_node_signature_number(signature, static_cast<uint64_t>(node.type));
  append_node_signature_part(signature, node.text);
  append_node_signature_part(signature, node.placeholder);
  append_node_signature_part(signature, node.accessible_name);
  append_node_signature_part(signature, node.description);
  append_node_signature_part(signature, node.action);
  append_node_signature_part(signature, node.secondary_action);
  append_node_signature_part(signature, node.media.resource);
  append_node_signature_number(signature, node.media.width);
  append_node_signature_number(signature, node.media.height);
  append_node_signature_number(signature, node.media.size);
  append_node_signature_number(signature, node.media.fit);
  append_node_signature_number(signature, node.media.color);
  append_node_signature_number(signature, node.media.decorative);
  append_node_signature_number(signature, node.spans.size());
  for (const auto& span : node.spans) {
    append_node_signature_part(signature, span.id);
    append_node_signature_part(signature, span.text);
    append_node_signature_part(signature, span.action);
    append_node_signature_number(signature, span.decoration);
  }
  append_node_signature_part(signature, node.destination);
  append_node_signature_part(signature, node.binding);
  append_node_signature_part(signature, node.row_field ? node.row_field->name : "");
  append_node_signature_part(signature, node.visible_field);
  append_node_signature_part(signature, node.enabled_field);
  append_node_signature_part(signature, node.state_key);
  append_node_signature_part(signature, node.visible_state_key);
  append_node_signature_part(signature, node.enabled_state_key);
  append_node_signature_part(signature, node.classes);
  append_node_signature_part(signature, node.model_collection);
  append_node_signature_part(signature, node.repeat_id);
  append_node_signature_part(signature, node.model_repeat_id);
  append_node_signature_part(signature, node.model_text_field);
  append_node_signature_part(signature, node.model_accessible_name_field);
  append_node_signature_part(signature, node.model_checked_field);
  append_node_signature_number(signature, node.model_key.has_value() ? 1U : 0U);
  if (node.model_key.has_value())
    append_node_signature_scalar(signature, *node.model_key);
  append_node_signature_number(signature,
                               node.model_item_index.has_value() ? 1U : 0U);
  if (node.model_item_index.has_value())
    append_node_signature_number(signature, *node.model_item_index);
  append_node_signature_number(signature, std::bit_cast<uint32_t>(node.flex));
  append_node_signature_number(signature,
                               std::bit_cast<uint32_t>(node.spacing));
  append_node_signature_number(signature, std::bit_cast<uint32_t>(node.row_spacing));
  append_node_signature_number(signature, std::bit_cast<uint32_t>(node.breakpoint));
  append_node_signature_number(signature, node.compact_axis);
  append_node_signature_number(signature, node.expanded_axis);
  append_node_signature_number(signature, node.horizontal_alignment);
  append_node_signature_number(signature, node.vertical_alignment);
  append_node_signature_number(signature, node.split_axis);
  append_node_signature_number(signature, node.first_percent);
  append_node_signature_number(signature, node.first_minimum);
  append_node_signature_number(signature, node.second_minimum);
  append_node_signature_number(signature, node.divider_size);
  append_node_signature_number(signature, node.toolbar_end);
  append_node_signature_number(signature, node.initial_tab_index.value_or(UINT32_MAX));
  append_node_signature_part(signature, node.page_binding);
  append_node_signature_part(signature, node.previous_label);
  append_node_signature_part(signature, node.next_label);
  append_node_signature_number(signature, node.page_count);
  append_node_signature_number(signature, node.page_index);
  append_node_signature_part(signature, node.tooltip_text);
  append_node_signature_part(signature, node.tooltip_details);
  append_node_signature_part(signature, node.badge_label);
  append_node_signature_part(signature, node.badge_description);
  append_node_signature_number(signature, node.page_crossfade);
  append_node_signature_number(signature, node.header_action_index.value_or(UINT32_MAX));
  append_node_signature_number(signature, node.expanded);
  append_node_signature_number(signature,
                               std::bit_cast<uint32_t>(node.min_column_width));
  append_node_signature_number(signature, node.max_columns);
  append_node_signature_number(
      signature, node.responsive_default_index.has_value() ? 1U : 0U);
  if (node.responsive_default_index.has_value())
    append_node_signature_number(signature, *node.responsive_default_index);
  append_node_signature_number(signature, node.responsive_rules.size());
  for (const auto &entry : node.responsive_rules) {
    append_node_signature_number(signature, entry.branch_index);
    append_node_signature_number(signature, entry.rule.width_class);
    append_node_signature_number(signature, entry.rule.height_class);
    append_node_signature_number(signature, entry.rule.constraint_flags);
    append_node_signature_number(signature,
                                 std::bit_cast<uint32_t>(entry.rule.min_width));
    append_node_signature_number(signature,
                                 std::bit_cast<uint32_t>(entry.rule.max_width));
    append_node_signature_number(signature,
                                 std::bit_cast<uint32_t>(entry.rule.min_height));
    append_node_signature_number(signature,
                                 std::bit_cast<uint32_t>(entry.rule.max_height));
  }
  append_node_signature_number(signature, node.has_text ? 1U : 0U);
  append_node_signature_number(signature, node.checked ? 1U : 0U);
  append_node_signature_number(signature, node.show_selection_indicator);
  append_node_signature_number(signature,
                               std::bit_cast<uint64_t>(node.minimum));
  append_node_signature_number(signature,
                               std::bit_cast<uint64_t>(node.maximum));
  append_node_signature_number(signature,
                               std::bit_cast<uint64_t>(node.step));
  append_node_signature_number(signature,
                               std::bit_cast<uint64_t>(node.number_value));
  append_node_signature_number(signature, node.style);
  append_node_signature_number(signature, node.typography);
  append_node_signature_number(signature, node.card_variant);
  append_node_signature_number(signature, node.callout_color);
  append_node_signature_number(signature, node.divider_axis);
  append_node_signature_number(signature, node.viewport_width);
  append_node_signature_number(signature, node.viewport_height);
  append_node_signature_number(signature, node.content_width);
  append_node_signature_number(signature, node.content_height);
  append_node_signature_number(signature, node.visible_lines);
  append_node_signature_number(signature, node.progress_shape);
  append_node_signature_number(signature, node.icon);
  append_node_signature_number(signature, node.list_item_variant);
  append_node_signature_number(signature, node.fab_size);
  append_node_signature_number(signature, node.progress_indeterminate ? 1U : 0U);
  append_node_signature_number(signature, node.maximum_bytes);
  append_node_signature_number(signature, node.validation_rules.size());
  for (const auto &rule : node.validation_rules) {
    append_node_signature_number(signature, static_cast<uint64_t>(rule.type));
    append_node_signature_part(signature, rule.message);
    append_node_signature_number(signature, rule.minimum);
    append_node_signature_number(signature, rule.maximum);
  }
  append_node_signature_number(signature, node.action_arguments.size());
  for (const auto &argument : node.action_arguments) {
    append_node_signature_part(signature, argument.name);
    append_node_signature_number(signature, argument.value_type);
    append_node_signature_scalar(signature, argument.value);
    append_node_signature_part(signature, argument.model_field);
    append_node_signature_number(signature, argument.model_key ? 1U : 0U);
  }
  append_node_signature_number(signature, node.options.size());
  append_node_signature_number(signature, node.compact_drawer ? 1U : 0U);
  for (const auto &option : node.options) {
    append_node_signature_part(signature, option.label);
    append_node_signature_number(signature,
                                 static_cast<uint64_t>(
                                     static_cast<int64_t>(option.value)));
    append_node_signature_number(signature, option.icon);
    append_node_signature_part(signature, option.action);
  }
  append_node_signature_number(signature, node.table_columns.size());
  for (const auto &column : node.table_columns) {
    append_node_signature_part(signature, column.field);
    append_node_signature_part(signature, column.header);
    append_node_signature_number(signature,
                                 std::bit_cast<uint32_t>(column.width_weight));
  }
  append_node_signature_number(signature, node.children.size());
  for (const auto &child : node.children)
    append_node_signature(signature, child);
}

std::string node_signature(const Node &node) {
  std::string result;
  append_node_signature(&result, node);
  return result;
}

}  // namespace

struct plainroot_toolkit_lua_form_field {
  std::string binding_id;
  std::vector<TextRule> rules;
  plainroot_ui_widget *widget = nullptr;
};

namespace {

using ComponentParameters = std::unordered_map<std::string, Value>;

struct ComponentDefinition {
  Value root;
  ComponentParameters parameters;
};

using ComponentDefinitions =
    std::unordered_map<std::string, ComponentDefinition>;

void set_error(char *buffer, size_t capacity, std::string_view message) noexcept {
  if (buffer == nullptr || capacity == 0) return;
  const size_t count = std::min(capacity - 1, message.size());
  if (count != 0) std::memcpy(buffer, message.data(), count);
  buffer[count] = '\0';
}

bool object_has(Value object, std::string_view key) noexcept {
  if (object.type() != PLAINROOT_CONFIG_VALUE_OBJECT) return false;
  for (size_t index = 0; index < object.size(); ++index)
    if (object.key_at(index) == key) return true;
  return false;
}

bool object_keys_are(Value object, std::initializer_list<std::string_view> allowed,
                     std::string_view path, std::string *error) {
  if (object.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
      object.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
    *error = std::string(path) + " must be an object";
    return false;
  }
  for (size_t index = 0; index < object.size(); ++index) {
    const auto key = object.key_at(index);
    if ((key == "visible_state_key" || key == "enabled_state_key" || key == "visible_when" || key == "enabled_when") &&
        std::find(allowed.begin(), allowed.end(), "classes") != allowed.end())
      continue;
    if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
      *error = std::string(path) + " has unknown property '" +
               std::string(key) + "'";
      return false;
    }
  }
  return true;
}

bool read_string(Value value, std::string *output, std::string_view path,
                 size_t maximum_bytes, std::string *error,
                 bool allow_empty = true) {
  if (value.type() != PLAINROOT_CONFIG_VALUE_STRING) {
    *error = std::string(path) + " must be a string";
    return false;
  }
  const auto source = value.string();
  if ((!allow_empty && source.empty()) || source.size() > maximum_bytes ||
      !valid_utf8(source)) {
    *error = std::string(path) + " must be valid UTF-8 within its size limit";
    return false;
  }
  output->assign(source);
  return true;
}

bool valid_action_value_type(uint32_t value_type) noexcept {
  return value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT ||
         value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL ||
         value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64 ||
         value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64 ||
         value_type == PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64;
}

uint32_t action_type_for_model_type(uint32_t value_type) noexcept {
  switch (value_type) {
    case PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT:
      return PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT;
    case PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_BOOL:
      return PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL;
    case PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_I64:
      return PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64;
    case PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_U64:
      return PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64;
    case PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_F64:
      return PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64;
    default:
      return 0;
  }
}

bool charge_expanded_model(size_t *aggregate_bytes, size_t bytes,
                           std::string *error) {
  if (bytes > kMaximumExpandedModelBytes ||
      *aggregate_bytes > kMaximumExpandedModelBytes - bytes) {
    *error = "expanded repeat data exceeds its aggregate byte limit";
    return false;
  }
  *aggregate_bytes += bytes;
  return true;
}

bool charge_expanded_node_copy(const Node &node, size_t *aggregate_bytes,
                               std::string *error) {
  size_t node_bytes = sizeof(Node) + node.text.size() + node.placeholder.size() +
      node.accessible_name.size() + node.description.size() +
      node.action.size() + node.secondary_action.size() + node.binding.size() + node.state_key.size() +
      node.classes.size() + node.model_collection.size() +
      node.model_text_field.size() + node.model_checked_field.size() + node.previous_label.size() + node.next_label.size() + node.page_binding.size();
  node_bytes += node.visible_field.size() + node.enabled_field.size() +
      (node.row_field ? node.row_field->name.size() : 0);
  node_bytes += node.responsive_rules.size() * sizeof(ResponsiveRule);
  if (!charge_expanded_model(aggregate_bytes, node_bytes, error)) return false;
  for (const auto &argument : node.action_arguments) {
    size_t argument_bytes = sizeof(ActionArgumentLiteral) +
        argument.name.size() + argument.model_field.size();
    if (const auto *text = std::get_if<std::string>(&argument.value))
      argument_bytes += text->size();
    if (!charge_expanded_model(aggregate_bytes, argument_bytes, error))
      return false;
  }
  for (const auto &child : node.children)
    if (!charge_expanded_node_copy(child, aggregate_bytes, error))
      return false;
  return true;
}

struct PublicModelStorage {
  explicit PublicModelStorage(const std::vector<ModelCollection> &source)
      : field_definitions(source.size()), item_values(source.size()),
        items(source.size()), collections(source.size()) {
    for (size_t collection_index = 0; collection_index < source.size();
         ++collection_index) {
      const auto &source_collection = source[collection_index];
      auto &fields = field_definitions[collection_index];
      fields.reserve(source_collection.fields.size());
      for (const auto &source_field : source_collection.fields) {
        plainroot_toolkit_lua_model_field_definition_v1 field{};
        field.struct_size = sizeof(field);
        field.name_utf8 = source_field.name.data();
        field.name_length = static_cast<uint32_t>(source_field.name.size());
        field.value_type = source_field.value_type;
        fields.push_back(field);
      }

      auto &row_values = item_values[collection_index];
      row_values.resize(source_collection.items.size());
      for (size_t item_index = 0;
           item_index < source_collection.items.size(); ++item_index) {
        const auto &source_item = source_collection.items[item_index];
        auto &values = row_values[item_index];
        values.reserve(source_item.fields.size());
        for (const auto &value : source_item.fields)
          values.push_back(model_value_view(value));
      }

      auto &public_items = items[collection_index];
      public_items.reserve(source_collection.items.size());
      for (size_t item_index = 0;
           item_index < source_collection.items.size(); ++item_index) {
        plainroot_toolkit_lua_model_item_v1 item{};
        item.struct_size = sizeof(item);
        item.key = model_value_view(source_collection.items[item_index].key);
        item.fields = row_values[item_index].empty()
            ? nullptr : row_values[item_index].data();
        item.field_count = static_cast<uint32_t>(row_values[item_index].size());
        public_items.push_back(item);
      }
    }

    for (size_t index = 0; index < source.size(); ++index) {
      plainroot_toolkit_lua_model_collection_v1 collection{};
      collection.struct_size = sizeof(collection);
      collection.name_utf8 = source[index].name.data();
      collection.name_length = static_cast<uint32_t>(source[index].name.size());
      collection.key_type = source[index].key_type;
      collection.fields = field_definitions[index].empty()
          ? nullptr : field_definitions[index].data();
      collection.field_count =
          static_cast<uint32_t>(field_definitions[index].size());
      collection.items = items[index].empty() ? nullptr : items[index].data();
      collection.item_count = static_cast<uint32_t>(items[index].size());
      collections[index] = collection;
    }
  }

  std::vector<std::vector<plainroot_toolkit_lua_model_field_definition_v1>>
      field_definitions;
  std::vector<std::vector<std::vector<plainroot_toolkit_lua_model_value_v1>>>
      item_values;
  std::vector<std::vector<plainroot_toolkit_lua_model_item_v1>> items;
  std::vector<plainroot_toolkit_lua_model_collection_v1> collections;
};

bool copy_action_definitions(
    const plainroot_toolkit_lua_view_options_v1 *options,
    std::vector<plainroot_toolkit_lua_action_definition> *output,
    std::string *error) {
  output->clear();
  if (options == nullptr || options->action_definition_count == 0)
    return true;
  if (options->action_definitions == nullptr ||
      options->action_definition_count > kMaximumActionDefinitions) {
    *error = "action definitions are missing or exceed their limit";
    return false;
  }

  output->reserve(options->action_definition_count);
  size_t total_arguments = 0;
  for (uint32_t index = 0; index < options->action_definition_count; ++index) {
    const auto &source = options->action_definitions[index];
    constexpr size_t minimum_definition_size =
        offsetof(plainroot_toolkit_lua_action_definition_v1,
                 argument_count) + sizeof(source.argument_count);
    if (source.struct_size < minimum_definition_size ||
        source.action_id_utf8 == nullptr || source.action_id_length == 0 ||
        source.action_id_length > kMaximumActionBytes ||
        (source.argument_count != 0 && source.arguments == nullptr) ||
        source.argument_count > kMaximumActionArguments ||
        total_arguments > kMaximumActionDefinitions * kMaximumActionArguments -
                              source.argument_count) {
      *error = "action definition has invalid fields or exceeds its limit";
      return false;
    }
    const std::string_view action_id(source.action_id_utf8,
                                     source.action_id_length);
    if (!valid_utf8(action_id)) {
      *error = "action definition ID must be valid UTF-8";
      return false;
    }
    if (std::any_of(output->begin(), output->end(),
                    [action_id](const auto &candidate) {
                      return candidate.action_id == action_id;
                    })) {
      *error = "action definitions contain a duplicate ID";
      return false;
    }

    output->emplace_back();
    auto &definition = output->back();
    definition.action_id.assign(action_id);
    definition.arguments.reserve(source.argument_count);
    for (uint32_t argument_index = 0;
         argument_index < source.argument_count; ++argument_index) {
      const auto &source_argument = source.arguments[argument_index];
      constexpr size_t minimum_argument_size =
          offsetof(plainroot_toolkit_lua_action_argument_definition_v1,
                   value_type) + sizeof(source_argument.value_type);
      if (source_argument.struct_size < minimum_argument_size ||
          source_argument.name_utf8 == nullptr ||
          source_argument.name_length == 0 ||
          source_argument.name_length > kMaximumActionArgumentNameBytes ||
          !valid_action_value_type(source_argument.value_type)) {
        *error = "action argument definition has invalid fields";
        return false;
      }
      const std::string_view name(source_argument.name_utf8,
                                  source_argument.name_length);
      if (!valid_identifier(name) ||
          std::any_of(definition.arguments.begin(), definition.arguments.end(),
                      [name](const auto &candidate) {
                        return candidate.name == name;
                      })) {
        *error = "action argument definitions contain an invalid or duplicate name";
        return false;
      }
      definition.arguments.push_back(
          {std::string(name), source_argument.value_type});
    }
    total_arguments += source.argument_count;
  }
  return true;
}

const plainroot_toolkit_lua_action_definition *find_action_definition(
    const std::vector<plainroot_toolkit_lua_action_definition> &definitions,
    std::string_view action_id) {
  const auto found = std::find_if(
      definitions.begin(), definitions.end(),
      [action_id](const auto &candidate) {
        return candidate.action_id == action_id;
      });
  return found == definitions.end() ? nullptr : &*found;
}

bool copy_route_definitions(
    const plainroot_toolkit_lua_view_options_v1 *options,
    std::vector<plainroot_toolkit_lua_route_definition> *output,
    std::string *error) {
  output->clear();
  if (options == nullptr || options->route_definition_count == 0)
    return true;
  if (options->route_definitions == nullptr ||
      options->route_definition_count > kMaximumRouteDefinitions) {
    *error = "route definitions are missing or exceed their limit";
    return false;
  }

  output->reserve(options->route_definition_count);
  for (uint32_t index = 0; index < options->route_definition_count; ++index) {
    const auto &source = options->route_definitions[index];
    constexpr size_t minimum_definition_size =
        offsetof(plainroot_toolkit_lua_route_definition_v1,
                 route_id_length) + sizeof(source.route_id_length);
    if (source.struct_size < minimum_definition_size ||
        source.route_id_utf8 == nullptr || source.route_id_length == 0 ||
        source.route_id_length > kMaximumActionBytes) {
      *error = "route definition has invalid fields or exceeds its limit";
      return false;
    }
    const std::string_view route_id(source.route_id_utf8,
                                    source.route_id_length);
    if (!valid_identifier(route_id) || !valid_utf8(route_id) ||
        std::any_of(output->begin(), output->end(),
                    [route_id](const auto &candidate) {
                      return candidate.route_id == route_id;
                    })) {
      *error = "route definitions contain an invalid or duplicate ID";
      return false;
    }
    output->push_back({std::string(route_id)});
  }
  return true;
}

const plainroot_toolkit_lua_route_definition *find_route_definition(
    const std::vector<plainroot_toolkit_lua_route_definition> &definitions,
    std::string_view route_id) {
  const auto found = std::find_if(
      definitions.begin(), definitions.end(),
      [route_id](const auto &candidate) {
        return candidate.route_id == route_id;
      });
  return found == definitions.end() ? nullptr : &*found;
}

Value resolve_parameter(Value value, const ComponentParameters *parameters,
                        std::string_view path, std::string *error) {
  if (!object_has(value, "param")) return value;
  if (!object_keys_are(value, {"param"}, path, error)) return {};

  std::string name;
  if (!read_string(value.get("param"), &name,
                   std::string(path) + ".param",
                   kMaximumParameterNameBytes, error, false) ||
      !valid_identifier(name)) {
    if (error->empty())
      *error = std::string(path) + ".param must be a component parameter name";
    return {};
  }
  if (parameters == nullptr) {
    *error = std::string(path) + " refers to a parameter outside a component";
    return {};
  }
  const auto found = parameters->find(name);
  if (found == parameters->end()) {
    *error = std::string(path) + " refers to unknown parameter '" + name + "'";
    return {};
  }
  return found->second;
}

bool read_number(Value value, float *output, std::string_view path,
                 float minimum, float maximum, std::string *error) {
  double number = 0.0;
  if (!value.number(&number)) {
    int64_t integer = 0;
    if (!value.integer(&integer)) {
      *error = std::string(path) + " must be a number";
      return false;
    }
    number = static_cast<double>(integer);
  }
  if (!std::isfinite(number) || number < minimum || number > maximum) {
    *error = std::string(path) + " is outside its allowed range";
    return false;
  }
  *output = static_cast<float>(number);
  return true;
}

bool read_finite_number(Value value, double *output, std::string_view path,
                        std::string *error) {
  double number = 0.0;
  if (!value.number(&number)) {
    int64_t integer = 0;
    if (!value.integer(&integer)) {
      *error = std::string(path) + " must be a number";
      return false;
    }
    number = static_cast<double>(integer);
  }
  if (!std::isfinite(number)) {
    *error = std::string(path) + " must be finite";
    return false;
  }
  *output = number;
  return true;
}

bool resolve_text(Value value, const plainroot_toolkit_lua_view_options_v1 *options,
                  std::string *output, std::string_view path,
                  std::string *error) {
  if (value.type() == PLAINROOT_CONFIG_VALUE_STRING)
    return read_string(value, output, path, kMaximumTextBytes, error);

  if (!object_keys_are(value, {"message", "context"}, path, error))
    return false;
  if (!object_has(value, "message") || !object_has(value, "context")) {
    *error = std::string(path) + " requires message and context";
    return false;
  }
  std::string message;
  std::string context;
  if (!read_string(value.get("message"), &message,
                   std::string(path) + ".message", kMaximumTextBytes, error,
                   false) ||
      !read_string(value.get("context"), &context,
                   std::string(path) + ".context", kMaximumTextBytes, error))
    return false;

  if (options != nullptr && options->translate != nullptr) {
    uint32_t translated_length = 0;
    const char *translated = options->translate(
        options->user_data, message.data(),
        static_cast<uint32_t>(message.size()), context.data(),
        static_cast<uint32_t>(context.size()), &translated_length);
    if (translated != nullptr && translated_length != 0) {
      const std::string_view result(translated, translated_length);
      if (result.size() > kMaximumTextBytes || !valid_utf8(result)) {
        *error = std::string(path) + " translated to invalid UTF-8 text";
        return false;
      }
      output->assign(result);
      return true;
    }
  }
  *output = std::move(message);
  return true;
}

bool read_bundled_icon(Value value, uint32_t *icon, std::string_view path,
                     std::string *error) {
  *icon = 0;
  std::string name;
  if (!read_string(value, &name, path, 32, error, false)) return false;
  *icon = plainroot_ui_icon_from_name_v1(name.data(), static_cast<uint32_t>(name.size()));
  if (*icon == 0) {
    *error = std::string(path) + " names an unsupported icon";
    return false;
  }
  return true;
}

bool parse_navigation_manifest(
    Value value, const plainroot_toolkit_lua_view_options_v1 *options,
    const std::vector<plainroot_toolkit_lua_route_definition> &route_definitions,
    LuaNavigationManifest *output, std::string *error) {
  if (!object_keys_are(value,
                       {"application_title", "open_navigation",
                        "close_navigation", "start_destination",
                        "destinations", "actions"},
                       "navigation", error))
    return false;
  if (!object_has(value, "application_title") ||
      !object_has(value, "open_navigation") ||
      !object_has(value, "close_navigation") ||
      !object_has(value, "start_destination") ||
      !object_has(value, "destinations")) {
    *error = "navigation requires its app-bar labels and destinations";
    return false;
  }
  if (!resolve_text(value.get("application_title"), options,
                    &output->application_title,
                    "navigation.application_title", error) ||
      !resolve_text(value.get("open_navigation"), options,
                    &output->open_navigation,
                    "navigation.open_navigation", error) ||
      !resolve_text(value.get("close_navigation"), options,
                    &output->close_navigation,
                    "navigation.close_navigation", error) ||
      !read_string(value.get("start_destination"),
                   &output->start_destination,
                   "navigation.start_destination", kMaximumActionBytes, error,
                   false) ||
      !valid_identifier(output->start_destination)) {
    if (error->empty())
      *error = "navigation.start_destination must be a route ID";
    return false;
  }

  const Value destinations = value.get("destinations");
  if (destinations.type() != PLAINROOT_CONFIG_VALUE_ARRAY ||
      destinations.size() == 0 ||
      destinations.size() > kMaximumNavigationDestinations) {
    *error = "navigation.destinations is empty or exceeds its limit";
    return false;
  }
  output->destinations.reserve(destinations.size());
  std::unordered_set<uint32_t> destination_ids;
  std::unordered_set<std::string> route_ids;
  std::unordered_set<std::string> page_ids;
  bool has_start_destination = false;
  for (size_t index = 0; index < destinations.size(); ++index) {
    const std::string path =
        "navigation.destinations[" + std::to_string(index + 1) + "]";
    const Value source = destinations.at(index);
    if (!object_keys_are(source,
                         {"id", "route_id", "label", "icon", "page", "tabs"},
                         path, error))
      return false;
    if (!object_has(source, "id") || !object_has(source, "route_id") ||
        !object_has(source, "label") ||
        object_has(source, "page") == object_has(source, "tabs")) {
      *error = path + " requires id, route_id, label, and exactly one of page or tabs";
      return false;
    }

    int64_t id = 0;
    if (!source.get("id").integer(&id) || id <= 0 ||
        id > std::numeric_limits<uint32_t>::max()) {
      *error = path + ".id must be a nonzero 32-bit integer";
      return false;
    }
    LuaNavigationDestination destination;
    destination.destination_id = static_cast<uint32_t>(id);
    if (!read_string(source.get("route_id"), &destination.route_id,
                     path + ".route_id", kMaximumActionBytes, error, false) ||
        !valid_identifier(destination.route_id) ||
        !resolve_text(source.get("label"), options, &destination.label,
                      path + ".label", error) ||
        (object_has(source, "icon") &&
         !read_bundled_icon(source.get("icon"), &destination.icon,
                          path + ".icon", error))) {
      if (error->empty()) *error = path + ".route_id must be a route ID";
      return false;
    }
    if (!destination_ids.insert(destination.destination_id).second ||
        !route_ids.insert(destination.route_id).second) {
      *error = path + " duplicates a destination ID or route ID";
      return false;
    }
    if (std::none_of(route_definitions.begin(), route_definitions.end(),
                     [&destination](const auto &route) {
                       return route.route_id == destination.route_id;
                     })) {
      *error = path + ".route_id is not registered by the host";
      return false;
    }
    has_start_destination |=
        destination.route_id == output->start_destination;
    if (object_has(source, "page")) {
      if (!read_string(source.get("page"), &destination.page_id,
                       path + ".page", kMaximumActionBytes, error, false) ||
          !valid_identifier(destination.page_id) ||
          !page_ids.insert(destination.page_id).second) {
        if (error->empty()) *error = path + ".page must be a unique page ID";
        return false;
      }
    } else {
      const Value tabs = source.get("tabs");
      if (tabs.type() != PLAINROOT_CONFIG_VALUE_ARRAY || tabs.size() == 0 ||
          tabs.size() > kMaximumNavigationTabs) {
        *error = path + ".tabs is empty or exceeds its limit";
        return false;
      }
      destination.tabs.reserve(tabs.size());
      for (size_t tab_index = 0; tab_index < tabs.size(); ++tab_index) {
        const std::string tab_path =
            path + ".tabs[" + std::to_string(tab_index + 1) + "]";
        const Value tab_value = tabs.at(tab_index);
        if (!object_keys_are(tab_value, {"page", "label"}, tab_path, error))
          return false;
        LuaNavigationTab tab;
        if (!object_has(tab_value, "page") || !object_has(tab_value, "label") ||
            !read_string(tab_value.get("page"), &tab.page_id,
                         tab_path + ".page", kMaximumActionBytes, error, false) ||
            !valid_identifier(tab.page_id) ||
            !resolve_text(tab_value.get("label"), options, &tab.label,
                          tab_path + ".label", error) ||
            !page_ids.insert(tab.page_id).second) {
          if (error->empty())
            *error = tab_path + " requires a unique page ID and label";
          return false;
        }
        destination.tabs.push_back(std::move(tab));
      }
    }
    output->destinations.push_back(std::move(destination));
  }
  if (!has_start_destination) {
    *error = "navigation.start_destination does not name a destination";
    return false;
  }
  if (object_has(value, "actions")) {
    const Value actions = value.get("actions");
    if ((actions.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         actions.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        actions.size() > output->destinations.size() + 1) {
      *error = "navigation.actions must be an array within its limit";
      return false;
    }
    std::unordered_set<std::string> action_ids;
    std::unordered_set<std::string> action_scopes;
    for (size_t index = 0; index < actions.size(); ++index) {
      const std::string path =
          "navigation.actions[" + std::to_string(index + 1) + "]";
      const Value source = actions.at(index);
      if (!object_keys_are(source,
                           {"action", "label", "icon", "destination"},
                           path, error) ||
          !object_has(source, "action") || !object_has(source, "label") ||
          !object_has(source, "icon")) {
        if (error->empty()) *error = path + " requires action, label, and icon";
        return false;
      }
      LuaNavigationAction action;
      if (!read_string(source.get("action"), &action.action_id,
                       path + ".action", kMaximumActionBytes, error, false) ||
          !valid_identifier(action.action_id) ||
          !resolve_text(source.get("label"), options, &action.label,
                        path + ".label", error) ||
          !read_bundled_icon(source.get("icon"), &action.icon, path + ".icon",
                           error) ||
          action.icon == 0 || action.label.empty()) {
        if (error->empty())
          *error = path + " requires a valid action ID, label, and icon";
        return false;
      }
      if (object_has(source, "destination") &&
          (!read_string(source.get("destination"),
                        &action.destination_route, path + ".destination",
                        kMaximumActionBytes, error, false) ||
           !valid_identifier(action.destination_route) ||
           std::none_of(output->destinations.begin(),
                        output->destinations.end(), [&action](const auto &d) {
                          return d.route_id == action.destination_route;
                        }))) {
        if (error->empty())
          *error = path + ".destination does not name a destination route";
        return false;
      }
      const std::string scope = action.destination_route.empty()
                                    ? std::string("global")
                                    : action.destination_route;
      if (!action_ids.insert(action.action_id).second ||
          !action_scopes.insert(scope).second) {
        *error = path + " duplicates an action ID or app-bar slot";
        return false;
      }
      output->actions.push_back(std::move(action));
    }
  }
  return true;
}

const ModelCollection *find_model_collection(
    const std::vector<ModelCollection> &collections,
    std::string_view name) noexcept {
  const auto found = std::find_if(
      collections.begin(), collections.end(), [name](const auto &candidate) {
        return candidate.name == name;
      });
  return found == collections.end() ? nullptr : &*found;
}

bool resolve_text_or_model_field(
    Value value, const plainroot_toolkit_lua_view_options_v1 *options,
    const ComponentParameters *parameters, const ModelCollection *item_scope,
    std::string *output, std::string *model_field,
    std::string_view path, std::string *error) {
  value = resolve_parameter(value, parameters, path, error);
  if (!value.valid()) return false;
  if (object_has(value, "item")) {
    if (!object_keys_are(value, {"item"}, path, error)) return false;
    if (item_scope == nullptr) {
      *error = std::string(path) + " uses an item field outside a repeat template";
      return false;
    }
    std::string name;
    if (!read_string(value.get("item"), &name, std::string(path) + ".item",
                     kMaximumActionArgumentNameBytes, error, false) ||
        !valid_identifier(name)) {
      if (error->empty()) *error = std::string(path) + ".item must name a model field";
      return false;
    }
    const auto *field = find_model_field(item_scope, name);
    if (field == nullptr ||
        field->value_type != PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT) {
      *error = std::string(path) + " must refer to a declared text model field";
      return false;
    }
    *model_field = std::move(name);
    return true;
  }
  return resolve_text(value, options, output, path, error);
}

bool set_model_action_argument_type(ActionArgumentLiteral *argument,
                                   uint32_t value_type,
                                   std::string *error) {
  argument->value_type = action_type_for_model_type(value_type);
  switch (argument->value_type) {
    case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT:
      argument->value = std::string{};
      return true;
    case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL:
      argument->value = false;
      return true;
    case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64:
      argument->value = int64_t{};
      return true;
    case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64:
      argument->value = uint64_t{};
      return true;
    case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64:
      argument->value = double{};
      return true;
    default:
      *error = "model action argument uses an unsupported value type";
      return false;
  }
}

bool contains_model_item_reference(Value value) {
  if (value.type() == PLAINROOT_CONFIG_VALUE_OBJECT) {
    if (object_has(value, "item") || object_has(value, "key")) return true;
    for (size_t index = 0; index < value.size(); ++index)
      if (contains_model_item_reference(value.member_at(index))) return true;
  } else if (value.type() == PLAINROOT_CONFIG_VALUE_ARRAY) {
    for (size_t index = 0; index < value.size(); ++index)
      if (contains_model_item_reference(value.at(index))) return true;
  }
  return false;
}

bool read_bounded_integer(Value value, uint32_t *output,
                          std::string_view path, uint32_t minimum,
                          uint32_t maximum, std::string *error) {
  int64_t integer = 0;
  if (!value.integer(&integer) || integer < minimum || integer > maximum) {
    *error = std::string(path) + " must be an integer from " +
             std::to_string(minimum) + " through " +
             std::to_string(maximum);
    return false;
  }
  *output = static_cast<uint32_t>(integer);
  return true;
}

bool read_media(Value value, std::string_view path,
    const plainroot_toolkit_lua_view_options_v1* options, Node& node, std::string* error) {
  auto& media = node.media;
  const auto prefix = std::string(path) + ".";
  if (object_has(value, "decorative") && !value.get("decorative").boolean(&media.decorative)) {
    *error = prefix + "decorative must be a boolean";
    return false;
  }
  if (media.decorative) {
    if (object_has(value, "accessible_name")) {
      *error = prefix + "accessible_name must be omitted for decorative media";
      return false;
    }
  } else {
    if (!resolve_text(value.get("accessible_name"), options, &node.accessible_name,
                      prefix + "accessible_name", error)) return false;
    if (node.accessible_name.empty()) {
      *error = prefix + "accessible_name must not be empty";
      return false;
    }
  }
  if (node.type == NodeType::image) {
    if (!read_string(value.get("resource"), &media.resource, prefix + "resource",
                     kMaximumBindingBytes, error, false) ||
        !read_bounded_integer(value.get("width"), &media.width, prefix + "width", 1, 4096, error) ||
        !read_bounded_integer(value.get("height"), &media.height, prefix + "height", 1, 4096, error))
      return false;
    if (!valid_identifier(media.resource)) {
      *error = prefix + "resource must be a host resource identifier";
      return false;
    }
    if (object_has(value, "fit")) {
      std::string fit;
      if (!read_string(value.get("fit"), &fit, prefix + "fit", 16, error, false)) return false;
      if (fit == "cover") media.fit = PLAINROOT_UI_IMAGE_FIT_COVER;
      else if (fit == "stretch") media.fit = PLAINROOT_UI_IMAGE_FIT_STRETCH;
      else if (fit != "contain") {
        *error = prefix + "fit must be contain, cover, or stretch";
        return false;
      }
    }
    return true;
  }
  if (object_has(value, "size") &&
      !read_bounded_integer(value.get("size"), &media.size, prefix + "size", 1, 4096, error))
    return false;
  if (object_has(value, "color")) {
    std::string color;
    if (!read_string(value.get("color"), &color, prefix + "color", 16, error, false)) return false;
    if (color == "primary") media.color = PLAINROOT_UI_COLOR_PRIMARY_V3;
    else if (color == "secondary") media.color = PLAINROOT_UI_COLOR_SECONDARY_V3;
    else if (color == "error") media.color = PLAINROOT_UI_COLOR_ERROR_V3;
    else if (color != "on_surface") {
      *error = prefix + "color must be on_surface, primary, secondary, or error";
      return false;
    }
  }
  return true;
}

bool read_link_action(Value value, std::string& action, std::string_view path,
                      std::string* error) {
  if (!read_string(value, &action, path, kMaximumActionBytes, error, false))
    return false;
  if (std::ranges::all_of(action, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '_' || c == '-';
      }))
    return true;
  *error = std::string(path) + " must name a host action";
  return false;
}

bool read_rich_text_spans(Value value, std::string_view path,
                          const plainroot_toolkit_lua_view_options_v1* options,
                          std::vector<RichTextSpan>& spans, std::string* error) {
  constexpr std::array styles{
      std::pair<std::string_view, uint32_t>{"plain", 0},
      std::pair<std::string_view, uint32_t>{"bold", PLAINROOT_UI_RICH_TEXT_BOLD},
      std::pair<std::string_view, uint32_t>{"italic", PLAINROOT_UI_RICH_TEXT_ITALIC},
      std::pair<std::string_view, uint32_t>{"bold_italic", PLAINROOT_UI_RICH_TEXT_BOLD | PLAINROOT_UI_RICH_TEXT_ITALIC},
      std::pair<std::string_view, uint32_t>{"underline", PLAINROOT_UI_RICH_TEXT_UNDERLINE},
      std::pair<std::string_view, uint32_t>{"strikethrough", PLAINROOT_UI_RICH_TEXT_STRIKETHROUGH},
      std::pair<std::string_view, uint32_t>{"code", PLAINROOT_UI_RICH_TEXT_CODE},
  };
  if (value.type() != PLAINROOT_CONFIG_VALUE_ARRAY || value.size() == 0 || value.size() > 32) {
    *error = std::string(path) + " must contain 1 through 32 rich text spans";
    return false;
  }
  std::unordered_set<std::string> ids;
  size_t text_bytes = 0;
  for (size_t index = 0; index < value.size(); ++index) {
    const auto entry = value.at(index);
    const auto entry_path = std::string(path) + "[" + std::to_string(index + 1) + "]";
    RichTextSpan span;
    if (!object_keys_are(entry, {"id", "text", "style", "action"}, entry_path, error) ||
        !read_string(entry.get("id"), &span.id, entry_path + ".id", kMaximumBindingBytes, error, false) ||
        !resolve_text(entry.get("text"), options, &span.text, entry_path + ".text", error))
      return false;
    if (!valid_identifier(span.id) || !ids.insert(span.id).second) {
      *error = entry_path + ".id must be a unique span identifier";
      return false;
    }
    text_bytes += span.text.size();
    if (span.text.empty() || text_bytes > kMaximumTextBytes) {
      *error = entry_path + ".text must be nonempty within the combined text limit";
      return false;
    }
    if (object_has(entry, "style")) {
      std::string style;
      if (!read_string(entry.get("style"), &style, entry_path + ".style", 16, error, false))
        return false;
      const auto found = std::ranges::find_if(styles, [&](const auto& option) {
        return option.first == style;
      });
      if (found == styles.end()) {
        *error = entry_path + ".style is unsupported";
        return false;
      }
      span.decoration = found->second;
    }
    if (object_has(entry, "action") &&
        !read_link_action(entry.get("action"), span.action, entry_path + ".action", error))
      return false;
    spans.push_back(std::move(span));
  }
  return true;
}

bool read_picker_decimal(std::string_view text, unsigned& output) {
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, output);
  return result.ec == std::errc{} && result.ptr == end;
}

bool parse_picker_date(std::string_view text, plainroot_core_civil_date_v1& output) {
  unsigned year = 0, month = 0, day = 0;
  if (text.size() != 10 || text[4] != '-' || text[7] != '-' ||
      !read_picker_decimal(text.substr(0, 4), year) ||
      !read_picker_decimal(text.substr(5, 2), month) ||
      !read_picker_decimal(text.substr(8, 2), day) ||
      year == 0 ||
      !std::chrono::year_month_day(std::chrono::year(static_cast<int>(year)),
          std::chrono::month(month), std::chrono::day(day)).ok())
    return false;
  output = {sizeof(output), static_cast<int32_t>(year), month, day};
  return true;
}

bool parse_picker_time(std::string_view text, plainroot_core_time_of_day_v1& output) {
  unsigned hour = 0, minute = 0;
  if (text.size() != 5 || text[2] != ':' ||
      !read_picker_decimal(text.substr(0, 2), hour) ||
      !read_picker_decimal(text.substr(3, 2), minute) ||
      hour >= 24 || minute >= 60)
    return false;
  output = {sizeof(output), hour, minute, 0, 0};
  return true;
}

template<class Picker, class Parse>
bool read_picker_range(Value value, const std::string& prefix,
                       const char* format, Parse parse, Picker& picker,
                       std::string* error) {
  std::string initial;
  std::string minimum;
  std::string maximum;
  const auto read_value = [&](const char* key, auto& output, std::string& text) {
    if (!read_string(value.get(key), &text, prefix + key, 10, error, false))
      return false;
    if (parse(text, output)) return true;
    *error = prefix + key + " must be a valid " + format;
    return false;
  };
  if (!read_value("value", picker.value, initial) ||
      (object_has(value, "minimum") && !read_value("minimum", picker.minimum, minimum)) ||
      (object_has(value, "maximum") && !read_value("maximum", picker.maximum, maximum)))
    return false;
  if ((!minimum.empty() && initial < minimum) || (!maximum.empty() && initial > maximum)) {
    *error = prefix + "value must be within its inclusive minimum and maximum";
    return false;
  }
  return true;
}

bool parse_date_time_picker(Value value, std::string_view path,
                          const plainroot_toolkit_lua_view_options_v1* options,
                          Node& node, std::string* error) {
  const auto prefix = std::string(path) + '.';
  const auto read_label = [&](const char* key, std::string& text) {
    if (!resolve_text(value.get(key), options, &text, prefix + key, error)) return false;
    if (!text.empty()) return true;
    *error = prefix + key + " must not be empty";
    return false;
  };
  if (!read_label("accessible_name", node.accessible_name) ||
      !read_string(value.get("binding"), &node.binding, prefix + "binding",
                   kMaximumBindingBytes, error, false))
    return false;
  if (!valid_identifier(node.binding)) {
    *error = prefix + "binding must be a valid identifier";
    return false;
  }
  if (node.type == NodeType::date_picker) {
    auto& picker = node.picker.emplace<DatePicker>();
    if (!read_picker_range(value, prefix, "YYYY-MM-DD civil date",
                           parse_picker_date, picker, error))
      return false;
    if (object_has(value, "today")) {
      std::string text;
      if (!read_string(value.get("today"), &text, prefix + "today", 10, error, false))
        return false;
      if (!parse_picker_date(text, picker.today)) {
        *error = prefix + "today must be a valid YYYY-MM-DD civil date";
        return false;
      }
    }
    if (object_has(value, "calendar")) {
      std::string calendar;
      if (!read_string(value.get("calendar"), &calendar, prefix + "calendar", 16, error, false))
        return false;
      if (calendar == "hebrew") picker.calendar = PLAINROOT_UI_CALENDAR_HEBREW;
      else if (calendar == "islamic_civil") picker.calendar = PLAINROOT_UI_CALENDAR_ISLAMIC_CIVIL;
      else if (calendar != "gregorian") {
        *error = prefix + "calendar must be gregorian, islamic_civil, or hebrew";
        return false;
      }
    }
    return !object_has(value, "first_weekday") ||
           read_bounded_integer(value.get("first_weekday"), &picker.first_weekday,
                                prefix + "first_weekday", 0, 6, error);
  }

  auto& picker = node.picker.emplace<TimePicker>();
  if (!read_picker_range(value, prefix, "HH:MM wall-clock time",
                         parse_picker_time, picker, error) ||
      !read_label("dial_label", picker.dial_label) ||
      !read_label("input_label", picker.input_label))
    return false;
  if (object_has(value, "hour_cycle")) {
    int64_t cycle = 0;
    if (!value.get("hour_cycle").integer(&cycle) || (cycle != 12 && cycle != 24)) {
      *error = prefix + "hour_cycle must be 12 or 24";
      return false;
    }
    picker.use_24_hour_time = cycle == 24;
  }
  if (object_has(value, "mode")) {
    std::string mode;
    if (!read_string(value.get("mode"), &mode, prefix + "mode", 8, error, false))
      return false;
    if (mode == "input") picker.mode = PLAINROOT_UI_TIME_PICKER_INPUT;
    else if (mode != "dial") {
      *error = prefix + "mode must be dial or input";
      return false;
    }
  }
  return ((picker.use_24_hour_time && !object_has(value, "am_label")) ||
          read_label("am_label", picker.am_label)) &&
         ((picker.use_24_hour_time && !object_has(value, "pm_label")) ||
          read_label("pm_label", picker.pm_label));
}

bool parse_text_rule(Value value,
                     const plainroot_toolkit_lua_view_options_v1 *options,
                     std::string_view path, TextRule *output,
                     std::string *error) {
  if (!object_keys_are(value,
                       {"type", "message", "minimum", "maximum", "pattern"},
                       path, error))
    return false;
  if (!object_has(value, "type") || !object_has(value, "message")) {
    *error = std::string(path) + " requires type and message";
    return false;
  }

  std::string type;
  if (!read_string(value.get("type"), &type,
                   std::string(path) + ".type", 32, error, false) ||
      !resolve_text(value.get("message"), options, &output->message,
                    std::string(path) + ".message", error))
    return false;
  if (output->message.empty()) {
    *error = std::string(path) + ".message must not be empty";
    return false;
  }

  if (type == "required") {
    output->type = TextRuleType::required;
    if (object_has(value, "minimum") || object_has(value, "maximum") ||
        object_has(value, "pattern")) {
      *error = std::string(path) + " required rule has unexpected parameters";
      return false;
    }
    return true;
  }
  if (type == "nonblank") {
    output->type = TextRuleType::nonblank;
    if (object_has(value, "minimum") || object_has(value, "maximum") ||
        object_has(value, "pattern")) {
      *error = std::string(path) + " nonblank rule has unexpected parameters";
      return false;
    }
    return true;
  }
  if (type == "email") {
    output->type = TextRuleType::email;
    if (object_has(value, "minimum") || object_has(value, "maximum") ||
        object_has(value, "pattern")) {
      *error = std::string(path) + " email rule has unexpected parameters";
      return false;
    }
    return true;
  }
  if (type == "length") {
    output->type = TextRuleType::length;
    if (!object_has(value, "minimum") || !object_has(value, "maximum") ||
        object_has(value, "pattern") ||
        !read_bounded_integer(value.get("minimum"), &output->minimum,
                              std::string(path) + ".minimum", 0,
                              kMaximumRuleLength, error) ||
        !read_bounded_integer(value.get("maximum"), &output->maximum,
                              std::string(path) + ".maximum", 0,
                              kMaximumRuleLength, error)) {
      if (error->empty())
        *error = std::string(path) +
                 " length rule requires minimum and maximum only";
      return false;
    }
    if (output->minimum > output->maximum) {
      *error = std::string(path) +
               " length rule minimum cannot exceed maximum";
      return false;
    }
    return true;
  }
  if (type == "max_bytes") {
    output->type = TextRuleType::maximum_bytes;
    if (!object_has(value, "maximum") || object_has(value, "minimum") ||
        object_has(value, "pattern") ||
        !read_bounded_integer(value.get("maximum"), &output->maximum,
                              std::string(path) + ".maximum", 0,
                              kMaximumTextBytes, error)) {
      if (error->empty())
        *error = std::string(path) + " max_bytes rule requires maximum only";
      return false;
    }
    return true;
  }
  if (type == "pattern") {
    output->type = TextRuleType::pattern;
    if (!object_has(value, "pattern") || object_has(value, "minimum") ||
        object_has(value, "maximum")) {
      *error = std::string(path) + " pattern rule requires pattern only";
      return false;
    }
    std::string pattern_text;
    if (!read_string(value.get("pattern"), &pattern_text,
                     std::string(path) + ".pattern",
                     kMaximumRulePatternBytes, error, false))
      return false;
    plainroot::validation::PatternOptions pattern_options;
    pattern_options.maximum_pattern_bytes = kMaximumRulePatternBytes;
    const auto result = plainroot::validation::CompiledPattern::compile(
        pattern_text, output->pattern, pattern_options);
    if (result != PLAINROOT_VALIDATION_OK) {
      const char *status = plainroot_validation_result_name_v1(result);
      *error = std::string(path) + " pattern failed to compile";
      if (status != nullptr) *error += ": " + std::string(status);
      return false;
    }
    return true;
  }

  *error = std::string(path) + " has unsupported rule type '" + type + "'";
  return false;
}

bool valid_component_parameter_default(Value value, std::string_view path,
                                       std::string *error) {
  if (value.type() == PLAINROOT_CONFIG_VALUE_STRING) {
    std::string ignored;
    return read_string(value, &ignored, path, kMaximumTextBytes, error);
  }
  bool boolean_value = false;
  if (value.boolean(&boolean_value)) return true;
  double number_value = 0.0;
  if (value.number(&number_value)) {
    if (std::isfinite(number_value)) return true;
    *error = std::string(path) + " must be finite";
    return false;
  }
  int64_t integer_value = 0;
  if (value.integer(&integer_value)) return true;
  if (value.type() == PLAINROOT_CONFIG_VALUE_OBJECT) {
    std::string ignored;
    return resolve_text(value, nullptr, &ignored, path, error);
  }
  *error = std::string(path) +
           " must be a string, number, boolean, or localized text record";
  return false;
}

bool parse_component_definitions(Value value, ComponentDefinitions *output,
                                 std::string *error) {
  if (value.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
      value.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
    *error = "document.components must be an object";
    return false;
  }
  if (value.size() > kMaximumComponentDefinitions) {
    *error = "document.components exceeds the component limit";
    return false;
  }

  for (size_t index = 0; index < value.size(); ++index) {
    const std::string_view name = value.key_at(index);
    const std::string path = "document.components." + std::string(name);
    if (name.size() > kMaximumComponentNameBytes ||
        !valid_identifier(name)) {
      *error = path + " must use a short ASCII identifier";
      return false;
    }
    const Value definition_value = value.member_at(index);
    if (!object_keys_are(definition_value, {"parameters", "root"}, path,
                         error) ||
        !object_has(definition_value, "parameters") ||
        !object_has(definition_value, "root")) {
      if (error->empty()) *error = path + " requires parameters and root";
      return false;
    }

    const Value parameter_values = definition_value.get("parameters");
    if (parameter_values.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
        parameter_values.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
      *error = path + ".parameters must be an object of default values";
      return false;
    }
    if (parameter_values.size() > kMaximumComponentParameters) {
      *error = path + ".parameters exceeds the parameter limit";
      return false;
    }

    ComponentDefinition definition;
    definition.root = definition_value.get("root");
    for (size_t parameter_index = 0;
         parameter_index < parameter_values.size(); ++parameter_index) {
      const std::string_view parameter_name =
          parameter_values.key_at(parameter_index);
      const std::string parameter_path =
          path + ".parameters." + std::string(parameter_name);
      if (parameter_name.size() > kMaximumParameterNameBytes ||
          !valid_identifier(parameter_name)) {
        *error = parameter_path + " must use a short ASCII identifier";
        return false;
      }
      const Value default_value = parameter_values.member_at(parameter_index);
      if (!valid_component_parameter_default(default_value, parameter_path,
                                             error))
        return false;
      definition.parameters.emplace(std::string(parameter_name), default_value);
    }
    output->emplace(std::string(name), std::move(definition));
  }
  return true;
}

bool parse_typography(std::string_view name, uint32_t *typography) {
  constexpr std::array values{
      std::pair{"body", PLAINROOT_UI_LABEL_BODY},
      std::pair{"display_large", PLAINROOT_UI_LABEL_DISPLAY_LARGE},
      std::pair{"display_medium", PLAINROOT_UI_LABEL_DISPLAY_MEDIUM},
      std::pair{"display_small", PLAINROOT_UI_LABEL_DISPLAY_SMALL},
      std::pair{"headline_large", PLAINROOT_UI_LABEL_HEADLINE_LARGE},
      std::pair{"headline_medium", PLAINROOT_UI_LABEL_HEADLINE_MEDIUM},
      std::pair{"headline_small", PLAINROOT_UI_LABEL_HEADLINE_SMALL},
      std::pair{"title_large", PLAINROOT_UI_LABEL_TITLE_LARGE},
      std::pair{"title_medium", PLAINROOT_UI_LABEL_TITLE_MEDIUM},
      std::pair{"title_small", PLAINROOT_UI_LABEL_TITLE_SMALL},
      std::pair{"body_medium", PLAINROOT_UI_LABEL_BODY_MEDIUM},
      std::pair{"body_small", PLAINROOT_UI_LABEL_BODY_SMALL},
      std::pair{"label_large", PLAINROOT_UI_LABEL_LABEL_LARGE},
      std::pair{"label_medium", PLAINROOT_UI_LABEL_LABEL_MEDIUM},
      std::pair{"label_small", PLAINROOT_UI_LABEL_LABEL_SMALL},
  };
  for (const auto &[candidate, value] : values) {
    if (name == candidate) {
      *typography = value;
      return true;
    }
  }
  return false;
}

bool parse_button_style(std::string_view name, uint32_t *style) {
  constexpr std::array values{
      std::pair{"filled", PLAINROOT_UI_BUTTON_STYLE_FILLED},
      std::pair{"text", PLAINROOT_UI_BUTTON_STYLE_TEXT},
      std::pair{"outlined", PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
      std::pair{"elevated", PLAINROOT_UI_BUTTON_STYLE_ELEVATED},
      std::pair{"tonal", PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
  };
  for (const auto &[candidate, value] : values) {
    if (name == candidate) {
      *style = value;
      return true;
    }
  }
  return false;
}

struct ChromeParse {
  const plainroot_toolkit_lua_view_options_v1* options;
  uint32_t maximum_depth;
  uint32_t maximum_nodes;
  uint32_t& node_count;
  std::string* error;

  bool charge(uint32_t depth, const std::string& path) const {
    if (depth > maximum_depth || ++node_count > maximum_nodes) {
      *error = path + " exceeds a widget limit";
      return false;
    }
    return true;
  }
};

bool read_enabled(Value value, bool& enabled, const std::string& path, std::string* error) {
  if (!object_has(value, "enabled") || value.get("enabled").boolean(&enabled)) return true;
  *error = path + ".enabled must be Boolean";
  return false;
}

bool read_menu(Value value, const std::string& path, const ChromeParse& parse, uint32_t depth,
               uint32_t levels, std::vector<MenuEntry>& entries) {
  if (levels == 0 || (value.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
      value.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) || value.size() > 32) {
    *parse.error = path + " requires a menu list within the depth and entry limits";
    return false;
  }
  if (!parse.charge(depth, path)) return false;
  entries.reserve(value.size());
  for (size_t index = 0; index < value.size(); ++index) {
    const auto source = value.at(index);
    const auto item_path = path + "[" + std::to_string(index + 1) + "]";
    if (!parse.charge(depth + 1, item_path)) return false;
    MenuEntry entry;
    const auto type = source.get("type").string();
    if (type == "separator") {
      if (!object_keys_are(source, {"type"}, item_path, parse.error)) return false;
      entry.type = MenuEntryType::separator;
    } else if (type == "item" || type == "submenu") {
      const bool submenu = type == "submenu";
      if (!(submenu ? object_keys_are(source, {"type", "label", "items", "enabled"}, item_path, parse.error)
                    : object_keys_are(source, {"type", "label", "action", "enabled"}, item_path, parse.error)) ||
          !resolve_text(source.get("label"), parse.options, &entry.label, item_path + ".label", parse.error) ||
          !read_enabled(source, entry.enabled, item_path, parse.error)) return false;
      if (entry.label.empty()) {
        *parse.error = item_path + ".label must not be empty";
        return false;
      }
      if (submenu) {
        entry.type = MenuEntryType::submenu;
        if (!read_menu(source.get("items"), item_path + ".items", parse, depth + 2, levels - 1, entry.children))
          return false;
      } else if (!read_string(source.get("action"), &entry.action, item_path + ".action",
                             kMaximumActionBytes, parse.error, false)) return false;
    } else {
      *parse.error = item_path + " requires item, separator, or submenu";
      return false;
    }
    entries.push_back(std::move(entry));
  }
  return true;
}

bool read_bar_action(Value value, const std::string& path, const ChromeParse& parse, uint32_t depth,
                     std::unordered_set<uint32_t>& ids, BarAction& action) {
  int64_t id = 0;
  if (!parse.charge(depth, path) ||
      !object_keys_are(value, {"id", "label", "icon", "action", "menu", "enabled"}, path, parse.error) ||
      !resolve_text(value.get("label"), parse.options, &action.label, path + ".label", parse.error) ||
      !read_bundled_icon(value.get("icon"), &action.icon, path + ".icon", parse.error) ||
      !read_enabled(value, action.enabled, path, parse.error)) return false;
  if (!value.get("id").integer(&id) || id <= 0 || id > UINT32_MAX ||
      !ids.insert(static_cast<uint32_t>(id)).second || action.label.empty() ||
      object_has(value, "action") == object_has(value, "menu")) {
    *parse.error = path + " requires a unique positive ID, label, and one action or menu";
    return false;
  }
  action.id = static_cast<uint32_t>(id);
  if (object_has(value, "menu"))
    return read_menu(value.get("menu"), path + ".menu", parse, depth + 1, 3, action.menu.emplace());
  return read_string(value.get("action"), &action.action, path + ".action", kMaximumActionBytes, parse.error, false);
}

bool read_app_bar(Value value, const std::string& path, const ChromeParse& parse, uint32_t depth, AppBar& bar) {
  std::unordered_set<uint32_t> ids;
  if (object_has(value, "leading") &&
      !read_bar_action(value.get("leading"), path + ".leading", parse, depth, ids, bar.leading.emplace())) return false;
  if (!object_has(value, "actions")) return true;
  const auto actions = value.get("actions");
  if ((actions.type() != PLAINROOT_CONFIG_VALUE_ARRAY && actions.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
      actions.size() > 2) {
    *parse.error = path + ".actions must contain up to two trailing actions";
    return false;
  }
  bar.trailing.reserve(actions.size());
  for (size_t index = 0; index < actions.size(); ++index)
    if (!read_bar_action(actions.at(index), path + ".actions[" + std::to_string(index + 1) + "]",
                         parse, depth, ids, bar.trailing.emplace_back())) return false;
  return true;
}

bool parse_node(Value value, std::string_view path, uint32_t depth,
                uint32_t maximum_depth, uint32_t maximum_nodes,
                uint32_t *node_count,
                const plainroot_toolkit_lua_view_options_v1 *options,
                const ComponentDefinitions &components,
                const std::vector<ModelCollection> &model_collections,
                const ModelCollection *item_scope,
                const ComponentParameters *parameters,
                std::vector<std::string> *component_stack,
                Node *output, std::string *error) {
  if (depth > maximum_depth) {
    *error = std::string(path) + " exceeds the maximum widget depth";
    return false;
  }
  if (value.type() != PLAINROOT_CONFIG_VALUE_OBJECT) {
    *error = std::string(path) + " must be an object";
    return false;
  }
  if (!object_has(value, "type")) {
    *error = std::string(path) + ".type is required";
    return false;
  }

  std::string type;
  if (!read_string(value.get("type"), &type, std::string(path) + ".type",
                   32, error, false))
    return false;
  const auto field = [&](std::string_view key) {
    return resolve_parameter(value.get(key), parameters,
                             std::string(path) + "." + std::string(key),
                             error);
  };
  if (type == "component") {
    if (!object_keys_are(value, {"type", "name", "parameters"}, path,
                         error) ||
        !object_has(value, "name")) {
      if (error->empty()) *error = std::string(path) + " requires a name";
      return false;
    }
    std::string name;
    if (!read_string(field("name"), &name,
                     std::string(path) + ".name",
                     kMaximumComponentNameBytes, error, false) ||
        !valid_identifier(name)) {
      if (error->empty())
        *error = std::string(path) + ".name must be a component identifier";
      return false;
    }
    const auto definition = components.find(name);
    if (definition == components.end()) {
      *error = std::string(path) + " refers to unknown component '" + name +
               "'";
      return false;
    }

    Value supplied_parameters;
    if (object_has(value, "parameters")) {
      supplied_parameters = value.get("parameters");
      if (supplied_parameters.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
          supplied_parameters.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
        *error = std::string(path) + ".parameters must be an object";
        return false;
      }
    }
    for (size_t index = 0; index < supplied_parameters.size(); ++index) {
      const std::string_view parameter_name =
          supplied_parameters.key_at(index);
      if (definition->second.parameters.find(std::string(parameter_name)) ==
          definition->second.parameters.end()) {
        *error = std::string(path) + ".parameters has unknown parameter '" +
                 std::string(parameter_name) + "'";
        return false;
      }
    }

    ComponentParameters resolved_parameters;
    resolved_parameters.reserve(definition->second.parameters.size());
    for (const auto &[parameter_name, default_value] :
         definition->second.parameters) {
      const Value supplied =
          object_has(supplied_parameters, parameter_name)
              ? supplied_parameters.get(parameter_name) : default_value;
      const std::string parameter_path =
          std::string(path) + ".parameters." + parameter_name;
      const Value resolved =
          resolve_parameter(supplied, parameters, parameter_path, error);
      if (!resolved.valid()) return false;
      resolved_parameters.emplace(parameter_name, resolved);
    }

    if (std::find(component_stack->begin(), component_stack->end(), name) !=
        component_stack->end()) {
      *error = std::string(path) + " creates recursive component '" + name +
               "'";
      return false;
    }
    component_stack->push_back(name);
    const std::string expanded_path = std::string(path) + "." + name + ".root";
    const bool parsed = parse_node(
        definition->second.root, expanded_path, depth + 1, maximum_depth,
        maximum_nodes, node_count, options, components, model_collections,
        item_scope, &resolved_parameters, component_stack, output, error);
    component_stack->pop_back();
    return parsed;
  }
  if (++*node_count > maximum_nodes) {
    *error = std::string(path) + " exceeds the maximum widget count";
    return false;
  }
  if (type == "column") output->type = NodeType::column;
  else if (type == "row") output->type = NodeType::row;
  else if (type == "slot") output->type = NodeType::host_slot;
  else if (type == "adaptive_grid") output->type = NodeType::adaptive_grid;
  else if (type == "grid") output->type = NodeType::grid;
  else if (type == "wrap") output->type = NodeType::wrap;
  else if (type == "adaptive_box") output->type = NodeType::adaptive_box;
  else if (type == "alignment") output->type = NodeType::alignment;
  else if (type == "centered_row") output->type = NodeType::centered_row;
  else if (type == "overlay") output->type = NodeType::overlay;
  else if (type == "toolbar") output->type = NodeType::toolbar;
  else if (type == "split_pane") output->type = NodeType::split_pane;
  else if (type == "tabs") output->type = NodeType::tabs;
  else if (type == "tab") output->type = NodeType::tab_page;
  else if (type == "view_switcher") output->type = NodeType::view_switcher;
  else if (type == "disclosure") output->type = NodeType::disclosure;
  else if (type == "responsive_view") output->type = NodeType::responsive_view;
  else if (type == "scroll") output->type = NodeType::vertical_scroll;
  else if (type == "horizontal_scroll") output->type = NodeType::horizontal_scroll;
  else if (type == "scroll_area") output->type = NodeType::scroll_area;
  else if (type == "padding") output->type = NodeType::padding;
  else if (type == "card") output->type = NodeType::card;
  else if (type == "callout") output->type = NodeType::callout;
  else if (type == "divider") output->type = NodeType::divider;
  else if (type == "label") output->type = NodeType::label;
  else if (type == "paragraph") output->type = NodeType::paragraph;
  else if (type == "link") output->type = NodeType::link;
  else if (type == "rich_text") output->type = NodeType::rich_text;
  else if (type == "image") output->type = NodeType::image;
  else if (type == "icon") output->type = NodeType::icon;
  else if (type == "code_block") output->type = NodeType::code_block;
  else if (type == "progress_indicator") output->type = NodeType::progress_indicator;
  else if (type == "icon_button") output->type = NodeType::icon_button;
  else if (type == "toggle_icon_button") output->type = NodeType::toggle_icon_button;
  else if (type == "assist_chip") output->type = NodeType::assist_chip;
  else if (type == "filter_chip") output->type = NodeType::filter_chip;
  else if (type == "suggestion_chip") output->type = NodeType::suggestion_chip;
  else if (type == "input_chip") output->type = NodeType::input_chip;
  else if (type == "fab") output->type = NodeType::fab;
  else if (type == "extended_fab") output->type = NodeType::extended_fab;
  else if (type == "split_button") output->type = NodeType::split_button;
  else if (type == "form_field") output->type = NodeType::form_field;
  else if (type == "pagination") output->type = NodeType::pagination;
  else if (type == "carousel") output->type = NodeType::carousel;
  else if (type == "date_picker") output->type = NodeType::date_picker;
  else if (type == "time_picker") output->type = NodeType::time_picker;
  else if (type == "text_field") output->type = NodeType::text_field;
  else if (type == "search_field") output->type = NodeType::search_field;
  else if (type == "password_field") output->type = NodeType::password_field;
  else if (type == "text_area") output->type = NodeType::text_area;
  else if (type == "switch") output->type = NodeType::switch_control;
  else if (type == "checkbox") output->type = NodeType::checkbox;
  else if (type == "slider") output->type = NodeType::slider_control;
  else if (type == "number_stepper") output->type = NodeType::number_stepper;
  else if (type == "dropdown") output->type = NodeType::dropdown;
  else if (type == "radio_group") output->type = NodeType::radio_group;
  else if (type == "list_box") output->type = NodeType::list_box;
  else if (type == "list") output->type = NodeType::list;
  else if (type == "list_item") output->type = NodeType::list_item;
  else if (type == "button_group") output->type = NodeType::button_group;
  else if (type == "button") output->type = NodeType::button;
  else if (type == "row_selection") output->type = NodeType::row_selection;
  else if (type == "navigation_drawer") output->type = NodeType::navigation_drawer;
  else if (type == "menu_button") output->type = NodeType::menu_button;
  else if (type == "app_bar") output->type = NodeType::app_bar;
  else if (type == "table") output->type = NodeType::table;
  else if (type == "repeat") output->type = NodeType::repeat;
  else {
    *error = std::string(path) + ".type has unsupported value '" + type + "'";
    return false;
  }
  if (output->type == NodeType::host_slot) {
    if (item_scope != nullptr) {
      *error = std::string(path) + " cannot place host slots in repeat templates";
      return false;
    }
    if (!object_keys_are(value, {"type", "id", "flex", "classes"}, path,
                         error) ||
        !object_has(value, "id") ||
        !read_string(field("id"), &output->slot_id,
                     std::string(path) + ".id", kMaximumBindingBytes, error,
                     false) ||
        !valid_identifier(output->slot_id)) {
      if (error->empty())
        *error = std::string(path) + ".id must be a valid host slot identifier";
      return false;
    }
  }
  if ((output->type == NodeType::view_switcher || is_paged_widget(output->type)) && item_scope != nullptr) {
    *error = std::string(path) + " cannot place a named page control in a repeat template";
    return false;
  }
  if (output->type == NodeType::repeat)
    output->repeat_id.assign(path);
  const auto item_field = [&](std::string_view property, std::string &name)
      -> const plainroot::toolkit::model::ModelField * {
    auto reference = field(property);
    const auto where = std::string(path) + "." + std::string(property);
    if (!item_scope || !object_keys_are(reference, {"item"}, where, error) ||
        !read_string(reference.get("item"), &name, where + ".item", kMaximumActionArgumentNameBytes, error, false)) {
      if (error->empty()) *error = where + " requires an item field in a repeat";
      return nullptr;
    }
    auto *definition = find_model_field(item_scope, name);
    if (!definition) *error = where + " names an unknown item field";
    return definition;
  };
  if (item_scope && (is_text_input(output->type) || is_boolean_control(output->type) ||
      output->type == NodeType::slider_control || output->type == NodeType::number_stepper ||
      is_selection_control(output->type))) {
    if (output->type == NodeType::password_field || object_has(value, "state_key") ||
        object_has(value, "value") || object_has(value, "checked")) {
      *error = std::string(path) + " row controls read their initial value from a non-password item field";
      return false;
    }
    auto &binding = output->row_field.emplace();
    const auto *definition = item_field("binding", binding.name);
    if (!definition) return false;
    binding.type = definition->value_type;
    const bool numeric = binding.type == PLAINROOT_TOOLKIT_MODEL_VALUE_F64 ||
        binding.type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64 || binding.type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64;
    const bool matches = (is_text_input(output->type) && binding.type == PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT) ||
        (is_boolean_control(output->type) && binding.type == PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL) ||
        (!is_text_input(output->type) && !is_boolean_control(output->type) && numeric);
    if (!matches) {
      *error = std::string(path) + " row binding field type does not match the control";
      return false;
    }
    if (!options || !options->row_edit) {
      *error = std::string(path) + " requires a host row_edit callback";
      return false;
    }
  }
  if (item_scope && (output->type == NodeType::form_field || is_date_time_picker(output->type))) {
    *error = std::string(path) + " requires a view-scoped form or picker binding";
    return false;
  }
  const auto read_condition = [&](const char *property, const char *state_key, std::string &name) {
    if (!object_has(value, property)) return true;
    const auto *definition = item_field(property, name);
    if (!definition) return false;
    if (definition->value_type != PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL || object_has(value, state_key)) {
      *error = std::string(path) + "." + property + " requires one Boolean item condition";
      return false;
    }
    return true;
  };
  if (!read_condition("visible_when", "visible_state_key", output->visible_field) ||
      !read_condition("enabled_when", "enabled_state_key", output->enabled_field)) return false;
  if (output->type == NodeType::repeat &&
      (object_has(value, "visible_state_key") ||
       object_has(value, "enabled_state_key"))) {
    *error = std::string(path) +
             " cannot use state conditions directly; wrap it in a container";
    return false;
  }

  switch (output->type) {
    case NodeType::column:
    case NodeType::row:
    case NodeType::centered_row:
      if (!object_keys_are(value,
                           {"type", "children", "spacing", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::host_slot:
      break;
    case NodeType::adaptive_grid:
      if (!object_keys_are(value,
                           {"type", "children", "min_column_width",
                            "max_columns", "spacing", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::grid:
      if (!object_keys_are(value,
                           {"type", "children", "columns", "spacing", "row_spacing", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::wrap:
      if (!object_keys_are(value,
                           {"type", "children", "spacing", "row_spacing", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::adaptive_box:
      if (!object_keys_are(value,
                           {"type", "children", "breakpoint", "spacing", "flex", "classes",
                            "compact_axis", "expanded_axis"},
                           path, error))
        return false;
      break;
    case NodeType::alignment:
      if (!object_keys_are(value,
                           {"type", "children", "horizontal", "vertical", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::overlay:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::toolbar:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "accessible_name", "last_item"},
                           path, error))
        return false;
      break;
    case NodeType::split_pane:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "accessible_name", "axis",
                            "first_percent", "first_minimum", "second_minimum", "divider_size"},
                           path, error))
        return false;
      break;
    case NodeType::tabs:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "accessible_name", "initial_index"},
                           path, error))
        return false;
      break;
    case NodeType::tab_page:
      if (!object_keys_are(value, {"type", "children", "label", "classes"}, path, error))
        return false;
      break;
    case NodeType::list:
      if (!object_keys_are(value, {"type", "children", "flex", "classes", "accessible_name"}, path, error))
        return false;
      break;
    case NodeType::list_item:
      if (!object_keys_are(value, {"type", "children", "flex", "classes", "accessible_name", "variant"}, path, error))
        return false;
      break;
    case NodeType::view_switcher:
      if (!object_keys_are(value, {"type", "children", "flex", "classes", "accessible_name",
                                  "page_binding", "initial_index", "transition"}, path, error))
        return false;
      break;
    case NodeType::disclosure:
      if (!object_keys_are(value, {"type", "children", "flex", "classes", "label",
                                  "expanded", "header_action_index"}, path, error))
        return false;
      break;
    case NodeType::responsive_view:
      if (!object_keys_are(value,
                           {"type", "default", "rules", "flex", "classes",
                            "visible_state_key", "enabled_state_key"},
                           path, error))
        return false;
      break;
    case NodeType::vertical_scroll:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "viewport_width", "viewport_height"},
                           path, error))
        return false;
      break;
    case NodeType::horizontal_scroll:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "viewport_width", "accessible_name"},
                           path, error))
        return false;
      break;
    case NodeType::scroll_area:
      if (!object_keys_are(value,
                           {"type", "children", "flex", "classes", "viewport_width", "viewport_height",
                            "content_width", "content_height", "accessible_name"},
                           path, error))
        return false;
      break;
    case NodeType::padding:
      if (!object_keys_are(value,
                           {"type", "children", "padding", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::card:
      if (!object_keys_are(value,
                           {"type", "children", "variant", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::callout:
      if (!object_keys_are(value, {"type", "children", "tone", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::divider:
      if (!object_keys_are(value, {"type", "orientation", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::label:
      if (!object_keys_are(value,
                           {"type", "text", "typography", "flex", "classes",
                            "binding", "state_key"},
                           path, error))
        return false;
      break;
    case NodeType::paragraph:
      if (!object_keys_are(value, {"type", "text", "flex", "classes", "binding", "state_key"},
                           path, error))
        return false;
      break;
    case NodeType::link:
      if (!object_keys_are(value, {"type", "text", "action", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::rich_text:
      if (!object_keys_are(value, {"type", "spans", "accessible_name", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::image:
      if (!object_keys_are(value, {"type", "resource", "width", "height", "fit", "accessible_name",
                                  "decorative", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::icon:
      if (!object_keys_are(value, {"type", "icon", "size", "color", "accessible_name",
                                  "decorative", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::code_block:
      if (!object_keys_are(value, {"type", "text", "accessible_name", "visible_lines",
                                   "viewport_width", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::progress_indicator:
      if (!object_keys_are(value, {"type", "accessible_name", "binding", "shape", "value",
                                   "indeterminate", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::pagination:
      if (!object_keys_are(value, {"type", "accessible_name", "previous_label", "next_label",
                                  "page_binding", "page_count", "page_index", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::carousel:
      if (!object_keys_are(value, {"type", "accessible_name", "previous_label", "next_label",
                                  "page_binding", "children", "initial_index", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::date_picker:
      if (!object_keys_are(value, {"type", "binding", "accessible_name",
                                  "value", "minimum", "maximum", "today", "calendar",
                                  "first_weekday", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::time_picker:
      if (!object_keys_are(value, {"type", "binding", "accessible_name",
                                  "value", "minimum", "maximum", "hour_cycle", "mode",
                                  "am_label", "pm_label", "dial_label", "input_label",
                                  "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::form_field:
      if (!object_keys_are(value,
                           {"type", "label", "description", "binding",
                            "rules", "children", "spacing", "flex",
                            "classes"},
                           path, error))
        return false;
      break;
    case NodeType::text_field:
      if (!object_keys_are(value,
                           {"type", "value", "placeholder", "binding", "max_bytes",
                            "state_key", "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::search_field:
      if (!object_keys_are(value, {"type", "value", "placeholder", "binding", "state_key",
                                  "accessible_name", "max_bytes", "submit_action", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::password_field:
      if (!object_keys_are(value, {"type", "placeholder", "binding", "accessible_name",
                                  "max_bytes", "submit_action", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::text_area:
      if (!object_keys_are(value,
                           {"type", "value", "placeholder", "binding",
                            "state_key", "accessible_name", "visible_lines",
                            "max_bytes", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::switch_control:
    case NodeType::checkbox:
      if (!object_keys_are(value,
                           {"type", "text", "checked", "binding",
                            "state_key", "accessible_name", "tooltip", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::filter_chip:
      if (!object_keys_are(value, {"type", "text", "checked", "binding", "state_key", "show_selection_indicator",
                                   "accessible_name", "tooltip", "badge", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::assist_chip:
    case NodeType::suggestion_chip:
    case NodeType::input_chip:
      if (!object_keys_are(value, {"type", "text", "action", "destination", "arguments",
                                   "accessible_name", "tooltip", "badge", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::toggle_icon_button:
      if (!object_keys_are(value, {"type", "text", "checked", "binding", "icon", "state_key",
                                   "accessible_name", "tooltip", "badge", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::slider_control:
    case NodeType::number_stepper:
      if (!object_keys_are(value,
                           {"type", "text", "min", "max", "step", "value",
                            "binding", "state_key", "accessible_name", "flex",
                            "classes"},
                           path, error))
        return false;
      break;
    case NodeType::dropdown:
      if (!object_keys_are(value,
                           {"type", "placeholder", "value", "options",
                            "binding", "state_key", "accessible_name",
                            "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::button_group:
      if (!object_keys_are(value, {"type", "value", "options", "binding",
                                  "state_key", "accessible_name", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::navigation_drawer:
      if (item_scope != nullptr) {
        *error = std::string(path) + " cannot place a navigation drawer in a repeat template";
        return false;
      }
      if (!object_keys_are(value, {"type", "value", "options", "compact", "accessible_name", "flex", "classes"},
                           path, error)) return false;
      break;
    case NodeType::menu_button:
    case NodeType::app_bar: {
      if (item_scope != nullptr) {
        *error = std::string(path) + " cannot place an app bar or menu in a repeat template";
        return false;
      }
      const ChromeParse parse{options, maximum_depth, maximum_nodes, *node_count, error};
      const std::string node_path(path);
      if (output->type == NodeType::app_bar) {
        if (!object_keys_are(value, {"type", "title", "leading", "actions", "flex"}, path, error) ||
            !resolve_text(field("title"), options, &output->text, node_path + ".title", error) ||
            !read_app_bar(value, node_path, parse, depth + 1, output->chrome.emplace<AppBar>())) return false;
      } else {
        if (!object_keys_are(value, {"type", "text", "icon", "items", "flex", "classes"}, path, error) ||
            !resolve_text(field("text"), options, &output->text, node_path + ".text", error) ||
            (object_has(value, "icon") &&
             !read_bundled_icon(field("icon"), &output->icon, node_path + ".icon", error)) ||
            !read_menu(field("items"), node_path + ".items", parse, depth + 1, 3,
                       output->chrome.emplace<std::vector<MenuEntry>>())) return false;
      }
      if (output->text.empty()) {
        *error = node_path + " requires a nonempty title or label";
        return false;
      }
      break;
    }
    case NodeType::radio_group:
    case NodeType::list_box:
      if (!object_keys_are(value, {"type", "value", "options", "binding", "state_key",
                                  "accessible_name", "spacing", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::button:
      if (!object_keys_are(value,
                           {"type", "text", "action", "destination",
                            "arguments", "style",
                            "binding", "accessible_name", "tooltip", "badge", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::split_button:
      if (!object_keys_are(value, {"type", "text", "action", "secondary_action", "style",
                                   "accessible_name", "tooltip", "badge", "flex", "classes"}, path, error))
        return false;
      break;
    case NodeType::icon_button:
    case NodeType::fab:
    case NodeType::extended_fab:
      if (!object_keys_are(value, {"type", "text", "action", "destination", "arguments", "icon", "size",
                                   "accessible_name", "tooltip", "badge", "flex", "classes"}, path, error))
        return false;
      if (output->type != NodeType::fab && object_has(value, "size")) {
        *error = std::string(path) + ".size applies to fab only";
        return false;
      }
      break;
    case NodeType::table:
      if (!object_keys_are(value,
                           {"type", "collection", "columns", "key_type",
                            "accessible_name", "flex", "classes"},
                           path, error))
        return false;
      break;
    case NodeType::row_selection:
      if (!item_scope) {
        *error = std::string(path) + " row selection requires a repeat template";
        return false;
      }
      if (!object_keys_are(value, {"type", "text", "checked", "action", "arguments", "accessible_name", "flex", "classes"},
                           path, error)) return false;
      break;
    case NodeType::repeat:
      if (item_scope != nullptr) {
        *error = std::string(path) + " cannot nest repeat nodes";
        return false;
      }
      if (!object_keys_are(value,
                           {"type", "collection", "template", "spacing", "key_type",
                            "flex", "classes"},
                           path, error))
        return false;
      break;
  }

  if (object_has(value, "flex") &&
      !read_number(field("flex"), &output->flex,
                   std::string(path) + ".flex", 0.0F, 100.0F, error))
    return false;
  if (object_has(value, "classes") &&
      !read_string(field("classes"), &output->classes,
                   std::string(path) + ".classes", kMaximumClassBytes, error))
    return false;
  if (object_has(value, "visible_state_key") &&
      !read_string(field("visible_state_key"), &output->visible_state_key,
                   std::string(path) + ".visible_state_key",
                   kMaximumStateKeyBytes, error, false))
    return false;
  if (object_has(value, "enabled_state_key") &&
      !read_string(field("enabled_state_key"), &output->enabled_state_key,
                   std::string(path) + ".enabled_state_key",
                   kMaximumStateKeyBytes, error, false))
    return false;
  if (object_has(value, "state_key")) {
    if (!object_has(value, "binding")) {
      *error = std::string(path) + ".state_key requires a binding";
      return false;
    }
    if (!read_string(field("state_key"), &output->state_key,
                     std::string(path) + ".state_key",
                     kMaximumStateKeyBytes, error, false))
      return false;
  }

  const auto check_model_key_type = [&](const ModelCollection &collection) {
    if (!object_has(value, "key_type")) return true;
    constexpr std::array keys{
        std::pair{"text", PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT},
        std::pair{"i64", PLAINROOT_TOOLKIT_MODEL_VALUE_I64},
        std::pair{"u64", PLAINROOT_TOOLKIT_MODEL_VALUE_U64}};
    std::string name;
    const auto key_path = std::string(path) + ".key_type";
    if (!read_string(field("key_type"), &name, key_path, 8, error, false)) return false;
    const auto type = std::ranges::find_if(keys, [&](const auto &option) { return option.first == name; });
    if (type == keys.end() || type->second != collection.key_type) {
      *error = key_path + " must match the collection's text, i64, or u64 key type";
      return false;
    }
    return true;
  };

  if (output->type == NodeType::repeat) {
    if (!object_has(value, "collection") || !object_has(value, "template")) {
      *error = std::string(path) +
               " repeat requires collection and template";
      return false;
    }
    if (!read_string(field("collection"), &output->model_collection,
                     std::string(path) + ".collection",
                     kMaximumBindingBytes, error, false) ||
        !valid_identifier(output->model_collection)) {
      if (error->empty())
        *error = std::string(path) + ".collection must be a model name";
      return false;
    }
    const auto *collection = find_model_collection(
        model_collections, output->model_collection);
    if (collection == nullptr) {
      *error = std::string(path) + " refers to an unavailable model collection";
      return false;
    }
    if (!check_model_key_type(*collection)) return false;
    if (object_has(value, "spacing") &&
        !read_number(field("spacing"), &output->spacing,
                     std::string(path) + ".spacing", 0.0F, 256.0F, error))
      return false;
    output->children.emplace_back();
    if (!parse_node(value.get("template"),
                    std::string(path) + ".template", depth + 1,
                    maximum_depth, maximum_nodes, node_count, options,
                    components, model_collections, collection, parameters,
                    component_stack, &output->children.back(), error))
      return false;
    return true;
  }

  if (output->type == NodeType::table) {
    if (!object_has(value, "collection") || !object_has(value, "columns") ||
        !object_has(value, "accessible_name")) {
      *error = std::string(path) +
               " table requires collection, columns, and accessible_name";
      return false;
    }
    if (!read_string(field("collection"), &output->model_collection,
                     std::string(path) + ".collection",
                     kMaximumBindingBytes, error, false))
      return false;
    if (!valid_identifier(output->model_collection)) {
      *error = std::string(path) + ".collection must be a model name";
      return false;
    }
    if (!resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty()) {
      *error = std::string(path) + ".accessible_name must not be empty";
      return false;
    }
    const auto *collection = find_model_collection(
        model_collections, output->model_collection);
    if (collection == nullptr) {
      *error = std::string(path) + " refers to an unavailable model collection";
      return false;
    }
    if (!check_model_key_type(*collection)) return false;
    const Value columns = field("columns");
    if ((columns.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         columns.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        columns.size() == 0 || columns.size() > 64) {
      *error = std::string(path) + ".columns must contain 1 to 64 entries";
      return false;
    }
    double total_weight = 0.0;
    output->table_columns.reserve(columns.size());
    for (size_t index = 0; index < columns.size(); ++index) {
      const Value column_value = columns.at(index);
      const std::string column_path = std::string(path) + ".columns[" +
                                      std::to_string(index + 1) + "]";
      if (!object_keys_are(column_value,
                           {"field", "header", "width_weight"},
                           column_path, error) ||
          !object_has(column_value, "field") ||
          !object_has(column_value, "header")) {
        if (error->empty())
          *error = column_path + " requires field and header";
        return false;
      }
      TableColumn column;
      const Value field_value = resolve_parameter(
          column_value.get("field"), parameters, column_path + ".field",
          error);
      const Value header_value = resolve_parameter(
          column_value.get("header"), parameters, column_path + ".header",
          error);
      if (!field_value.valid() || !header_value.valid() ||
          !read_string(field_value, &column.field, column_path + ".field",
                       kMaximumBindingBytes, error, false))
        return false;
      if (!valid_identifier(column.field)) {
        *error = column_path + ".field must name a text model field";
        return false;
      }
      if (!resolve_text(header_value, options, &column.header,
                        column_path + ".header", error))
        return false;
      const auto *model_field = find_model_field(collection, column.field);
      if (model_field == nullptr ||
          model_field->value_type != PLAINROOT_TOOLKIT_LUA_MODEL_VALUE_TEXT) {
        *error = column_path +
                 ".field must name a text field in the collection";
        return false;
      }
      if (column.header.empty()) {
        *error = column_path + ".header must not be empty";
        return false;
      }
      if (object_has(column_value, "width_weight")) {
        const Value width_value = resolve_parameter(
            column_value.get("width_weight"), parameters,
            column_path + ".width_weight", error);
        if (!width_value.valid() ||
            !read_number(width_value, &column.width_weight,
                         column_path + ".width_weight", 0.0F, 100.0F,
                         error))
          return false;
      }
      total_weight += column.width_weight;
      output->table_columns.push_back(std::move(column));
    }
    if (!std::isfinite(total_weight) || total_weight <= 0.0) {
      *error = std::string(path) +
               ".columns must have positive total width weight";
      return false;
    }
    return true;
  }

  if (output->type == NodeType::responsive_view) {
    const auto parse_width_class = [](std::string_view name,
                                      uint32_t *result) {
      if (name == "compact")
        *result = PLAINROOT_UI_WINDOW_WIDTH_CLASS_COMPACT;
      else if (name == "medium")
        *result = PLAINROOT_UI_WINDOW_WIDTH_CLASS_MEDIUM;
      else if (name == "expanded")
        *result = PLAINROOT_UI_WINDOW_WIDTH_CLASS_EXPANDED;
      else if (name == "large")
        *result = PLAINROOT_UI_WINDOW_WIDTH_CLASS_LARGE;
      else if (name == "extra_large")
        *result = PLAINROOT_UI_WINDOW_WIDTH_CLASS_EXTRA_LARGE;
      else
        return false;
      return true;
    };
    const auto parse_height_class = [](std::string_view name,
                                       uint32_t *result) {
      if (name == "compact")
        *result = PLAINROOT_UI_WINDOW_HEIGHT_CLASS_COMPACT;
      else if (name == "medium")
        *result = PLAINROOT_UI_WINDOW_HEIGHT_CLASS_MEDIUM;
      else if (name == "expanded")
        *result = PLAINROOT_UI_WINDOW_HEIGHT_CLASS_EXPANDED;
      else
        return false;
      return true;
    };

    if (object_has(value, "default")) {
      output->responsive_default_index =
          static_cast<uint32_t>(output->children.size());
      output->children.emplace_back();
      const std::string default_path = std::string(path) + ".default";
      if (!parse_node(field("default"), default_path, depth + 1,
                      maximum_depth, maximum_nodes, node_count, options,
                      components, model_collections, item_scope, parameters,
                      component_stack, &output->children.back(), error))
        return false;
    }

    if (object_has(value, "rules")) {
      const Value rules = value.get("rules");
      if ((rules.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
           rules.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
          rules.size() > 64) {
        *error = std::string(path) + ".rules must be an array of at most 64 entries";
        return false;
      }
      output->responsive_rules.reserve(rules.size());
      for (size_t index = 0; index < rules.size(); ++index) {
        const std::string rule_path = std::string(path) + ".rules[" +
                                      std::to_string(index + 1) + "]";
        const Value record = rules.at(index);
        if (record.type() != PLAINROOT_CONFIG_VALUE_OBJECT ||
            !object_keys_are(record, {"when", "view"}, rule_path, error) ||
            !object_has(record, "when") || !object_has(record, "view")) {
          if (error->empty())
            *error = rule_path + " requires when and view";
          return false;
        }
        const Value when = record.get("when");
        if ((when.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
             when.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
            !object_keys_are(when,
                             {"width_class", "height_class", "min_width",
                              "max_width", "min_height", "max_height"},
                             rule_path + ".when", error))
          return false;

        ResponsiveRule entry{};
        entry.rule.struct_size = sizeof(entry.rule);
        const auto read_class = [&](std::string_view key, auto parser,
                                    uint32_t *destination) {
          if (!object_has(when, key)) return true;
          std::string class_name;
          const std::string class_path = rule_path + ".when." +
                                         std::string(key);
          if (!read_string(when.get(key), &class_name, class_path, 32,
                           error, false) || !parser(class_name, destination)) {
            if (error->empty())
              *error = class_path + " has an unsupported size class";
            return false;
          }
          return true;
        };
        if (!read_class("width_class", parse_width_class,
                        &entry.rule.width_class) ||
            !read_class("height_class", parse_height_class,
                        &entry.rule.height_class))
          return false;
        const auto read_constraint = [&](std::string_view key,
                                         uint32_t flag, float *destination) {
          if (!object_has(when, key)) return true;
          if (!read_number(when.get(key), destination,
                           rule_path + ".when." + std::string(key),
                           0.0F, 1000000.0F, error))
            return false;
          entry.rule.constraint_flags |= flag;
          return true;
        };
        if (!read_constraint("min_width", PLAINROOT_UI_RESPONSIVE_MIN_WIDTH,
                             &entry.rule.min_width) ||
            !read_constraint("max_width", PLAINROOT_UI_RESPONSIVE_MAX_WIDTH,
                             &entry.rule.max_width) ||
            !read_constraint("min_height", PLAINROOT_UI_RESPONSIVE_MIN_HEIGHT,
                             &entry.rule.min_height) ||
            !read_constraint("max_height", PLAINROOT_UI_RESPONSIVE_MAX_HEIGHT,
                             &entry.rule.max_height))
          return false;
        if (entry.rule.width_class == PLAINROOT_UI_WINDOW_WIDTH_CLASS_ANY &&
            entry.rule.height_class == PLAINROOT_UI_WINDOW_HEIGHT_CLASS_ANY &&
            entry.rule.constraint_flags == 0U) {
          *error = rule_path + ".when must include a size class or bound";
          return false;
        }
        if (((entry.rule.constraint_flags & PLAINROOT_UI_RESPONSIVE_MIN_WIDTH) != 0U &&
             (entry.rule.constraint_flags & PLAINROOT_UI_RESPONSIVE_MAX_WIDTH) != 0U &&
             entry.rule.max_width <= entry.rule.min_width) ||
            ((entry.rule.constraint_flags & PLAINROOT_UI_RESPONSIVE_MIN_HEIGHT) != 0U &&
             (entry.rule.constraint_flags & PLAINROOT_UI_RESPONSIVE_MAX_HEIGHT) != 0U &&
             entry.rule.max_height <= entry.rule.min_height)) {
          *error = rule_path + ".when range maximum must exceed its minimum";
          return false;
        }

        entry.branch_index = static_cast<uint32_t>(output->children.size());
        output->children.emplace_back();
        const std::string view_path = rule_path + ".view";
        if (!parse_node(record.get("view"), view_path, depth + 1,
                        maximum_depth, maximum_nodes, node_count, options,
                        components, model_collections, item_scope, parameters,
                        component_stack, &output->children.back(), error))
          return false;
        output->responsive_rules.push_back(entry);
      }
    }

    if (!output->responsive_default_index.has_value() &&
        output->responsive_rules.empty()) {
      *error = std::string(path) +
               " responsive_view requires a default branch or at least one rule";
      return false;
    }
    return true;
  }

  if (is_paged_widget(output->type)) {
    const auto prefix = std::string(path) + ".";
    for (const auto& [name, label] : {std::pair{"accessible_name", &output->accessible_name},
           std::pair{"previous_label", &output->previous_label}, std::pair{"next_label", &output->next_label}}) {
      if (!resolve_text(field(name), options, label, prefix + name, error)) return false;
      if (label->empty()) {
        *error = prefix + name + " must not be empty";
        return false;
      }
    }
    if (!read_string(field("page_binding"), &output->page_binding, prefix + "page_binding",
                     kMaximumBindingBytes, error, false)) return false;
    if (!valid_identifier(output->page_binding)) {
      *error = prefix + "page_binding must be a valid binding identifier";
      return false;
    }
    if (output->type == NodeType::pagination &&
        (!read_bounded_integer(field("page_count"), &output->page_count, prefix + "page_count", 0, UINT32_MAX, error) ||
         (object_has(value, "page_index") &&
          !read_bounded_integer(field("page_index"), &output->page_index, prefix + "page_index",
                                0, output->page_count == 0 ? 0 : output->page_count - 1, error))))
      return false;
  }
  if (output->type == NodeType::column || output->type == NodeType::row ||
      output->type == NodeType::adaptive_grid || output->type == NodeType::grid ||
      output->type == NodeType::wrap || output->type == NodeType::adaptive_box ||
      output->type == NodeType::alignment || output->type == NodeType::centered_row ||
      output->type == NodeType::overlay || output->type == NodeType::toolbar ||
      output->type == NodeType::split_pane || output->type == NodeType::tabs ||
      output->type == NodeType::tab_page || output->type == NodeType::view_switcher ||
      output->type == NodeType::disclosure || output->type == NodeType::carousel ||
      output->type == NodeType::list || output->type == NodeType::list_item ||
      is_scroll_area(output->type) || output->type == NodeType::card ||
      output->type == NodeType::callout) {
    if (output->type == NodeType::card && object_has(value, "variant")) {
      const auto variant_path = std::string(path) + ".variant";
      std::string variant;
      if (!read_string(field("variant"), &variant, variant_path, 16, error, false))
        return false;
      if (variant == "filled") output->card_variant = PLAINROOT_UI_CARD_FILLED;
      else if (variant == "outlined") output->card_variant = PLAINROOT_UI_CARD_OUTLINED;
      else if (variant == "elevated") output->card_variant = PLAINROOT_UI_CARD_ELEVATED;
      else {
        *error = variant_path + " must be filled, outlined, or elevated";
        return false;
      }
    }
    if (output->type == NodeType::callout && object_has(value, "tone")) {
      const auto tone_path = std::string(path) + ".tone";
      std::string tone;
      if (!read_string(field("tone"), &tone, tone_path, 16, error, false))
        return false;
      if (tone == "info") output->callout_color = PLAINROOT_UI_COLOR_INFO_V5;
      else if (tone == "success") output->callout_color = PLAINROOT_UI_COLOR_SUCCESS_V5;
      else if (tone == "warning") output->callout_color = PLAINROOT_UI_COLOR_WARNING_V5;
      else if (tone == "error") output->callout_color = PLAINROOT_UI_COLOR_ERROR_V3;
      else {
        *error = tone_path + " must be info, success, warning, or error";
        return false;
      }
    }
    if (is_scroll_area(output->type)) {
      const Value children = value.get("children");
      if (!object_has(value, "children") ||
          (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
           children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
          children.size() != 1) {
        *error = std::string(path) +
                 " " + type + " requires exactly one child";
        return false;
      }
      const auto extent = [&](std::string_view key, uint32_t* dimension) {
        return !object_has(value, key) || read_bounded_integer(
            field(key), dimension, std::string(path) + "." + std::string(key), 0, 4096, error);
      };
      if (!extent("viewport_width", &output->viewport_width) ||
          !extent("viewport_height", &output->viewport_height) ||
          !extent("content_width", &output->content_width) ||
          !extent("content_height", &output->content_height))
        return false;
      if ((output->content_width == 0) != (output->content_height == 0)) {
        *error = std::string(path) + " requires both content dimensions or two zeros";
        return false;
      }
      if (object_has(value, "accessible_name") &&
          !resolve_text(field("accessible_name"), options, &output->accessible_name,
                        std::string(path) + ".accessible_name", error))
        return false;
    }
    if (output->type == NodeType::adaptive_grid &&
        (!object_has(value, "children") ||
         !object_has(value, "min_column_width") ||
         !object_has(value, "max_columns") ||
         !read_number(field("min_column_width"), &output->min_column_width,
                      std::string(path) + ".min_column_width", 80.0F,
                      4096.0F, error) ||
         !read_bounded_integer(field("max_columns"), &output->max_columns,
                               std::string(path) + ".max_columns", 1, 12,
                               error))) {
      if (error->empty())
        *error = std::string(path) +
                 " adaptive_grid requires children, min_column_width, and max_columns";
      return false;
    }
    if (output->type == NodeType::grid || output->type == NodeType::wrap ||
        output->type == NodeType::adaptive_box || output->type == NodeType::centered_row)
      output->spacing = 12.0F;
    using LayoutOption = std::pair<std::string_view, uint32_t>;
    const auto layout_option = [&](std::string_view key, uint32_t* target, const auto& options) {
      if (!object_has(value, key)) return true;
      const auto option_path = std::string(path) + "." + std::string(key);
      std::string token;
      if (!read_string(field(key), &token, option_path, 16, error, false)) return false;
      const auto found = std::ranges::find(options, token, &LayoutOption::first);
      if (found == options.end()) {
        *error = option_path + " has an unsupported layout value";
        return false;
      }
      *target = found->second;
      return true;
    };
    if (output->type == NodeType::alignment) {
      constexpr std::array alignment_options{
          LayoutOption{"stretch", PLAINROOT_UI_ALIGN_STRETCH}, LayoutOption{"start", PLAINROOT_UI_ALIGN_START},
          LayoutOption{"center", PLAINROOT_UI_ALIGN_CENTER}, LayoutOption{"end", PLAINROOT_UI_ALIGN_END}};
      const Value children = field("children");
      if (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY || children.size() != 1) {
        *error = std::string(path) + " alignment requires exactly one child";
        return false;
      }
      if (!layout_option("horizontal", &output->horizontal_alignment, alignment_options) ||
          !layout_option("vertical", &output->vertical_alignment, alignment_options))
        return false;
    }
    if (output->type == NodeType::centered_row && field("children").size() > 3) {
      *error = std::string(path) + " centered_row accepts at most three children";
      return false;
    }
    constexpr std::array axis_options{
        LayoutOption{"vertical", PLAINROOT_UI_AXIS_VERTICAL}, LayoutOption{"horizontal", PLAINROOT_UI_AXIS_HORIZONTAL}};
    if (output->type == NodeType::adaptive_box) {
      if (!layout_option("compact_axis", &output->compact_axis, axis_options) ||
          !layout_option("expanded_axis", &output->expanded_axis, axis_options))
        return false;
    }
    if (output->type == NodeType::split_pane) {
      const Value children = field("children");
      if (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY || children.size() != 2) {
        *error = std::string(path) + " split_pane requires exactly two children";
        return false;
      }
      const auto integer = [&](std::string_view key, uint32_t* target, uint32_t low, uint32_t high) {
        return !object_has(value, key) || read_bounded_integer(
            field(key), target, std::string(path) + "." + std::string(key), low, high, error);
      };
      if (!layout_option("axis", &output->split_axis, axis_options) ||
          !integer("first_percent", &output->first_percent, 0, 100) ||
          !integer("first_minimum", &output->first_minimum, 0, 4096) ||
          !integer("second_minimum", &output->second_minimum, 0, 4096) ||
          !integer("divider_size", &output->divider_size, 1, 64))
        return false;
    }
    if (output->type == NodeType::toolbar) {
      constexpr std::array positions{LayoutOption{"flow", 0}, LayoutOption{"end", 1}};
      if (!layout_option("last_item", &output->toolbar_end, positions)) return false;
      if (!object_has(value, "accessible_name")) {
        *error = std::string(path) + " toolbar requires an accessible_name";
        return false;
      }
    }
    if ((output->type == NodeType::split_pane || output->type == NodeType::toolbar ||
         output->type == NodeType::tabs || output->type == NodeType::view_switcher ||
         output->type == NodeType::list || output->type == NodeType::list_item) &&
        object_has(value, "accessible_name")) {
      const auto name_path = std::string(path) + ".accessible_name";
      if (!resolve_text(field("accessible_name"), options, &output->accessible_name, name_path, error))
        return false;
      if (output->accessible_name.empty()) {
        *error = name_path + " must not be empty";
        return false;
      }
    }
    if (output->type == NodeType::list_item) {
      constexpr std::array variants{
          LayoutOption{"one_line", PLAINROOT_UI_LIST_ITEM_ONE_LINE},
          LayoutOption{"two_line", PLAINROOT_UI_LIST_ITEM_TWO_LINE},
          LayoutOption{"three_line", PLAINROOT_UI_LIST_ITEM_THREE_LINE}};
      if (!layout_option("variant", &output->list_item_variant, variants)) return false;
    }
    if (output->type == NodeType::tab_page) {
      const Value children = field("children");
      if (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY || children.size() != 1) {
        *error = std::string(path) + " tab requires exactly one child";
        return false;
      }
    }
    if (output->type == NodeType::tab_page || output->type == NodeType::disclosure) {
      const auto label_path = std::string(path) + ".label";
      if (!resolve_text(field("label"), options, &output->text, label_path, error)) return false;
      if (output->text.empty()) {
        *error = label_path + " must not be empty";
        return false;
      }
    }
    if (output->type == NodeType::view_switcher) {
      const auto binding_path = std::string(path) + ".page_binding";
      if (!read_string(field("page_binding"), &output->page_binding,
                      binding_path, kMaximumBindingBytes, error, false))
        return false;
      if (!valid_identifier(output->page_binding)) {
        *error = binding_path + " must be a valid binding identifier";
        return false;
      }
      uint32_t crossfade = 0;
      constexpr std::array transitions{LayoutOption{"instant", 0}, LayoutOption{"crossfade", 1}};
      if (!layout_option("transition", &crossfade, transitions)) return false;
      output->page_crossfade = crossfade != 0;
    }
    if (output->type == NodeType::grid) {
      output->max_columns = 3;
      if (object_has(value, "columns") &&
          !read_bounded_integer(field("columns"), &output->max_columns,
                                std::string(path) + ".columns", 1, 12, error))
        return false;
    }
    if (object_has(value, "row_spacing") &&
        !read_number(field("row_spacing"), &output->row_spacing,
                     std::string(path) + ".row_spacing", 0.0F, 256.0F, error))
      return false;
    if (object_has(value, "breakpoint") &&
        !read_number(field("breakpoint"), &output->breakpoint,
                     std::string(path) + ".breakpoint", 240.0F, 3840.0F, error))
      return false;
    if (object_has(value, "spacing") &&
        !read_number(field("spacing"), &output->spacing,
                     std::string(path) + ".spacing", 0.0F, 256.0F, error))
      return false;
    if (object_has(value, "children")) {
      const Value children = value.get("children");
      if (children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
          children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
        *error = std::string(path) + ".children must be an array";
        return false;
      }
      output->children.reserve(children.size());
      for (size_t index = 0; index < children.size(); ++index) {
        output->children.emplace_back();
        const std::string child_path = std::string(path) + ".children[" +
                                       std::to_string(index + 1) + "]";
        if (!parse_node(children.at(index), child_path, depth + 1,
                        maximum_depth, maximum_nodes, node_count, options,
                        components, model_collections, item_scope, parameters,
                        component_stack,
                        &output->children.back(), error))
          return false;
        if ((output->type == NodeType::list) != (output->children.back().type == NodeType::list_item)) {
          *error = child_path + " must be a list_item inside a list";
          return false;
        }
      }
    }
    if (output->type == NodeType::carousel &&
        std::ranges::any_of(output->children, [](const Node& child) { return child.type == NodeType::repeat; })) {
      *error = std::string(path) + ".children must contain individual slides";
      return false;
    }
    if (output->type == NodeType::tabs || output->type == NodeType::view_switcher ||
        output->type == NodeType::carousel) {
      if (output->type == NodeType::tabs &&
          std::ranges::any_of(output->children, [](const Node& child) { return child.type != NodeType::tab_page; })) {
        *error = std::string(path) + ".children must contain tab pages";
        return false;
      }
      if (object_has(value, "initial_index")) {
        uint32_t index = 0;
        const auto field_path = std::string(path) + ".initial_index";
        if (output->children.empty()) {
          *error = field_path + " requires at least one page";
          return false;
        }
        if (!read_bounded_integer(field("initial_index"), &index, field_path, 0,
                                  static_cast<uint32_t>(output->children.size() - 1), error))
          return false;
        output->initial_tab_index = index;
      }
    }
    if (output->type == NodeType::disclosure) {
      if (object_has(value, "expanded") && !field("expanded").boolean(&output->expanded)) {
        *error = std::string(path) + ".expanded must be a boolean";
        return false;
      }
      if (object_has(value, "header_action_index")) {
        uint32_t index = 0;
        const auto field_path = std::string(path) + ".header_action_index";
        if (!read_bounded_integer(field("header_action_index"), &index, field_path, 0,
                                  maximum_nodes, error))
          return false;
        if (index >= output->children.size() || output->children[index].type != NodeType::button) {
          *error = field_path + " must identify a button child";
          return false;
        }
        output->header_action_index = index;
      }
    }
  } else if (output->type == NodeType::divider) {
    if (object_has(value, "orientation")) {
      const auto orientation_path = std::string(path) + ".orientation";
      std::string orientation;
      if (!read_string(field("orientation"), &orientation, orientation_path, 16, error, false))
        return false;
      if (orientation == "horizontal") output->divider_axis = PLAINROOT_UI_AXIS_HORIZONTAL;
      else if (orientation == "vertical") output->divider_axis = PLAINROOT_UI_AXIS_VERTICAL;
      else {
        *error = orientation_path + " must be horizontal or vertical";
        return false;
      }
    }
  } else if (output->type == NodeType::padding) {
    if (!object_has(value, "padding") || !object_has(value, "children")) {
      *error = std::string(path) + " padding requires padding and one child";
      return false;
    }
    if (!read_number(field("padding"), &output->spacing,
                     std::string(path) + ".padding", 0.0F, 256.0F, error))
      return false;
    const Value children = value.get("children");
    if ((children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        children.size() != 1) {
      *error = std::string(path) + ".children must contain exactly one child";
      return false;
    }
    output->children.emplace_back();
    if (!parse_node(children.at(0), std::string(path) + ".children[1]",
                    depth + 1, maximum_depth, maximum_nodes, node_count,
                    options, components, model_collections, item_scope,
                    parameters, component_stack,
                    &output->children.back(), error))
      return false;
  } else if (output->type == NodeType::form_field) {
    output->spacing = 8.0F;
    if (!object_has(value, "label") || !object_has(value, "binding") ||
        !object_has(value, "children")) {
      *error = std::string(path) +
               " form_field requires label, binding, and one text input child";
      return false;
    }
    if (!resolve_text(field("label"), options, &output->text,
                      std::string(path) + ".label", error) ||
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false))
      return false;
    if (output->text.empty()) {
      *error = std::string(path) + ".label must not be empty";
      return false;
    }
    if (object_has(value, "description") &&
        !resolve_text(field("description"), options, &output->description,
                      std::string(path) + ".description", error))
      return false;
    if (object_has(value, "spacing") &&
        !read_number(field("spacing"), &output->spacing,
                     std::string(path) + ".spacing", 0.0F, 64.0F, error))
      return false;
    const Value children = field("children");
    if ((children.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         children.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        children.size() != 1) {
      *error = std::string(path) +
               ".children must contain exactly one text input";
      return false;
    }
    output->children.emplace_back();
    if (!parse_node(children.at(0), std::string(path) + ".children[1]",
                    depth + 1, maximum_depth, maximum_nodes, node_count,
                    options, components, model_collections, item_scope,
                    parameters, component_stack,
                    &output->children.back(), error))
      return false;
    if ((output->children.front().type != NodeType::text_field &&
         output->children.front().type != NodeType::text_area) ||
        output->children.front().binding != output->binding ||
        !output->children.front().state_key.empty()) {
      *error = std::string(path) +
               " must contain one local text input using the same binding";
      return false;
    }
    if (object_has(value, "rules")) {
      const Value rules = field("rules");
      if ((rules.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
           rules.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
          rules.size() > kMaximumFormRules) {
        *error = std::string(path) + ".rules must be an array of at most " +
                 std::to_string(kMaximumFormRules) + " entries";
        return false;
      }
      output->validation_rules.reserve(rules.size());
      for (size_t index = 0; index < rules.size(); ++index) {
        output->validation_rules.emplace_back();
        const std::string rule_path = std::string(path) + ".rules[" +
                                      std::to_string(index + 1) + "]";
        if (!parse_text_rule(rules.at(index), options, rule_path,
                             &output->validation_rules.back(), error))
          return false;
      }
    }
  } else if (output->type == NodeType::label || output->type == NodeType::paragraph) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding")) {
      *error = std::string(path) + " does not accept children or spacing";
      return false;
    }
    output->has_text = object_has(value, "text");
    if ((!output->has_text && !object_has(value, "binding")) ||
        (output->has_text &&
         !resolve_text_or_model_field(
             field("text"), options, parameters, item_scope, &output->text,
             &output->model_text_field,
             std::string(path) + ".text", error))) {
      if (error->empty())
        *error = std::string(path) + " requires text or a binding";
      return false;
    }
    if (object_has(value, "action") || object_has(value, "style") ||
        object_has(value, "accessible_name")) {
      *error = std::string(path) + " label has a button-only property";
      return false;
    }
    if (object_has(value, "typography")) {
      std::string name;
      if (!read_string(field("typography"), &name,
                       std::string(path) + ".typography", 32, error, false) ||
          !parse_typography(name, &output->typography)) {
        if (error->empty())
          *error = std::string(path) + ".typography is unsupported";
        return false;
      }
    }
    if (object_has(value, "binding") &&
        !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false))
      return false;
    if (item_scope != nullptr && !output->binding.empty()) {
      *error = std::string(path) +
               " cannot use a shared binding inside a repeat template";
      return false;
    }
  } else if (output->type == NodeType::link) {
    const auto prefix = std::string(path) + ".";
    if (!resolve_text(field("text"), options, &output->text, prefix + "text", error) ||
        !read_link_action(field("action"), output->action, prefix + "action", error))
      return false;
    if (output->text.empty() || output->text.find_first_of("\n\r\t") != std::string::npos) {
      *error = prefix + "text must be a nonempty single line";
      return false;
    }
  } else if (output->type == NodeType::rich_text) {
    if (object_has(value, "accessible_name") &&
        !resolve_text(field("accessible_name"), options, &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (!read_rich_text_spans(field("spans"), std::string(path) + ".spans",
                            options, output->spans, error))
      return false;
  } else if (output->type == NodeType::image || output->type == NodeType::icon) {
    if (!read_media(value, path, options, *output, error)) return false;
  } else if (output->type == NodeType::code_block) {
    if (!read_string(field("text"), &output->text, std::string(path) + ".text",
                     kMaximumTextBytes, error, false) ||
        !resolve_text(field("accessible_name"), options, &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty()) {
      *error = std::string(path) + ".accessible_name must be nonempty";
      return false;
    }
    if ((object_has(value, "visible_lines") &&
         !read_bounded_integer(field("visible_lines"), &output->visible_lines,
                               std::string(path) + ".visible_lines", 1, 100, error)) ||
        (object_has(value, "viewport_width") &&
         !read_bounded_integer(field("viewport_width"), &output->viewport_width,
                               std::string(path) + ".viewport_width", 0, 4096, error)))
      return false;
  } else if (output->type == NodeType::progress_indicator) {
    if (item_scope != nullptr) {
      *error = std::string(path) + " cannot bind a progress indicator inside a repeat template";
      return false;
    }
    if (!resolve_text(field("accessible_name"), options, &output->accessible_name,
                      std::string(path) + ".accessible_name", error) ||
        !read_string(field("binding"), &output->binding, std::string(path) + ".binding",
                     kMaximumBindingBytes, error, false) ||
        !read_finite_number(field("value"), &output->number_value, std::string(path) + ".value", error))
      return false;
    if (output->number_value < 0.0 || output->number_value > 1.0) {
      *error = std::string(path) + ".value must be from 0 through 1";
      return false;
    }
    if (output->accessible_name.empty() || !valid_identifier(output->binding)) {
      *error = std::string(path) + " requires a nonempty accessible name and a binding identifier";
      return false;
    }
    if (object_has(value, "shape")) {
      std::string shape;
      if (!read_string(field("shape"), &shape, std::string(path) + ".shape", 16, error, false)) return false;
      if (shape == "circular") output->progress_shape = PLAINROOT_UI_PROGRESS_CIRCULAR;
      else if (shape != "linear") {
        *error = std::string(path) + ".shape must be linear or circular";
        return false;
      }
    }
    if (object_has(value, "indeterminate") &&
        !field("indeterminate").boolean(&output->progress_indeterminate)) {
      *error = std::string(path) + ".indeterminate must be a boolean";
      return false;
    }
  } else if (is_date_time_picker(output->type)) {
    if (!parse_date_time_picker(value, path, options, *output, error)) return false;
  } else if (is_text_input(output->type)) {
    const bool password = output->type == NodeType::password_field;
    const bool variant = is_field_variant(output->type);
    if ((!password && !output->row_field && !object_has(value, "value")) ||
        !object_has(value, "binding") || !object_has(value, "accessible_name")) {
      *error = std::string(path) +
               " " + type + (password ? " requires binding and accessible_name"
                                      : " requires value, binding, and accessible_name");
      return false;
    }
    if ((!output->row_field && !password && !read_string(field("value"), &output->text,
                                   std::string(path) + ".value", kMaximumTextBytes, error)) ||
        (!output->row_field && !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false)) ||
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (variant && output->accessible_name.empty()) {
      *error = std::string(path) + ".accessible_name must not be empty";
      return false;
    }
    if (object_has(value, "placeholder") &&
        !resolve_text(field("placeholder"), options,
                      &output->placeholder,
                      std::string(path) + ".placeholder", error))
      return false;
    if (variant && object_has(value, "submit_action") &&
        !read_string(field("submit_action"), &output->action,
                     std::string(path) + ".submit_action", kMaximumActionBytes, error, false))
      return false;
    if (variant && (output->text.find_first_of("\r\n\t") != std::string::npos ||
                    output->placeholder.find_first_of("\r\n\t") != std::string::npos)) {
      *error = std::string(path) + " requires single-line value and placeholder text";
      return false;
    }
    if (object_has(value, "visible_lines")) {
      float lines = 0.0F;
      if (!read_number(field("visible_lines"), &lines,
                       std::string(path) + ".visible_lines", 1.0F, 100.0F,
                       error) ||
          std::floor(lines) != lines) {
        if (error->empty())
          *error = std::string(path) + ".visible_lines must be an integer";
        return false;
      }
      output->visible_lines = static_cast<uint32_t>(lines);
    }
    if (object_has(value, "max_bytes")) {
      float maximum_bytes = 0.0F;
      if (!read_number(field("max_bytes"), &maximum_bytes,
                       std::string(path) + ".max_bytes", 1.0F,
                       static_cast<float>(kMaximumTextBytes), error) ||
          std::floor(maximum_bytes) != maximum_bytes) {
        if (error->empty())
          *error = std::string(path) + ".max_bytes must be a positive integer";
        return false;
      }
      output->maximum_bytes = static_cast<uint32_t>(maximum_bytes);
      if (output->text.size() > output->maximum_bytes) {
        *error = std::string(path) + ".value exceeds max_bytes";
        return false;
      }
    }
  } else if (is_boolean_control(output->type)) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || !object_has(value, "text") ||
        (!output->row_field && !object_has(value, "checked")) || !object_has(value, "binding")) {
      *error = std::string(path) +
               " " + type + " requires text, checked, and binding";
      return false;
    }
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error) ||
        (!output->row_field && !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false)) ||
        (!output->row_field && !field("checked").boolean(&output->checked))) {
      if (error->empty())
        *error = std::string(path) + ".checked must be a boolean";
      return false;
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text_or_model_field(field("accessible_name"), options, parameters, item_scope,
                      &output->accessible_name, &output->model_accessible_name_field,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->text.empty() &&
        (output->type != NodeType::checkbox ||
         (output->accessible_name.empty() && output->model_accessible_name_field.empty()))) {
      *error = std::string(path) + ".text must not be empty unless a checkbox has an accessible name";
      return false;
    }
    if (output->accessible_name.empty())
      output->accessible_name = output->text;
    if (object_has(value, "show_selection_indicator") &&
        !field("show_selection_indicator").boolean(&output->show_selection_indicator)) {
      *error = std::string(path) + ".show_selection_indicator must be a boolean";
      return false;
    }
  } else if (output->type == NodeType::slider_control ||
             output->type == NodeType::number_stepper) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || !object_has(value, "text") ||
        !object_has(value, "min") || !object_has(value, "max") ||
        (!output->row_field && !object_has(value, "value")) || !object_has(value, "binding") ||
        (output->type == NodeType::number_stepper &&
         !object_has(value, "step"))) {
      *error = std::string(path) +
               " requires text, min, max, value, and binding";
      return false;
    }
    if (!resolve_text(field("text"), options, &output->text,
                      std::string(path) + ".text", error) ||
        !read_finite_number(field("min"), &output->minimum,
                            std::string(path) + ".min", error) ||
        !read_finite_number(field("max"), &output->maximum,
                            std::string(path) + ".max", error) ||
        (!output->row_field && !read_finite_number(field("value"), &output->number_value,
                            std::string(path) + ".value", error)) ||
        (!output->row_field && !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false)))
      return false;
    if (object_has(value, "step") &&
        !read_finite_number(field("step"), &output->step,
                            std::string(path) + ".step", error))
      return false;
    if (output->minimum >= output->maximum ||
        !std::isfinite(output->maximum - output->minimum) ||
        output->step < 0.0 ||
        (output->type == NodeType::number_stepper && output->step <= 0.0) ||
        (!output->row_field && (output->number_value < output->minimum ||
                               output->number_value > output->maximum))) {
      *error = std::string(path) + " has an invalid numeric range or value";
      return false;
    }
    if (output->text.empty()) {
      *error = std::string(path) + ".text must not be empty";
      return false;
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty())
      output->accessible_name = output->text;
  } else if (is_selection_control(output->type) || output->type == NodeType::navigation_drawer) {
    const bool dropdown = output->type == NodeType::dropdown;
    const bool drawer = output->type == NodeType::navigation_drawer;
    if ((dropdown && !object_has(value, "placeholder")) ||
        (!output->row_field && !object_has(value, "value")) || !object_has(value, "options") ||
        (!drawer && !object_has(value, "binding")) ||
        !object_has(value, "accessible_name")) {
      *error = std::string(path) + (drawer ? " navigation drawer requires value, options, and accessible_name"
          : dropdown ? " dropdown requires placeholder, value, options, binding, and accessible_name"
                     : " selection control requires value, options, binding, and accessible_name");
      return false;
    }
    if (drawer && object_has(value, "compact") && !field("compact").boolean(&output->compact_drawer)) {
      *error = std::string(path) + ".compact must be Boolean";
      return false;
    }
    if (object_has(value, "spacing") &&
        !read_number(field("spacing"), &output->spacing,
                     std::string(path) + ".spacing", 0.0F, 256.0F, error))
      return false;
    double selected_value = 0.0;
    if ((dropdown && !resolve_text(field("placeholder"), options, &output->placeholder,
                                  std::string(path) + ".placeholder", error)) ||
        (!output->row_field && !read_finite_number(field("value"), &selected_value,
                            std::string(path) + ".value", error)) ||
        (!drawer && !output->row_field && !read_string(field("binding"), &output->binding,
                     std::string(path) + ".binding", kMaximumBindingBytes,
                     error, false)) ||
        !resolve_text(field("accessible_name"), options,
                      &output->accessible_name,
                      std::string(path) + ".accessible_name", error))
      return false;
    if (!dropdown && output->accessible_name.empty()) {
      *error = std::string(path) + ".accessible_name must not be empty";
      return false;
    }
    if (std::floor(selected_value) != selected_value ||
        selected_value < std::numeric_limits<int32_t>::min() ||
        selected_value > std::numeric_limits<int32_t>::max()) {
      *error = std::string(path) + ".value must be an integer option value";
      return false;
    }
    const Value option_values = field("options");
    if ((option_values.type() != PLAINROOT_CONFIG_VALUE_ARRAY &&
         option_values.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
        option_values.size() == 0 || option_values.size() > 64) {
      *error = std::string(path) + ".options must contain 1 to 64 entries";
      return false;
    }
    bool selected_found = false;
    std::unordered_set<std::string> drawer_actions;
    output->options.reserve(option_values.size());
    for (size_t index = 0; index < option_values.size(); ++index) {
      const Value option_value = option_values.at(index);
      const std::string option_path = std::string(path) + ".options[" +
                                      std::to_string(index + 1) + "]";
      const bool button_group = output->type == NodeType::button_group;
      const bool keys_valid = drawer
          ? object_keys_are(option_value, {"label", "value", "icon", "action"}, option_path, error)
          : button_group ? object_keys_are(option_value, {"label", "value", "icon"}, option_path, error)
                         : object_keys_are(option_value, {"label", "value"}, option_path, error);
      if (!keys_valid ||
          !object_has(option_value, "label") ||
          !object_has(option_value, "value")) {
        if (error->empty())
          *error = option_path + " requires label and value";
        return false;
      }
      SelectionOption option;
      double numeric_value = 0.0;
      if (!resolve_text(option_value.get("label"), options, &option.label,
                        option_path + ".label", error) ||
          !read_finite_number(option_value.get("value"), &numeric_value,
                              option_path + ".value", error))
        return false;
      if (option.label.empty() || std::floor(numeric_value) != numeric_value ||
          numeric_value < std::numeric_limits<int32_t>::min() ||
          numeric_value > std::numeric_limits<int32_t>::max()) {
        *error = option_path + " has an invalid label or integer value";
        return false;
      }
      if (object_has(option_value, "icon") &&
          !read_bundled_icon(option_value.get("icon"), &option.icon, option_path + ".icon", error))
        return false;
      if (drawer) {
        if (!read_string(option_value.get("action"), &option.action, option_path + ".action",
                         kMaximumActionBytes, error, false)) return false;
        if (!drawer_actions.insert(option.action).second) {
          *error = option_path + ".action duplicates an earlier destination";
          return false;
        }
      }
      option.value = static_cast<int32_t>(numeric_value);
      if (std::any_of(output->options.begin(), output->options.end(),
                      [&option](const SelectionOption &existing) {
                        return existing.value == option.value;
                      })) {
        *error = option_path + ".value duplicates an earlier option";
        return false;
      }
      selected_found = selected_found ||
                       numeric_value == selected_value;
      output->options.push_back(std::move(option));
    }
    if (!output->row_field && !selected_found) {
      *error = std::string(path) + ".value does not match an option";
      return false;
    }
    output->number_value = selected_value;
    const auto [minimum, maximum] = std::minmax_element(
        output->options.begin(), output->options.end(),
        [](const SelectionOption &left, const SelectionOption &right) {
          return left.value < right.value;
        });
    output->minimum = minimum->value;
    output->maximum = maximum->value;
    output->step = 0.0;
  } else if (is_action_button(output->type)) {
    if (object_has(value, "children") || object_has(value, "spacing") ||
        object_has(value, "padding") || object_has(value, "typography") ||
        (object_has(value, "action") ==
         object_has(value, "destination"))) {
      *error = std::string(path) +
               " button requires exactly one action or destination";
      return false;
    }
    if (output->type == NodeType::row_selection) {
      const Value checked = field("checked");
      const auto checked_path = std::string(path) + ".checked";
      if (!checked.boolean(&output->checked)) {
        if (!object_keys_are(checked, {"item"}, checked_path, error) ||
            !read_string(checked.get("item"), &output->model_checked_field, checked_path + ".item",
                         kMaximumActionArgumentNameBytes, error, false)) return false;
        const auto *field_value = find_model_field(item_scope, output->model_checked_field);
        if (field_value == nullptr || field_value->value_type != PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL) {
          *error = checked_path + " requires a Boolean model field";
          return false;
        }
      }
    }
    if (!resolve_text_or_model_field(
            field("text"), options, parameters, item_scope, &output->text,
            &output->model_text_field, std::string(path) + ".text", error))
      return false;
    if (object_has(value, "action") &&
        !read_string(field("action"), &output->action,
                     std::string(path) + ".action", kMaximumActionBytes,
                     error, false))
      return false;
    if (output->type == NodeType::split_button) {
      if (!read_string(field("secondary_action"), &output->secondary_action,
                       std::string(path) + ".secondary_action", kMaximumActionBytes, error, false))
        return false;
      if (output->secondary_action == output->action) {
        *error = std::string(path) + ".secondary_action must differ from .action";
        return false;
      }
      output->style = PLAINROOT_UI_BUTTON_STYLE_RAISED;
    }
    if (object_has(value, "destination") &&
        !read_string(field("destination"), &output->destination,
                     std::string(path) + ".destination",
                     kMaximumActionBytes, error, false))
      return false;
    if (!output->destination.empty() && object_has(value, "arguments")) {
      *error = std::string(path) +
               ".arguments are valid only for host actions";
      return false;
    }
    output->has_text = true;
    if (object_has(value, "binding")) {
      if (!read_string(field("binding"), &output->binding,
                       std::string(path) + ".binding",
                       kMaximumBindingBytes, error, false))
        return false;
      if (item_scope != nullptr) {
        *error = std::string(path) +
                 " cannot use a shared binding inside a repeat template";
        return false;
      }
      if (!output->model_text_field.empty()) {
        *error = std::string(path) +
                 ".binding cannot be combined with model-backed button text";
        return false;
      }
    }
    if (object_has(value, "style")) {
      std::string style;
      if (!read_string(field("style"), &style,
                       std::string(path) + ".style", 32, error, false) ||
          !parse_button_style(style, &output->style)) {
        if (error->empty())
          *error = std::string(path) + ".style is unsupported";
        return false;
      }
    }
    if (object_has(value, "accessible_name") &&
        !resolve_text_or_model_field(
            field("accessible_name"), options, parameters, item_scope,
            &output->accessible_name, &output->model_accessible_name_field,
            std::string(path) + ".accessible_name", error))
      return false;
    if (output->accessible_name.empty() &&
        output->model_accessible_name_field.empty())
      output->accessible_name = output->text;
    if (output->type != NodeType::button && output->text.empty() && output->model_text_field.empty()) {
      *error = std::string(path) + ".text must not be empty";
      return false;
    }
    if (object_has(value, "arguments")) {
      const Value arguments = field("arguments");
      if (arguments.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
          arguments.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) {
        *error = std::string(path) + ".arguments must be an object";
        return false;
      }
      if (arguments.size() > kMaximumActionArguments) {
        *error = std::string(path) + ".arguments exceeds its entry limit";
        return false;
      }
      size_t argument_text_bytes = 0;
      output->action_arguments.reserve(arguments.size());
      for (size_t index = 0; index < arguments.size(); ++index) {
        const std::string_view argument_name = arguments.key_at(index);
        if (argument_name.size() > kMaximumActionArgumentNameBytes ||
            !valid_identifier(argument_name)) {
          *error = std::string(path) +
                   ".arguments contains an invalid argument name";
          return false;
        }
        const std::string argument_path = std::string(path) + ".arguments." +
                                          std::string(argument_name);
        const Value argument_value = resolve_parameter(
            arguments.get(argument_name), parameters, argument_path, error);
        if (!argument_value.valid()) return false;

        output->action_arguments.emplace_back();
        auto &argument = output->action_arguments.back();
        argument.name.assign(argument_name);
        if (object_has(argument_value, "key")) {
          if (!object_keys_are(argument_value, {"key"}, argument_path, error))
            return false;
          if (item_scope == nullptr) {
            *error = argument_path +
                     " uses an item key outside a repeat template";
            return false;
          }
          bool use_key = false;
          if (!argument_value.get("key").boolean(&use_key) || !use_key) {
            *error = argument_path + ".key must be true";
            return false;
          }
          argument.model_key = true;
          if (!set_model_action_argument_type(&argument, item_scope->key_type,
                                              error))
            return false;
          continue;
        }
        if (object_has(argument_value, "item")) {
          if (!object_keys_are(argument_value, {"item"}, argument_path,
                               error))
            return false;
          if (item_scope == nullptr) {
            *error = argument_path +
                     " uses an item field outside a repeat template";
            return false;
          }
          std::string field_name;
          if (!read_string(argument_value.get("item"), &field_name,
                           argument_path + ".item",
                           kMaximumActionArgumentNameBytes, error, false) ||
              !valid_identifier(field_name)) {
            if (error->empty())
              *error = argument_path + ".item must name a model field";
            return false;
          }
          const auto *model_field = find_model_field(item_scope, field_name);
          if (model_field == nullptr) {
            *error = argument_path + " refers to an unknown model field";
            return false;
          }
          argument.model_field = std::move(field_name);
          if (!set_model_action_argument_type(&argument,
                                              model_field->value_type, error))
            return false;
          continue;
        }
        switch (argument_value.type()) {
          case PLAINROOT_CONFIG_VALUE_STRING: {
            const auto text = argument_value.string();
            if (text.size() > kMaximumActionArgumentTextBytes ||
                !valid_utf8(text) ||
                argument_text_bytes >
                    kMaximumActionArgumentTextBytes - text.size()) {
              *error = argument_path + " exceeds its text limit";
              return false;
            }
            argument_text_bytes += text.size();
            argument.value = std::string(text);
            break;
          }
          case PLAINROOT_CONFIG_VALUE_BOOLEAN: {
            bool boolean = false;
            if (!argument_value.boolean(&boolean)) {
              *error = argument_path + " must be a boolean";
              return false;
            }
            argument.value = boolean;
            break;
          }
          case PLAINROOT_CONFIG_VALUE_INTEGER: {
            int64_t integer = 0;
            if (!argument_value.integer(&integer)) {
              *error = argument_path + " must be a signed integer";
              return false;
            }
            argument.value = integer;
            break;
          }
          case PLAINROOT_CONFIG_VALUE_NUMBER: {
            double number = 0.0;
            if (!argument_value.number(&number) || !std::isfinite(number)) {
              *error = argument_path + " must be a finite number";
              return false;
            }
            argument.value = number;
            break;
          }
          default:
            *error = argument_path +
                     " must be a text, boolean, integer, or number literal";
            return false;
        }
      }
    }
  }
  const bool requires_icon = output->type == NodeType::icon || output->type == NodeType::icon_button ||
      output->type == NodeType::toggle_icon_button ||
      output->type == NodeType::fab;
  if ((requires_icon || object_has(value, "icon")) &&
      !read_bundled_icon(field("icon"), &output->icon, std::string(path) + ".icon", error)) return false;
  if (output->type == NodeType::fab && object_has(value, "size")) {
    std::string size;
    if (!read_string(field("size"), &size, std::string(path) + ".size", 16, error, false)) return false;
    if (size == "large") output->fab_size = PLAINROOT_UI_FAB_SIZE_LARGE;
    else if (size != "standard") {
      *error = std::string(path) + ".size must be standard or large";
      return false;
    }
  }
  const auto attachment_text = [&](Value object, std::string_view field_name,
                                   std::string_view group, std::string* target, bool multiline = false) {
    const auto text_path = std::string(path) + "." + std::string(group) + "." + std::string(field_name);
    if (!resolve_text(object.get(field_name), options, target, text_path, error)) return false;
    if (target->find_first_not_of(" \n") == std::string::npos ||
        std::ranges::any_of(*target, [multiline](unsigned char byte) {
          return (byte < 0x20 && !(multiline && byte == '\n')) || byte == 0x7f;
        })) {
      *error = text_path + (multiline ? " must contain text and may include line breaks"
                                    : " must contain a single line of text");
      return false;
    }
    return true;
  };
  if (object_has(value, "tooltip")) {
    const Value tooltip = field("tooltip");
    if (!object_keys_are(tooltip, {"text", "supporting_text"}, std::string(path) + ".tooltip", error) ||
        !attachment_text(tooltip, "text", "tooltip", &output->tooltip_text) ||
        (object_has(tooltip, "supporting_text") &&
         !attachment_text(tooltip, "supporting_text", "tooltip", &output->tooltip_details, true)))
      return false;
  }
  if (object_has(value, "badge")) {
    const Value badge = field("badge");
    if (!object_keys_are(badge, {"label", "description"}, std::string(path) + ".badge", error) ||
        !attachment_text(badge, "description", "badge", &output->badge_description) ||
        (object_has(badge, "label") && !attachment_text(badge, "label", "badge", &output->badge_label)))
      return false;
  }
  return true;
}

template<class Visit>
bool visit_menu_actions(const std::vector<MenuEntry>& entries, const Visit& visit) {
  for (const auto& entry : entries) {
    if (entry.type == MenuEntryType::command && !visit(entry.action)) return false;
    if (entry.type == MenuEntryType::submenu && !visit_menu_actions(entry.children, visit)) return false;
  }
  return true;
}

template<class Visit>
bool visit_chrome_actions(const Node& node, const Visit& visit) {
  if (const auto* menu = std::get_if<std::vector<MenuEntry>>(&node.chrome))
    return visit_menu_actions(*menu, visit);
  if (const auto* bar = std::get_if<AppBar>(&node.chrome)) {
    const auto visit_bar_action = [&](const BarAction& entry) {
      return entry.menu ? visit_menu_actions(*entry.menu, visit) : visit(entry.action);
    };
    return (!bar->leading || visit_bar_action(*bar->leading)) &&
        std::ranges::all_of(bar->trailing, visit_bar_action);
  }
  return true;
}

bool validate_action_nodes(
    Node *node,
    const std::vector<plainroot_toolkit_lua_action_definition> &definitions,
    const std::vector<plainroot_toolkit_lua_route_definition> &routes,
    bool has_action_event, bool has_route_callback, std::string *error) {
  const auto validate_plain_action = [&](const std::string& action, std::string_view source) {
    const auto* definition = find_action_definition(definitions, action);
    if (definition == nullptr && (has_action_event || !definitions.empty())) {
      *error = std::string(source) + " action '" + action + "' is not registered by the host";
      return false;
    }
    if (definition != nullptr && !definition->arguments.empty()) {
      *error = std::string(source) + " action '" + action + "' must take no arguments";
      return false;
    }
    return true;
  };
  if (node->type == NodeType::link && !validate_plain_action(node->action, "link"))
    return false;
  for (const auto& span : node->spans)
    if (!span.action.empty() && !validate_plain_action(span.action, "link"))
      return false;
  if (node->type == NodeType::navigation_drawer)
    for (const auto& option : node->options)
      if (!validate_plain_action(option.action, "navigation drawer")) return false;
  if (!visit_chrome_actions(*node, [&](const auto& action) {
        return validate_plain_action(action, "app bar or menu");
      })) return false;
  if (is_action_button(node->type) && !node->destination.empty()) {
    if (find_route_definition(routes, node->destination) == nullptr) {
      *error = "button destination '" + node->destination +
               "' is not registered by the host";
      return false;
    }
    if (!has_route_callback) {
      *error = "button destination requires the host route callback";
      return false;
    }
  }
  if ((is_action_button(node->type) && node->destination.empty()) ||
      (is_field_variant(node->type) && !node->action.empty())) {
    const std::string source = is_action_button(node->type) ? "button action" : "field submit action";
    const auto *definition = find_action_definition(definitions, node->action);
    if (!definitions.empty() && definition == nullptr) {
      *error =
          source + " '" + node->action + "' is not registered by the host";
      return false;
    }
    if (has_action_event && definition == nullptr) {
      *error =
          source + " '" + node->action + "' has no typed host definition";
      return false;
    }
    if (definition == nullptr) {
      if (!node->action_arguments.empty()) {
        *error = "button action arguments require a typed host definition";
        return false;
      }
    } else {
      if (definition->arguments.size() != node->action_arguments.size()) {
        *error = source + " '" + node->action +
                 "' does not provide exactly its registered arguments";
        return false;
      }
      std::vector<ActionArgumentLiteral> typed_arguments;
      typed_arguments.reserve(definition->arguments.size());
      for (const auto &expected : definition->arguments) {
        const auto supplied = std::find_if(
            node->action_arguments.begin(), node->action_arguments.end(),
            [&expected](const auto &argument) {
              return argument.name == expected.name;
            });
        if (supplied == node->action_arguments.end()) {
          *error = "button action '" + node->action +
                   "' is missing argument '" + expected.name + "'";
          return false;
        }

        ActionArgumentLiteral argument;
        argument.name = expected.name;
        argument.value_type = expected.value_type;
        if (!supplied->model_field.empty() || supplied->model_key) {
          if (supplied->value_type != expected.value_type) {
            *error = "button action argument '" + expected.name +
                     "' model value type does not match the host definition";
            return false;
          }
          argument.model_field = supplied->model_field;
          argument.model_key = supplied->model_key;
          argument.value = supplied->value;
          typed_arguments.push_back(std::move(argument));
          continue;
        }
        switch (expected.value_type) {
        case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT: {
          const auto *text = std::get_if<std::string>(&supplied->value);
          if (text == nullptr) {
            *error =
                "button action argument '" + expected.name + "' must be text";
            return false;
          }
          argument.value = *text;
          break;
        }
        case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL: {
          const auto *boolean = std::get_if<bool>(&supplied->value);
          if (boolean == nullptr) {
            *error = "button action argument '" + expected.name +
                     "' must be boolean";
            return false;
          }
          argument.value = *boolean;
          break;
        }
        case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64: {
          const auto *integer = std::get_if<int64_t>(&supplied->value);
          if (integer == nullptr) {
            *error = "button action argument '" + expected.name +
                     "' must be a signed integer";
            return false;
          }
          argument.value = *integer;
          break;
        }
        case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64: {
          const auto *integer = std::get_if<int64_t>(&supplied->value);
          if (integer == nullptr || *integer < 0) {
            *error = "button action argument '" + expected.name +
                     "' must be a nonnegative integer";
            return false;
          }
          argument.value = static_cast<uint64_t>(*integer);
          break;
        }
        case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64: {
          if (const auto *number = std::get_if<double>(&supplied->value)) {
            argument.value = *number;
          } else if (const auto *integer =
                         std::get_if<int64_t>(&supplied->value)) {
            argument.value = static_cast<double>(*integer);
          } else {
            *error = "button action argument '" + expected.name +
                     "' must be a number";
            return false;
          }
          break;
        }
        default:
          *error = "host action definition uses an unsupported argument type";
          return false;
        }
        typed_arguments.push_back(std::move(argument));
      }
      node->action_arguments = std::move(typed_arguments);
    }
    if (!has_action_event && !node->action_arguments.empty()) {
      *error = "typed button arguments require the host action-event callback";
      return false;
    }
  }
  if (!node->secondary_action.empty()) {
    const auto *definition = find_action_definition(definitions, node->secondary_action);
    if (definition == nullptr && (!definitions.empty() || has_action_event)) {
      *error = "split button secondary action '" + node->secondary_action + "' is not registered by the host";
      return false;
    }
    if (definition != nullptr && !definition->arguments.empty()) {
      *error = "split button secondary action '" + node->secondary_action + "' must take no arguments";
      return false;
    }
  }
  for (auto &child : node->children)
    if (!validate_action_nodes(&child, definitions, routes, has_action_event,
                               has_route_callback, error))
      return false;
  return true;
}

bool apply_model_item(Node *node, const std::string &row_id, const ModelCollection &collection,
                      const ModelItem &item, size_t *expanded_model_bytes,
                      std::string *error) {
  const auto value_for = [&](const std::string &name) -> const ModelScalar& {
    return item.fields[find_model_field(&collection, name) - collection.fields.data()];
  };
  if (!node->visible_field.empty()) node->row_visible = std::get<bool>(value_for(node->visible_field));
  if (!node->enabled_field.empty()) node->row_enabled = std::get<bool>(value_for(node->enabled_field));
  if (node->row_field) {
    auto &field = *node->row_field;
    const auto &value = value_for(field.name);
    const auto *text_key = std::get_if<std::string>(&item.key);
    if (!charge_expanded_model(expanded_model_bytes, 2 * row_id.size() + collection.name.size() +
          field.name.size() + (text_key ? text_key->size() : 0), error)) return false;
    field.row_id = row_id;
    field.collection = collection.name;
    field.key = item.key;
    // Authored binding names cannot contain a NUL. Length-prefixed parts
    // distinguish even text keys that contain punctuation from the template path.
    node->binding.assign(1, '\0');
    node->binding += row_id;
    append_node_signature_part(&node->binding, field.name);
    if (auto text = std::get_if<std::string>(&value)) {
      if (text->size() > node->maximum_bytes ||
          (is_field_variant(node->type) && text->find_first_of("\r\n\t") != std::string::npos)) {
        *error = "row text is incompatible with the field's input limits";
        return false;
      }
      if (!charge_expanded_model(expanded_model_bytes, text->size(), error)) return false;
      node->text = *text;
    } else if (auto checked = std::get_if<bool>(&value)) {
      node->checked = *checked;
    } else {
      const auto step_is_integral = [](double value) { return std::trunc(value) == value; };
      constexpr double exact_integer_limit = 9007199254740991.0;
      const bool integer = field.type != PLAINROOT_TOOLKIT_MODEL_VALUE_F64;
      if (integer && (node->minimum < -exact_integer_limit || node->maximum > exact_integer_limit ||
          (field.type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64 && node->minimum < 0) ||
          !step_is_integral(node->minimum) || !step_is_integral(node->maximum) ||
          (!is_selection_control(node->type) && (node->step < 1 || !step_is_integral(node->step))))) {
        *error = "integer row bindings require an exactly representable integer range and step";
        return false;
      }
      node->number_value = field.type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64 ? double(std::get<int64_t>(value)) :
          field.type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64 ? double(std::get<uint64_t>(value)) : std::get<double>(value);
      if (node->number_value < node->minimum || node->number_value > node->maximum ||
          (is_selection_control(node->type) && std::ranges::none_of(node->options,
              [&](const auto &option) { return option.value == node->number_value; }))) {
        *error = "row numeric value is outside the control range or selection options";
        return false;
      }
    }
  }
  for (const auto& span : node->spans)
    if (!charge_expanded_model(expanded_model_bytes,
            span.id.size() + span.text.size() + span.action.size(), error))
      return false;
  if (!node->model_text_field.empty()) {
    const auto field = std::find_if(
        collection.fields.begin(), collection.fields.end(),
        [node](const auto &candidate) {
          return candidate.name == node->model_text_field;
        });
    if (field == collection.fields.end()) {
      *error = "repeat template refers to an unavailable model text field";
      return false;
    }
    const size_t index = static_cast<size_t>(field - collection.fields.begin());
    const auto *text = std::get_if<std::string>(&item.fields[index]);
    if (text == nullptr) {
      *error = "repeat template text field has a mismatched value type";
      return false;
    }
    if (!charge_expanded_model(expanded_model_bytes, text->size(), error))
      return false;
    node->text = *text;
    node->model_text_field.clear();
  }
  if (!node->model_accessible_name_field.empty()) {
    const auto field = std::find_if(
        collection.fields.begin(), collection.fields.end(),
        [node](const auto &candidate) {
          return candidate.name == node->model_accessible_name_field;
        });
    if (field == collection.fields.end()) {
      *error = "repeat template refers to an unavailable accessible name field";
      return false;
    }
    const size_t index = static_cast<size_t>(field - collection.fields.begin());
    const auto *name = std::get_if<std::string>(&item.fields[index]);
    if (name == nullptr || name->empty()) {
      *error = "repeat template accessible name must be nonempty text";
      return false;
    }
    if (!charge_expanded_model(expanded_model_bytes, name->size(), error))
      return false;
    node->accessible_name = *name;
    node->model_accessible_name_field.clear();
  }
  if (!node->model_checked_field.empty()) {
    const auto *field = find_model_field(&collection, node->model_checked_field);
    if (field == nullptr) return false;
    const auto *checked = std::get_if<bool>(&item.fields[static_cast<size_t>(field - collection.fields.data())]);
    if (checked == nullptr) return false;
    node->checked = *checked;
    node->model_checked_field.clear();
  }
  for (auto &argument : node->action_arguments) {
    if (argument.model_key) {
      if (const auto *text_key = std::get_if<std::string>(&item.key);
          text_key != nullptr &&
          !charge_expanded_model(expanded_model_bytes, text_key->size(), error))
        return false;
      argument.value = item.key;
      argument.model_key = false;
      continue;
    }
    if (argument.model_field.empty()) continue;
    const auto field = std::find_if(
        collection.fields.begin(), collection.fields.end(),
        [&argument](const auto &candidate) {
          return candidate.name == argument.model_field;
        });
    if (field == collection.fields.end() ||
        action_type_for_model_type(field->value_type) != argument.value_type) {
      *error = "repeat action argument refers to a mismatched model field";
      return false;
    }
    const size_t index = static_cast<size_t>(field - collection.fields.begin());
    if (const auto *text_value =
            std::get_if<std::string>(&item.fields[index]);
        text_value != nullptr &&
        !charge_expanded_model(expanded_model_bytes, text_value->size(), error))
      return false;
    argument.value = item.fields[index];
    argument.model_field.clear();
  }
  if ((is_action_button(node->type) || node->type == NodeType::label) &&
      node->accessible_name.empty()) {
    if (!charge_expanded_model(expanded_model_bytes, node->text.size(), error))
      return false;
    node->accessible_name = node->text;
  }
  for (auto &child : node->children)
    if (!apply_model_item(&child, row_id, collection, item, expanded_model_bytes,
                          error))
      return false;
  return true;
}

bool expand_repeats(Node *node,
                    const std::vector<ModelCollection> &collections,
                    uint32_t maximum_nodes, uint32_t *expanded_nodes,
                    size_t *expanded_model_bytes,
                    std::unordered_map<std::string, std::string> *templates,
                    std::string *error) {
  if (node->type == NodeType::repeat) {
    if (++*expanded_nodes > maximum_nodes) {
      *error = "expanded repeat templates exceed the maximum widget count";
      return false;
    }
    const auto *collection = find_model_collection(collections,
                                                   node->model_collection);
    if (collection == nullptr || node->children.size() != 1) {
      *error = "repeat node has no valid model collection or template";
      return false;
    }
    Node template_node = std::move(node->children.front());
    const std::string template_signature = node_signature(template_node);
    if (!templates->emplace(node->repeat_id, template_signature).second) {
      *error = "repeat template identifiers must be unique within a view";
      return false;
    }
    std::vector<Node> expanded_rows;
    expanded_rows.reserve(collection->items.size());
    for (size_t item_index = 0; item_index < collection->items.size();
         ++item_index) {
      const auto &item = collection->items[item_index];
      if (!charge_expanded_node_copy(template_node, expanded_model_bytes,
                                     error))
        return false;
      expanded_rows.push_back(template_node);
      auto &row = expanded_rows.back();
      std::string row_id;
      append_node_signature_part(&row_id, node->repeat_id);
      append_node_signature_part(&row_id, collection->name);
      append_node_signature_scalar(&row_id, item.key);
      if (!apply_model_item(&row, row_id, *collection, item, expanded_model_bytes,
                            error))
        return false;
      if (!charge_expanded_model(expanded_model_bytes,
                                 collection->name.size(), error))
        return false;
      row.model_collection = collection->name;
      if (!charge_expanded_model(expanded_model_bytes,
                                 node->repeat_id.size(), error))
        return false;
      row.model_repeat_id = node->repeat_id;
      if (const auto *text_key = std::get_if<std::string>(&item.key);
          text_key != nullptr &&
          !charge_expanded_model(expanded_model_bytes, text_key->size(), error))
        return false;
      row.model_key = item.key;
      row.model_item_index = item_index;
      if (!expand_repeats(&row, collections, maximum_nodes,
                          expanded_nodes, expanded_model_bytes, templates,
                          error))
        return false;
    }
    node->type = NodeType::column;
    node->children = std::move(expanded_rows);
    node->model_collection.clear();
    return true;
  }

  if (++*expanded_nodes > maximum_nodes) {
    *error = "expanded view exceeds the maximum widget count";
    return false;
  }
  for (auto &child : node->children)
    if (!expand_repeats(&child, collections, maximum_nodes,
                        expanded_nodes, expanded_model_bytes, templates,
                        error))
      return false;
  return true;
}

struct WidgetGuard {
  plainroot_ui_widget *widget = nullptr;
  WidgetGuard() = default;
  explicit WidgetGuard(plainroot_ui_widget *value) : widget(value) {}
  WidgetGuard(const WidgetGuard &) = delete;
  WidgetGuard &operator=(const WidgetGuard &) = delete;
  WidgetGuard(WidgetGuard &&other) noexcept
      : widget(std::exchange(other.widget, nullptr)) {}
  WidgetGuard &operator=(WidgetGuard &&other) noexcept {
    if (this == &other) return *this;
    if (widget != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(widget);
    widget = std::exchange(other.widget, nullptr);
    return *this;
  }
  ~WidgetGuard() {
    if (widget != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(widget);
  }
  plainroot_ui_widget *release() noexcept {
    return std::exchange(widget, nullptr);
  }
};

struct ActionCompletionPayload {
  plainroot_toolkit_lua_action_request *request = nullptr;
  uint32_t status = PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE;
  std::string message;
};

void log_lua_diagnostic(plainroot_log_level_v1 level, const char *message,
                        const char *field_key,
                        uint64_t field_value) noexcept {
  if (!plainroot_log_should_write_v1(level)) return;
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = field_key;
  field.type = PLAINROOT_LOG_VALUE_UINT64;
  field.value.uint64_value = field_value;
  (void)plainroot_log_write_v1(level, "toolkit-lua", message, &field, 1);
}

void log_lua_command_outcome(uint32_t status) noexcept {
  if (status == PLAINROOT_TOOLKIT_LUA_COMMAND_VALIDATION_REJECTED) {
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_DEBUG,
                       "Lua host command was rejected by validation.",
                       "result", status);
  } else if (status == PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE) {
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                       "Lua host command failed.", "result", status);
  }
}

void action_completion_destroy(void *user_data) {
  auto *payload = static_cast<ActionCompletionPayload *>(user_data);
  if (payload == nullptr) return;
  plainroot_toolkit_lua_action_request_release_v1(payload->request);
  delete payload;
}

void action_completion_dispatch(void *user_data) {
  auto *payload = static_cast<ActionCompletionPayload *>(user_data);
  if (payload == nullptr || payload->request == nullptr ||
      payload->request->lifetime == nullptr)
    return;
  auto *view = payload->request->lifetime->view.load(std::memory_order_acquire);
  if (view == nullptr || view->action_result == nullptr) return;
  log_lua_command_outcome(payload->status);
  try {
    view->action_result(view->user_data, payload->request->action_id.data(),
                        static_cast<uint32_t>(
                            payload->request->action_id.size()),
                        payload->request->id, payload->status,
                        payload->message.data(),
                        static_cast<uint32_t>(payload->message.size()));
  } catch (...) {
    // Never propagate exceptions across the public callback boundary.
  }
}

bool valid_command_status(uint32_t status, bool allow_pending) noexcept {
  return status >= PLAINROOT_TOOLKIT_LUA_COMMAND_SUCCESS &&
         status <= (allow_pending ? PLAINROOT_TOOLKIT_LUA_COMMAND_PENDING
                                  : PLAINROOT_TOOLKIT_LUA_COMMAND_CANCELLED);
}

void dispatch_action(void *user_data, plainroot_ui_widget *) {
  auto *binding = static_cast<plainroot_toolkit_lua_action_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr)
    return;
  try {
    auto *view = binding->view;
    if (!binding->destination.empty()) {
      if (view->route != nullptr)
        view->route(view->user_data, binding->destination.data(),
                    static_cast<uint32_t>(binding->destination.size()));
    } else if (view->action_event != nullptr ||
               view->action_event_v2 != nullptr) {
      std::vector<plainroot_toolkit_lua_action_argument_v1> arguments;
      arguments.reserve(binding->arguments.size());
      for (const auto &source : binding->arguments) {
        plainroot_toolkit_lua_action_argument_v1 argument{};
        argument.struct_size = sizeof(argument);
        argument.value_type = source.value_type;
        argument.name_utf8 = source.name.data();
        argument.name_length = static_cast<uint32_t>(source.name.size());
        switch (source.value_type) {
          case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_TEXT: {
            const auto &text = std::get<std::string>(source.value);
            argument.value.text.data = text.data();
            argument.value.text.size = static_cast<uint32_t>(text.size());
            break;
          }
          case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_BOOL:
            argument.value.boolean = std::get<bool>(source.value) ? 1U : 0U;
            break;
          case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_I64:
            argument.value.i64 = std::get<int64_t>(source.value);
            break;
          case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64:
            argument.value.u64 = std::get<uint64_t>(source.value);
            break;
          case PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_F64:
            argument.value.f64 = std::get<double>(source.value);
            break;
          default:
            return;
        }
        arguments.push_back(argument);
      }
      plainroot_toolkit_lua_action_event_v1 event{};
      event.struct_size = sizeof(event);
      event.action_id_utf8 = binding->action_id.data();
      event.action_id_length = static_cast<uint32_t>(binding->action_id.size());
      event.arguments = arguments.empty() ? nullptr : arguments.data();
      event.argument_count = static_cast<uint32_t>(arguments.size());
      if (view->action_event_v2 == nullptr) {
        view->action_event(view->user_data, &event);
      } else {
        auto *request = new plainroot_toolkit_lua_action_request();
        request->lifetime = view->lifetime;
        request->application = view->application;
        request->action_id = binding->action_id;
        request->id = next_action_request_id.fetch_add(
            1, std::memory_order_relaxed);
        if (request->id == 0)
          request->id = next_action_request_id.fetch_add(
              1, std::memory_order_relaxed);
        plainroot_toolkit_lua_action_response_v1 response{};
        response.struct_size = sizeof(response);
        response.status = PLAINROOT_TOOLKIT_LUA_COMMAND_SUCCESS;
        try {
          view->action_event_v2(view->user_data, &event, request, &response);
        } catch (...) {
          response.status = PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE;
          response.message_utf8 = "The action failed.";
          response.message_length =
              static_cast<uint32_t>(sizeof("The action failed.") - 1);
        }
        std::string message;
        const bool valid_message =
            response.message_length <= kMaximumTextBytes &&
            (response.message_length == 0 || response.message_utf8 != nullptr) &&
            (response.message_utf8 == nullptr ||
             valid_utf8(std::string_view(response.message_utf8,
                                         response.message_length)));
        if (response.struct_size < sizeof(response) ||
            !valid_command_status(response.status, true) || !valid_message) {
          response.status = PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE;
          response.message_utf8 = "The action returned an invalid result.";
          response.message_length = static_cast<uint32_t>(
              sizeof("The action returned an invalid result.") - 1);
        }
        if (response.message_length != 0)
          message.assign(response.message_utf8, response.message_length);
        if (response.status == PLAINROOT_TOOLKIT_LUA_COMMAND_PENDING &&
            (view->application == nullptr || view->action_result == nullptr)) {
          response.status = PLAINROOT_TOOLKIT_LUA_COMMAND_OPERATIONAL_FAILURE;
          message = "Pending actions require an application result callback.";
        }
        if (response.status != PLAINROOT_TOOLKIT_LUA_COMMAND_PENDING)
          request->completed.store(true, std::memory_order_release);
        log_lua_command_outcome(response.status);
        if (view->action_result != nullptr) {
          try {
            view->action_result(
                view->user_data, binding->action_id.data(),
                static_cast<uint32_t>(binding->action_id.size()),
                response.status == PLAINROOT_TOOLKIT_LUA_COMMAND_PENDING
                    ? request->id : 0,
                response.status,
                message.data(), static_cast<uint32_t>(message.size()));
          } catch (...) {
            // Result observers must not interrupt widget dispatch.
          }
        }
        plainroot_toolkit_lua_action_request_release_v1(request);
      }
    } else if (view->action != nullptr) {
      view->action(view->user_data, binding->action_id.data(),
                   static_cast<uint32_t>(binding->action_id.size()));
    }
  } catch (...) {
    // Never propagate exceptions across the public callback boundary.
  }
}

void dispatch_secondary_action(void *user_data, plainroot_ui_widget *widget) {
  auto *binding = static_cast<plainroot_toolkit_lua_action_binding *>(user_data);
  dispatch_action(binding->secondary, widget);
}

void dispatch_link(void* user_data, const char*, uint32_t) {
  dispatch_action(user_data, nullptr);
}

void dispatch_drawer(void* user_data, plainroot_ui_widget* widget) {
  const auto& binding = *static_cast<plainroot_toolkit_lua_action_binding*>(user_data);
  int32_t value = 0;
  uint32_t selected = 0;
  if (binding.widget != widget ||
      plainroot_ui_navigation_drawer_get_value_v1(widget, &value, &selected) != PLAINROOT_UI_RESULT_OK ||
      !selected) return;
  const auto action = std::ranges::find_if(binding.drawer_actions,
      [value](const auto& choice) { return choice.first == value; });
  if (action != binding.drawer_actions.end()) dispatch_action(action->second, widget);
}

plainroot_toolkit_lua_action_binding* register_link(
    plainroot_toolkit_lua_view* view, const std::string& action) {
  auto binding = std::make_unique<plainroot_toolkit_lua_action_binding>();
  binding->view = view;
  binding->action_id = action;
  auto* pointer = binding.get();
  view->actions.push_back(std::move(binding));
  return pointer;
}

bool menu_has_actions(const std::vector<MenuEntry>& entries) {
  return std::ranges::any_of(entries, [](const MenuEntry& entry) {
    return entry.enabled && (entry.type == MenuEntryType::command ||
        (entry.type == MenuEntryType::submenu && menu_has_actions(entry.children)));
  });
}

WidgetGuard build_action_menu(plainroot_toolkit_lua_view* view, const std::vector<MenuEntry>& entries) {
  WidgetGuard menu{plainroot_ui_menu_create_v1(view->context, nullptr, 0)};
  if (!menu.widget) return {};
  for (const auto& entry : entries) {
    auto* binding = entry.type == MenuEntryType::command ? register_link(view, entry.action) : nullptr;
    WidgetGuard item{entry.type == MenuEntryType::separator
        ? plainroot_ui_menu_separator_create_v1(view->context, 0)
        : plainroot_ui_menu_item_create_v1(view->context, entry.label.data(), static_cast<uint32_t>(entry.label.size()),
              0, binding ? dispatch_action : nullptr, binding)};
    if (!item.widget || plainroot_ui_widget_add_child_v1(menu.widget, item.widget) != PLAINROOT_UI_RESULT_OK)
      return {};
    auto* widget = item.release();
    if (binding) binding->widget = widget;
    if (entry.type == MenuEntryType::separator) continue;
    const bool enabled = entry.enabled &&
        (entry.type != MenuEntryType::submenu || menu_has_actions(entry.children));
    if (plainroot_ui_widget_set_enabled_v1(widget, enabled) != PLAINROOT_UI_RESULT_OK) return {};
    if (entry.type == MenuEntryType::submenu) {
      auto submenu = build_action_menu(view, entry.children);
      if (!submenu.widget ||
          plainroot_ui_menu_item_set_submenu_v1(widget, submenu.widget) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_menu_set_owner_v1(submenu.widget, menu.widget) != PLAINROOT_UI_RESULT_OK) return {};
      (void)submenu.release();
    }
  }
  return menu;
}

void toggle_action_menu(void* data, plainroot_ui_widget* trigger) {
  auto* menu = static_cast<plainroot_ui_widget*>(data);
  uint32_t open = 0;
  if (plainroot_ui_menu_get_open_v1(menu, &open) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_menu_set_anchor_v1(menu, trigger) == PLAINROOT_UI_RESULT_OK)
    (void)plainroot_ui_menu_set_open_v1(menu, open == 0);
}

bool attach_action_menu(WidgetGuard& menu, plainroot_ui_widget* anchor, std::string_view name) {
  if (!anchor || !menu.widget ||
      plainroot_ui_widget_set_accessible_name_v1(menu.widget, name.data(), static_cast<uint32_t>(name.size())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_anchor_v1(menu.widget, anchor) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_menu_set_owner_v1(menu.widget, anchor) != PLAINROOT_UI_RESULT_OK)
    return false;
  (void)menu.release();
  return true;
}

WidgetGuard build_menu_button(plainroot_toolkit_lua_view* view, const Node& node) {
  const auto& entries = std::get<std::vector<MenuEntry>>(node.chrome);
  auto menu = build_action_menu(view, entries);
  if (!menu.widget) return {};
  const auto length = static_cast<uint32_t>(node.text.size());
  WidgetGuard button{node.icon == 0
      ? plainroot_ui_button_create_v1(view->context, node.text.data(), length, node.flex, toggle_action_menu, menu.widget)
      : plainroot_ui_icon_button_create_v1(view->context, node.icon, node.text.data(), length,
            node.flex, toggle_action_menu, menu.widget)};
  if (!button.widget ||
      plainroot_ui_widget_set_enabled_v1(button.widget, menu_has_actions(entries)) != PLAINROOT_UI_RESULT_OK ||
      (node.icon != 0 && plainroot_ui_widget_set_tooltip_v1(button.widget, node.text.data(), length) !=
          PLAINROOT_UI_RESULT_OK) || !attach_action_menu(menu, button.widget, node.text)) return {};
  return button;
}

WidgetGuard build_app_bar(plainroot_toolkit_lua_view* view, const Node& node) {
  const auto& bar = std::get<AppBar>(node.chrome);
  const plainroot_toolkit_app_bar_options_v1 options{
      sizeof(options), node.text.data(), static_cast<uint32_t>(node.text.size()), nullptr, 0};
  plainroot_toolkit_app_bar* raw = nullptr;
  if (plainroot_toolkit_app_bar_create_v1(view->context, &options, &raw) != PLAINROOT_TOOLKIT_RESULT_OK) return {};
  const auto handle = std::unique_ptr<plainroot_toolkit_app_bar, decltype(&plainroot_toolkit_app_bar_destroy)>(
      raw, plainroot_toolkit_app_bar_destroy);
  WidgetGuard root{plainroot_toolkit_app_bar_get_widget_v1(raw)};
  struct Action {
    WidgetGuard menu;
    plainroot_toolkit_lua_action_binding* binding = nullptr;
  };
  std::array<Action, 3> actions;
  const auto describe = [&](const BarAction& source, Action& storage, plainroot_toolkit_app_bar_action_v2& result) {
    result = {sizeof(result), source.id, source.icon, source.label.data(), static_cast<uint32_t>(source.label.size()),
              source.enabled, dispatch_action, nullptr};
    if (source.menu) {
      storage.menu = build_action_menu(view, *source.menu);
      if (!storage.menu.widget) return false;
      result.enabled = source.enabled && menu_has_actions(*source.menu);
      result.activated = toggle_action_menu;
      result.user_data = storage.menu.widget;
    } else {
      storage.binding = register_link(view, source.action);
      result.user_data = storage.binding;
    }
    return true;
  };
  plainroot_toolkit_app_bar_action_v2 leading{};
  std::array<plainroot_toolkit_app_bar_action_v2, 2> trailing;
  if (bar.leading && !describe(*bar.leading, actions[0], leading)) return {};
  for (size_t index = 0; index < bar.trailing.size(); ++index)
    if (!describe(bar.trailing[index], actions[index + 1], trailing[index])) return {};
  if (plainroot_toolkit_app_bar_set_actions_v2(raw, bar.leading ? &leading : nullptr, trailing.data(),
          static_cast<uint32_t>(bar.trailing.size())) != PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_ui_widget_set_flex_v1(root.widget, node.flex) != PLAINROOT_UI_RESULT_OK) return {};
  const auto attach = [&](const BarAction& source, Action& storage) {
    auto* anchor = plainroot_toolkit_app_bar_get_action_v1(raw, source.id);
    if (!anchor) return false;
    if (storage.binding) storage.binding->widget = anchor;
    return !storage.menu.widget || attach_action_menu(storage.menu, anchor, source.label);
  };
  if (bar.leading && !attach(*bar.leading, actions[0])) return {};
  for (size_t index = 0; index < bar.trailing.size(); ++index)
    if (!attach(bar.trailing[index], actions[index + 1])) return {};
  return root;
}

plainroot_toolkit_lua_binding *find_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->bindings.find(std::string(id));
  return found == view->bindings.end() ? nullptr : found->second.get();
}

plainroot_toolkit_lua_boolean_binding *find_boolean_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->boolean_bindings.find(std::string(id));
  return found == view->boolean_bindings.end() ? nullptr : found->second.get();
}

plainroot_toolkit_lua_number_binding *find_number_binding(
    plainroot_toolkit_lua_view *view, std::string_view id) {
  const auto found = view->number_bindings.find(std::string(id));
  return found == view->number_bindings.end() ? nullptr : found->second.get();
}

plainroot_toolkit_lua_form_field *find_form_field(
    plainroot_toolkit_lua_view *view, std::string_view binding_id) {
  const auto found = std::find_if(
      view->form_fields.begin(), view->form_fields.end(),
      [binding_id](const auto &field) {
        return field->binding_id == binding_id;
      });
  return found == view->form_fields.end() ? nullptr : found->get();
}

bool has_form_field(const plainroot_toolkit_lua_view *view,
                    std::string_view binding_id) {
  return view != nullptr &&
      std::any_of(view->form_fields.begin(), view->form_fields.end(),
                  [binding_id](const auto &field) {
                    return field != nullptr && field->binding_id == binding_id;
                  });
}

plainroot_state_result_v1 form_snapshot_field_by_name(
    const plainroot_state_form_snapshot *snapshot, std::string_view name,
    plainroot_state_form_field_v1 *output, size_t *output_index = nullptr) {
  if (snapshot == nullptr || output == nullptr)
    return PLAINROOT_STATE_INVALID_ARGUMENT;
  size_t field_count = 0;
  auto result =
      plainroot_state_form_snapshot_field_count_v1(snapshot, &field_count);
  if (result != PLAINROOT_STATE_OK) return result;
  for (size_t index = 0; index < field_count; ++index) {
    plainroot_state_form_field_v1 field{};
    field.struct_size = sizeof(field);
    result = plainroot_state_form_snapshot_field_v1(snapshot, index, &field);
    if (result != PLAINROOT_STATE_OK) return result;
    if (std::string_view(field.name, field.name_size) == name) {
      *output = field;
      if (output_index != nullptr) *output_index = index;
      return PLAINROOT_STATE_OK;
    }
  }
  return PLAINROOT_STATE_UNKNOWN_KEY;
}

bool merge_state_key(std::string &current, const Node &node,
                     std::string_view path, std::string *error) {
  if (node.state_key.empty())
    return true;
  if (current.empty()) {
    current = node.state_key;
    return true;
  }
  if (current == node.state_key)
    return true;
  *error = std::string(path) +
           " uses a different state_key for an existing binding";
  return false;
}

bool collect_form_fields(plainroot_toolkit_lua_view *view, const Node &node,
                         std::string_view path, std::string *error) {
  if (node.type == NodeType::form_field) {
    auto *binding = find_binding(view, node.binding);
    if (binding == nullptr) {
      *error = std::string(path) + " refers to a missing string binding";
      return false;
    }
    if (!binding->state_key_name.empty()) {
      *error = std::string(path) +
               " form drafts cannot share an external state binding";
      return false;
    }
    if (find_form_field(view, node.binding) != nullptr) {
      *error =
          std::string(path) + " repeats form binding '" + node.binding + "'";
      return false;
    }
    auto field = std::make_unique<plainroot_toolkit_lua_form_field>();
    field->binding_id = node.binding;
    field->rules = node.validation_rules;
    view->form_fields.push_back(std::move(field));
  }
  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path =
        std::string(path) + ".children[" + std::to_string(index + 1) + "]";
    if (!collect_form_fields(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

plainroot_toolkit_lua_result_v1
initialize_form_controller(plainroot_toolkit_lua_view *view,
                           std::string *error) {
  if (view->form_fields.empty())
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  try {
    if (view->form_controller != nullptr) {
      plainroot_state_form_snapshot *snapshot = nullptr;
      auto result = plainroot_state_form_snapshot_acquire_v1(
          view->form_controller.get(), &snapshot);
      if (result != PLAINROOT_STATE_OK) {
        *error = "unable to snapshot the supplied Lua form controller";
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      std::unique_ptr<plainroot_state_form_snapshot,
                      decltype(&plainroot_state_form_snapshot_release_v1)>
          snapshot_guard(snapshot,
                         &plainroot_state_form_snapshot_release_v1);
      size_t field_count = 0;
      result = plainroot_state_form_snapshot_field_count_v1(snapshot,
                                                            &field_count);
      if (result != PLAINROOT_STATE_OK ||
          field_count != view->form_fields.size()) {
        *error = "the supplied form controller fields must match the Lua view";
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      for (const auto &field : view->form_fields) {
        auto *binding = find_binding(view, field->binding_id);
        plainroot_state_form_field_v1 state_field{};
        state_field.struct_size = sizeof(state_field);
        result = form_snapshot_field_by_name(snapshot, field->binding_id,
                                             &state_field);
        if (binding == nullptr || result != PLAINROOT_STATE_OK) {
          *error = "the supplied form controller is missing Lua field '" +
                   field->binding_id + "'";
          return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
        }
        std::string baseline(state_field.baseline == nullptr
                                 ? "" : state_field.baseline,
                             state_field.baseline_size);
        std::string draft(state_field.draft == nullptr
                              ? "" : state_field.draft,
                          state_field.draft_size);
        binding->initial_value.swap(baseline);
        binding->value.swap(draft);
        binding->dirty = state_field.dirty != 0;
      }
      return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
    }

    std::vector<plainroot_state_form_field_definition_v1> definitions;
    definitions.reserve(view->form_fields.size());
    for (const auto &field : view->form_fields) {
      const auto *binding = find_binding(view, field->binding_id);
      if (binding == nullptr) {
        *error = "form field string binding is not available";
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
      }
      plainroot_state_form_field_definition_v1 definition{};
      definition.struct_size = sizeof(definition);
      definition.name = field->binding_id.data();
      definition.name_size = field->binding_id.size();
      definition.initial_value = binding->value.data();
      definition.initial_value_size = binding->value.size();
      definitions.push_back(definition);
    }
    plainroot_state_form *controller = nullptr;
    const auto result = plainroot_state_form_create_v1(
        definitions.data(), definitions.size(), nullptr, &controller);
    if (result != PLAINROOT_STATE_OK) {
      const char *name = plainroot_state_result_name_v1(result);
      *error = "unable to create Lua form state";
      if (name != nullptr)
        *error += ": " + std::string(name);
      return result == PLAINROOT_STATE_OUT_OF_MEMORY
                 ? PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY
                 : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    view->form_controller.reset(controller);
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    *error = "out of memory while creating Lua form state";
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  }
}

plainroot_ui_result_v1 set_bound_text(plainroot_ui_widget *widget,
                                      const char *text, uint32_t size) {
  const auto result = plainroot_ui_widget_set_text_v1(widget, text, size);
  return result == PLAINROOT_UI_RESULT_INVALID_ARGUMENT
      ? plainroot_ui_rich_text_set_plain_text_v1(widget, text, size) : result;
}

plainroot_toolkit_lua_result_v1 refresh_form_projection(
    plainroot_toolkit_lua_view *view, std::string *error) {
  if (view == nullptr || view->form_controller == nullptr ||
      view->form_fields.empty()) {
    *error = "toolkit Lua view does not declare form fields";
    return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
  }

  plainroot_state_form_snapshot *snapshot = nullptr;
  auto state_result = plainroot_state_form_snapshot_acquire_v1(
      view->form_controller.get(), &snapshot);
  if (state_result != PLAINROOT_STATE_OK) {
    *error = "unable to snapshot toolkit Lua form state";
    return state_result == PLAINROOT_STATE_OUT_OF_MEMORY
               ? PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY
               : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  std::unique_ptr<plainroot_state_form_snapshot,
                  decltype(&plainroot_state_form_snapshot_release_v1)>
      snapshot_guard(snapshot, &plainroot_state_form_snapshot_release_v1);

  struct Projection {
    plainroot_toolkit_lua_form_field *field = nullptr;
    plainroot_toolkit_lua_binding *binding = nullptr;
    std::string baseline;
    std::string draft;
    std::string old_draft;
    std::string message;
    bool dirty = false;
  };

  try {
    size_t field_count = 0;
    state_result = plainroot_state_form_snapshot_field_count_v1(
        snapshot, &field_count);
    if (state_result != PLAINROOT_STATE_OK ||
        field_count != view->form_fields.size()) {
      *error = "toolkit Lua form fields no longer match the form controller";
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }

    std::vector<Projection> projection;
    projection.reserve(view->form_fields.size());
    bool validation_attempted = false;
    for (const auto &field : view->form_fields) {
      Projection item;
      item.field = field.get();
      item.binding = find_binding(view, field->binding_id);
      plainroot_state_form_field_v1 state_field{};
      state_field.struct_size = sizeof(state_field);
      size_t state_field_index = 0;
      state_result = form_snapshot_field_by_name(
          snapshot, field->binding_id, &state_field, &state_field_index);
      if (item.binding == nullptr || state_result != PLAINROOT_STATE_OK) {
        *error = "toolkit Lua form controller is missing field '" +
                 field->binding_id + "'";
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      item.baseline.assign(state_field.baseline == nullptr
                               ? "" : state_field.baseline,
                           state_field.baseline_size);
      item.draft.assign(state_field.draft == nullptr ? "" : state_field.draft,
                        state_field.draft_size);
      item.old_draft = item.binding->value;
      item.dirty = state_field.dirty != 0;
      validation_attempted |=
          state_field.validation_state != PLAINROOT_STATE_FORM_UNVALIDATED;
      if (state_field.diagnostic_count != 0) {
        plainroot_state_form_diagnostic_v1 diagnostic{};
        diagnostic.struct_size = sizeof(diagnostic);
        state_result = plainroot_state_form_snapshot_diagnostic_v1(
            snapshot, state_field_index, 0, &diagnostic);
        if (state_result != PLAINROOT_STATE_OK) {
          *error = "unable to read toolkit Lua form feedback";
          return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
        }
        item.message.assign(diagnostic.message == nullptr
                                ? "" : diagnostic.message,
                            diagnostic.message_size);
      }
      projection.push_back(std::move(item));
    }

    size_t applied_bindings = 0;
    for (auto &item : projection) {
      for (auto *widget : item.binding->widgets) {
        if (set_bound_text(
                widget, item.draft.data(),
                static_cast<uint32_t>(item.draft.size())) ==
            PLAINROOT_UI_RESULT_OK)
          continue;
        for (size_t rollback = 0; rollback <= applied_bindings; ++rollback) {
          auto &previous = projection[rollback];
          for (auto *previous_widget : previous.binding->widgets)
            (void)set_bound_text(
                previous_widget, previous.old_draft.data(),
                static_cast<uint32_t>(previous.old_draft.size()));
        }
        *error = "unable to refresh toolkit Lua form widgets";
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
      ++applied_bindings;
    }

    for (auto &item : projection) {
      if (item.field->widget == nullptr ||
          plainroot_ui_form_field_set_error_v1(
              item.field->widget, item.message.data(),
              static_cast<uint32_t>(item.message.size())) ==
              PLAINROOT_UI_RESULT_OK)
        continue;
      for (auto &previous : projection)
        for (auto *widget : previous.binding->widgets)
          (void)set_bound_text(
              widget, previous.old_draft.data(),
              static_cast<uint32_t>(previous.old_draft.size()));
      *error = "unable to refresh toolkit Lua form feedback";
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }

    for (auto &item : projection) {
      item.binding->initial_value.swap(item.baseline);
      item.binding->value.swap(item.draft);
      item.binding->dirty = item.dirty;
    }
    view->validation_attempted = validation_attempted;
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    *error = "out of memory while refreshing toolkit Lua form";
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    *error = "unexpected error while refreshing toolkit Lua form";
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
}

plainroot_toolkit_lua_result_v1
set_form_draft(plainroot_toolkit_lua_view *view, std::string_view binding_id,
               std::string_view draft, bool mark_touched, std::string *error) {
  if (view == nullptr || view->form_controller == nullptr ||
      find_form_field(view, binding_id) == nullptr)
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  uint64_t generation = 0;
  const auto result = plainroot_state_form_set_draft_v1(
      view->form_controller.get(), binding_id.data(), binding_id.size(),
      draft.data(), draft.size(), mark_touched ? 1U : 0U, &generation);
  if (result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED)
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  const char *name = plainroot_state_result_name_v1(result);
  *error = "unable to update Lua form draft";
  if (name != nullptr)
    *error += ": " + std::string(name);
  return result == PLAINROOT_STATE_OUT_OF_MEMORY
             ? PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY
             : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
}

plainroot_validation_result_v1 evaluate_text_rule(
    const TextRule &rule, std::string_view value, std::string_view field,
    bool *valid) noexcept {
  if (valid == nullptr) return PLAINROOT_VALIDATION_INVALID_ARGUMENT;
  *valid = false;
  plainroot::validation::Report report;
  plainroot::validation::ReportOptions report_options;
  report_options.maximum_issues = 1;
  report_options.maximum_parameters_per_issue = 4;
  report_options.maximum_text_bytes = 4096;
  auto result = plainroot::validation::Report::create(report, report_options);
  if (result != PLAINROOT_VALIDATION_OK) return result;

  plainroot::validation::TextOptions text_options;
  text_options.maximum_input_bytes = kMaximumTextBytes;
  switch (rule.type) {
    case TextRuleType::required:
      result = plainroot::validation::RequiredTextValidator{}.validate(
          value, report, field, text_options);
      break;
    case TextRuleType::nonblank:
      result = plainroot::validation::NonblankTextValidator{}.validate(
          value, report, field, text_options);
      break;
    case TextRuleType::email:
      result = plainroot::validation::EmailValidator{}.validate(
          value, report, field, text_options);
      break;
    case TextRuleType::length:
      result = plainroot::validation::TextLengthValidator{
          rule.minimum, rule.maximum}.validate(value, report, field,
                                               text_options);
      break;
    case TextRuleType::maximum_bytes:
      result = plainroot::validation::TextByteLimitValidator{
          rule.maximum}.validate(value, report, field, text_options);
      break;
    case TextRuleType::pattern:
      result = rule.pattern.validate(
          value, report, field, plainroot::validation::PatternMatchMode::Full,
          text_options);
      break;
  }
  if (result != PLAINROOT_VALIDATION_OK) return result;
  result = report.seal();
  if (result != PLAINROOT_VALIDATION_OK) return result;
  return report.is_valid(*valid);
}

std::string_view text_rule_code(TextRuleType type) noexcept {
  switch (type) {
  case TextRuleType::required:
    return "required";
  case TextRuleType::nonblank:
    return "nonblank";
  case TextRuleType::email:
    return "email";
  case TextRuleType::length:
    return "length";
  case TextRuleType::maximum_bytes:
    return "max_bytes";
  case TextRuleType::pattern:
    return "pattern";
  }
  return "unknown";
}

plainroot_toolkit_lua_result_v1
store_form_validation(plainroot_toolkit_lua_view *view,
                      const plainroot_toolkit_lua_form_field *field, bool valid,
                      std::string_view code, std::string_view message,
                      std::string *error) {
  if (view == nullptr || view->form_controller == nullptr)
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  uint64_t generation = 0;
  const auto begin_result = plainroot_state_form_begin_validation_v1(
      view->form_controller.get(), field->binding_id.data(),
      field->binding_id.size(), &generation);
  if (begin_result != PLAINROOT_STATE_OK) {
    *error = "unable to begin Lua form validation";
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  plainroot_state_form_diagnostic_v1 diagnostic{};
  diagnostic.struct_size = sizeof(diagnostic);
  diagnostic.code = code.data();
  diagnostic.code_size = code.size();
  diagnostic.message = message.data();
  diagnostic.message_size = message.size();
  uint8_t applied = 0;
  const auto result = plainroot_state_form_complete_validation_v1(
      view->form_controller.get(), field->binding_id.data(),
      field->binding_id.size(), generation, valid ? 1U : 0U, nullptr,
      valid ? nullptr : &diagnostic, valid ? 0U : 1U, &applied);
  if (result != PLAINROOT_STATE_OK || applied == 0) {
    *error = "unable to store Lua form validation result";
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

plainroot_toolkit_lua_result_v1
evaluate_form_field(plainroot_toolkit_lua_view *view,
                    plainroot_toolkit_lua_form_field *field, bool *valid,
                    std::string *error) {
  if (view == nullptr || field == nullptr || valid == nullptr ||
      field->widget == nullptr) {
    *error = "form field is not attached to the live Lua view";
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  auto *binding = find_binding(view, field->binding_id);
  if (binding == nullptr) {
    *error = "form field string binding is not available";
    return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
  }

  *valid = true;
  std::string diagnostic_code;
  std::string diagnostic_message;
  for (const auto &rule : field->rules) {
    bool rule_valid = false;
    const auto status = evaluate_text_rule(rule, binding->value,
                                           field->binding_id, &rule_valid);
    if (status != PLAINROOT_VALIDATION_OK) {
      const char *status_name = plainroot_validation_result_name_v1(status);
      *error = "unable to evaluate a form validation rule";
      if (status_name != nullptr)
        *error += ": " + std::string(status_name);
      return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
    }
    if (!rule_valid) {
      *valid = false;
      diagnostic_code.assign(text_rule_code(rule.type));
      diagnostic_message = rule.message;
      if (plainroot_ui_form_field_set_error_v1(
              field->widget, rule.message.data(),
              static_cast<uint32_t>(rule.message.size())) !=
          PLAINROOT_UI_RESULT_OK) {
        *error = "unable to display a form validation message";
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
      const auto state_result = store_form_validation(
          view, field, false, diagnostic_code, diagnostic_message, error);
      return state_result;
    }
  }
  if (plainroot_ui_form_field_set_error_v1(field->widget, "", 0) !=
      PLAINROOT_UI_RESULT_OK) {
    *error = "unable to clear a form validation message";
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  const auto state_result = store_form_validation(
      view, field, *valid, diagnostic_code, diagnostic_message, error);
  if (state_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
    return state_result;
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

plainroot_toolkit_lua_result_v1 validate_form(plainroot_toolkit_lua_view *view,
                                              bool *valid, std::string *error) {
  if (view == nullptr || valid == nullptr) {
    *error = "invalid toolkit Lua form validation arguments";
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  std::vector<std::string> messages;
  std::vector<std::string> diagnostic_codes;
  messages.reserve(view->form_fields.size());
  diagnostic_codes.reserve(view->form_fields.size());
  bool all_valid = true;
  for (auto &field : view->form_fields) {
    auto *binding = find_binding(view, field->binding_id);
    if (binding == nullptr || field->widget == nullptr) {
      *error = "form field is not attached to the live Lua view";
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    std::string message;
    std::string diagnostic_code;
    for (const auto &rule : field->rules) {
      bool rule_valid = false;
      const auto status = evaluate_text_rule(rule, binding->value,
                                             field->binding_id, &rule_valid);
      if (status != PLAINROOT_VALIDATION_OK) {
        const char *status_name = plainroot_validation_result_name_v1(status);
        *error = "unable to evaluate a form validation rule";
        if (status_name != nullptr)
          *error += ": " + std::string(status_name);
        return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
      }
      if (!rule_valid) {
        message = rule.message;
        diagnostic_code = text_rule_code(rule.type);
        all_valid = false;
        break;
      }
    }
    messages.push_back(std::move(message));
    diagnostic_codes.push_back(std::move(diagnostic_code));
  }

  if (view->form_controller != nullptr) {
    for (size_t index = 0; index < view->form_fields.size(); ++index) {
      const auto &field = view->form_fields[index];
      const auto &message = messages[index];
      const auto &code = diagnostic_codes[index];
      auto state_result = plainroot_state_form_set_touched_v1(
          view->form_controller.get(), field->binding_id.data(),
          field->binding_id.size(), 1);
      if (state_result != PLAINROOT_STATE_OK &&
          state_result != PLAINROOT_STATE_UNCHANGED) {
        *error = "unable to mark Lua form field touched";
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      const auto validation_result = store_form_validation(
          view, field.get(), message.empty(), code, message, error);
      if (validation_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
        return validation_result;
    }
  }

  view->validation_attempted = true;
  for (size_t index = 0; index < view->form_fields.size(); ++index) {
    const auto &message = messages[index];
    auto *widget = view->form_fields[index]->widget;
    if (plainroot_ui_form_field_set_error_v1(
            widget, message.data(), static_cast<uint32_t>(message.size())) ==
        PLAINROOT_UI_RESULT_OK)
      continue;
    for (auto &field : view->form_fields)
      (void)plainroot_ui_form_field_set_error_v1(field->widget, "", 0);
    if (view->form_controller != nullptr) {
      for (const auto &field : view->form_fields)
        (void)plainroot_state_form_clear_validation_v1(
            view->form_controller.get(), field->binding_id.data(),
            field->binding_id.size());
    }
    view->validation_attempted = false;
    *error = "unable to update form validation messages";
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  *valid = all_valid;
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

void refresh_form_field_validation(plainroot_toolkit_lua_view *view,
                                   std::string_view binding_id) {
  if (view == nullptr || !view->validation_attempted)
    return;
  auto *field = find_form_field(view, binding_id);
  if (field == nullptr)
    return;
  bool valid = false;
  std::string error;
  (void)evaluate_form_field(view, field, &valid, &error);
}

struct SelectionAccessors {
  uint32_t role;
  decltype(&plainroot_ui_dropdown_set_value_v1) set;
  decltype(&plainroot_ui_dropdown_get_value_v1) get;
};

const SelectionAccessors *selection_accessors(const plainroot_ui_widget *widget) {
  static constexpr std::array accessors{
      SelectionAccessors{PLAINROOT_UI_WIDGET_DROPDOWN,
          plainroot_ui_dropdown_set_value_v1, plainroot_ui_dropdown_get_value_v1},
      SelectionAccessors{PLAINROOT_UI_WIDGET_RADIO_GROUP,
          plainroot_ui_radio_group_set_value_v1, plainroot_ui_radio_group_get_value_v1},
      SelectionAccessors{PLAINROOT_UI_WIDGET_LIST_BOX,
          plainroot_ui_list_box_set_value_v1, plainroot_ui_list_box_get_value_v1},
      SelectionAccessors{PLAINROOT_UI_WIDGET_BUTTON_GROUP,
          plainroot_ui_button_group_set_value_v1, plainroot_ui_button_group_get_value_v1},
  };
  plainroot_ui_accessibility_info_v1 information{};
  information.struct_size = sizeof(information);
  if (plainroot_ui_widget_accessibility_v1(widget, &information) !=
      PLAINROOT_UI_RESULT_OK)
    return nullptr;
  const auto found = std::ranges::find(accessors, information.role, &SelectionAccessors::role);
  return found == accessors.end() ? nullptr : &*found;
}

plainroot_ui_result_v1 set_number_widget(plainroot_ui_widget *widget,
                                         bool stepper, double value) {
  if (widget == nullptr) return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  if (const auto *accessors = selection_accessors(widget)) {
    if (!std::isfinite(value) || std::floor(value) != value ||
        value < std::numeric_limits<int32_t>::min() ||
        value > std::numeric_limits<int32_t>::max())
      return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
    return accessors->set(widget, static_cast<int32_t>(value));
  }
  return stepper ? plainroot_ui_number_stepper_set_value_v1(widget, value)
                 : plainroot_ui_slider_set_value_v1(widget, value);
}

plainroot_ui_result_v1 get_number_widget(const plainroot_ui_widget *widget,
                                         bool stepper, double *value) {
  if (widget == nullptr) return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  if (const auto *accessors = selection_accessors(widget)) {
    int32_t selected = 0;
    uint32_t has_value = 0;
    const auto result =
        accessors->get(widget, &selected, &has_value);
    if (result != PLAINROOT_UI_RESULT_OK || has_value == 0)
      return result == PLAINROOT_UI_RESULT_OK
                 ? PLAINROOT_UI_RESULT_INVALID_ARGUMENT
                 : result;
    *value = selected;
    return PLAINROOT_UI_RESULT_OK;
  }
  return stepper ? plainroot_ui_number_stepper_get_value_v1(widget, value)
                 : plainroot_ui_slider_get_value_v1(widget, value);
}

void rollback_number_widgets(
    plainroot_toolkit_lua_number_binding *binding, double value) noexcept {
  if (binding == nullptr) return;
  for (const auto &[widget, stepper] : binding->widgets) {
    try {
      (void)set_number_widget(widget, stepper, value);
    } catch (...) {
    }
  }
  binding->updating_widgets = false;
}

bool collect_field_bindings(plainroot_toolkit_lua_view *view, const Node &node,
                            std::string_view path, std::string *error) {
  if (is_text_input(node.type)) {
    const bool password = node.type == NodeType::password_field;
    auto found = view->bindings.find(node.binding);
    if (found == view->bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->row_field = node.row_field;
      binding->value = node.text;
      binding->initial_value = node.text;
      binding->value_from_field = true;
      binding->password = password;
      const std::string binding_id = binding->id;
      view->bindings.emplace(binding_id, std::move(binding));
    } else if (password || found->second->password) {
      *error = std::string(path) + " cannot share a password binding";
      return false;
    } else if (found->second->value != node.text) {
      *error = std::string(path) +
               " has a text field whose initial value conflicts with its binding";
      return false;
    }
    if (!merge_state_key(view->bindings.at(node.binding)->state_key_name,
                         node, path, error))
      return false;
  }
  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_field_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

bool collect_text_bindings(plainroot_toolkit_lua_view *view, const Node &node,
                           std::string_view path, std::string *error) {
  if ((node.type == NodeType::label || node.type == NodeType::paragraph ||
       node.type == NodeType::button) &&
      !node.binding.empty()) {
    auto found = view->bindings.find(node.binding);
    if (found == view->bindings.end()) {
      if (!node.has_text) {
        *error = std::string(path) +
                 " text binding has no initial text or text field";
        return false;
      }
      auto binding = std::make_unique<plainroot_toolkit_lua_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->row_field = node.row_field;
      binding->value = node.text;
      binding->initial_value = node.text;
      const std::string binding_id = binding->id;
      view->bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->password) {
      *error = std::string(path) + " cannot display a password binding";
      return false;
    } else if (!found->second->value_from_field && node.has_text &&
               found->second->value != node.text) {
      *error = std::string(path) +
               " has a binding whose initial text does not match";
      return false;
    }
    if (!merge_state_key(view->bindings.at(node.binding)->state_key_name,
                         node, path, error))
      return false;
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_text_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

bool collect_boolean_bindings(plainroot_toolkit_lua_view *view,
                              const Node &node, std::string_view path,
                              std::string *error) {
  if (is_boolean_control(node.type)) {
    if (view->bindings.contains(node.binding)) {
      *error = std::string(path) +
               " uses a binding ID that already has string type";
      return false;
    }
    auto found = view->boolean_bindings.find(node.binding);
    if (found == view->boolean_bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_boolean_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->row_field = node.row_field;
      binding->value = node.checked;
      binding->initial_value = node.checked;
      const std::string binding_id = binding->id;
      view->boolean_bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->value != node.checked) {
      *error = std::string(path) +
               " has a boolean control whose initial value conflicts with its binding";
      return false;
    }
    if (!merge_state_key(
            view->boolean_bindings.at(node.binding)->state_key_name, node,
            path, error))
      return false;
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_boolean_bindings(view, node.children[index], child_path,
                                  error))
      return false;
  }
  return true;
}

bool collect_number_bindings(plainroot_toolkit_lua_view *view,
                             const Node &node, std::string_view path,
                             std::string *error) {
  const bool selection = is_selection_control(node.type);
  if (node.type == NodeType::slider_control ||
      node.type == NodeType::number_stepper ||
      selection) {
    if (view->bindings.contains(node.binding) ||
        view->boolean_bindings.contains(node.binding)) {
      *error = std::string(path) +
               " uses a binding ID that already has another value type";
      return false;
    }
    auto found = view->number_bindings.find(node.binding);
    if (found == view->number_bindings.end()) {
      auto binding = std::make_unique<plainroot_toolkit_lua_number_binding>();
      binding->view = view;
      binding->id = node.binding;
      binding->row_field = node.row_field;
      binding->value = node.number_value;
      binding->initial_value = node.number_value;
      binding->minimum = node.minimum;
      binding->maximum = node.maximum;
      binding->step = node.step;
      binding->selection = selection;
      if (binding->selection) {
        binding->selection_values.reserve(node.options.size());
        for (const auto &option : node.options)
          binding->selection_values.push_back(option.value);
      }
      const std::string binding_id = binding->id;
      view->number_bindings.emplace(binding_id, std::move(binding));
    } else if (found->second->value != node.number_value ||
               found->second->minimum != node.minimum ||
               found->second->maximum != node.maximum ||
               found->second->step != node.step ||
               found->second->selection != selection ||
               (selection &&
                found->second->selection_values != [&node] {
                  std::vector<int32_t> values;
                  values.reserve(node.options.size());
                  for (const auto &option : node.options)
                    values.push_back(option.value);
                  return values;
                }())) {
      *error = std::string(path) +
               " has numeric settings that conflict with its binding";
      return false;
    }
    if (!merge_state_key(view->number_bindings.at(node.binding)->state_key_name,
                         node, path, error))
      return false;
  }

  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_number_bindings(view, node.children[index], child_path, error))
      return false;
  }
  return true;
}

bool collect_state_conditions(plainroot_toolkit_lua_view *view,
                              const Node &node, std::string_view path,
                              std::string *error) {
  const auto add = [&](const std::string &key) {
    if (key.empty()) return;
    const auto found = std::find_if(
        view->state_conditions.begin(), view->state_conditions.end(),
        [&key](const auto &condition) {
          return condition.state_key_name == key;
        });
    if (found == view->state_conditions.end()) {
      plainroot_toolkit_lua_state_condition condition;
      condition.state_key_name = key;
      view->state_conditions.push_back(std::move(condition));
    }
  };
  add(node.visible_state_key);
  add(node.enabled_state_key);
  for (size_t index = 0; index < node.children.size(); ++index) {
    const std::string child_path = std::string(path) + ".children[" +
                                   std::to_string(index + 1) + "]";
    if (!collect_state_conditions(view, node.children[index], child_path,
                                  error))
      return false;
  }
  return true;
}

plainroot_toolkit_lua_state_condition *find_state_condition(
    plainroot_toolkit_lua_view *view, std::string_view key) {
  const auto found = std::find_if(
      view->state_conditions.begin(), view->state_conditions.end(),
      [key](const auto &condition) {
        return condition.state_key_name == key;
      });
  return found == view->state_conditions.end() ? nullptr : &*found;
}

using ExternalValue = std::variant<std::string, bool, double>;

struct ExternalValueUpdate {
  std::string binding_id;
  ExternalValue value;
  ExternalValue previous;
};

bool add_state_key(std::vector<plainroot_state_key_v1> *keys,
                   plainroot_state_key_v1 key) {
  const auto found = std::find_if(
      keys->begin(), keys->end(), [key](const auto &current) {
        return current.schema_id == key.schema_id &&
               current.index == key.index;
      });
  if (found != keys->end())
    return true;
  keys->push_back(key);
  return true;
}

bool resolve_state_key(plainroot_toolkit_lua_view *view,
                       std::string_view name,
                       plainroot_state_value_type_v1 expected,
                       plainroot_state_key_v1 *key, std::string_view path,
                       std::string *error) {
  const auto result = plainroot_state_store_get_key_v1(
      view->state_store, name.data(), name.size(), key);
  if (result != PLAINROOT_STATE_OK) {
    *error = std::string(path) + " references an unknown state key";
    return false;
  }
  if (key->type != expected) {
    *error = std::string(path) + " state key has an incompatible value type";
    return false;
  }
  return true;
}

bool collect_external_values(plainroot_toolkit_lua_view *view,
                             const plainroot_state_snapshot *snapshot,
                             std::vector<ExternalValueUpdate> *updates,
                             std::string *error) {
  updates->clear();
  updates->reserve(view->bindings.size() + view->boolean_bindings.size() +
                   view->number_bindings.size());

  for (auto &[id, binding] : view->bindings) {
    if (binding->state_key_name.empty())
      continue;
    plainroot_state_value_v1 value{};
    value.struct_size = sizeof(value);
    if (plainroot_state_snapshot_get_v1(snapshot, binding->state_key,
                                        &value) != PLAINROOT_STATE_OK ||
        value.type != PLAINROOT_STATE_VALUE_TEXT ||
        value.as.text.size > kMaximumTextBytes ||
        (value.as.text.size != 0 && value.as.text.data == nullptr)) {
      *error = "external text state value is unset, too large, or invalid";
      return false;
    }
    std::string next(value.as.text.data == nullptr ? "" : value.as.text.data,
                     value.as.text.size);
    updates->push_back({id, std::move(next), binding->value});
  }

  for (auto &[id, binding] : view->boolean_bindings) {
    if (binding->state_key_name.empty())
      continue;
    plainroot_state_value_v1 value{};
    value.struct_size = sizeof(value);
    if (plainroot_state_snapshot_get_v1(snapshot, binding->state_key,
                                        &value) != PLAINROOT_STATE_OK ||
        value.type != PLAINROOT_STATE_VALUE_BOOL || value.as.boolean > 1) {
      *error = "external boolean state value is unset or invalid";
      return false;
    }
    updates->push_back({id, value.as.boolean != 0, binding->value});
  }

  for (auto &[id, binding] : view->number_bindings) {
    if (binding->state_key_name.empty())
      continue;
    plainroot_state_value_v1 value{};
    value.struct_size = sizeof(value);
    if (plainroot_state_snapshot_get_v1(snapshot, binding->state_key,
                                        &value) != PLAINROOT_STATE_OK ||
        value.type != PLAINROOT_STATE_VALUE_F64 ||
        !std::isfinite(value.as.f64) || value.as.f64 < binding->minimum ||
        value.as.f64 > binding->maximum) {
      *error = "external numeric state value is unset or outside the widget range";
      return false;
    }
    if (binding->step > 0.0) {
      const double steps =
          (value.as.f64 - binding->minimum) / binding->step;
      const double tolerance = 1e-9 * std::max(1.0, std::abs(steps));
      if (std::abs(steps - std::round(steps)) > tolerance) {
        *error = "external numeric state value does not match the widget step";
        return false;
      }
    }
    updates->push_back({id, value.as.f64, binding->value});
  }
  return true;
}

bool collect_external_condition_values(
    const plainroot_toolkit_lua_view *view,
    const plainroot_state_snapshot *snapshot,
    std::vector<uint8_t> *values, std::string *error) {
  values->clear();
  values->reserve(view->state_conditions.size());
  for (const auto &condition : view->state_conditions) {
    plainroot_state_value_v1 value{};
    value.struct_size = sizeof(value);
    if (plainroot_state_snapshot_get_v1(snapshot, condition.state_key,
                                        &value) != PLAINROOT_STATE_OK ||
        value.type != PLAINROOT_STATE_VALUE_BOOL || value.as.boolean > 1) {
      *error = "external condition state value is unset or invalid";
      return false;
    }
    values->push_back(value.as.boolean);
  }
  return true;
}

bool apply_external_condition_values(
    plainroot_toolkit_lua_view *view, const std::vector<uint8_t> &values,
    std::string *error) {
  if (values.size() != view->state_conditions.size()) {
    *error = "external condition state update has an invalid size";
    return false;
  }
  std::vector<uint8_t> applied;
  applied.reserve(values.size());
  const auto apply_one = [&](plainroot_toolkit_lua_state_condition &condition,
                             bool next) {
    const auto restore = [&condition] {
      const uint32_t previous = condition.value ? 1U : 0U;
      for (auto *widget : condition.visible_widgets)
        (void)plainroot_ui_widget_set_visible_v1(widget, previous);
      for (auto *widget : condition.enabled_widgets)
        (void)plainroot_ui_widget_set_enabled_v1(widget, previous);
    };
    for (auto *widget : condition.visible_widgets) {
      if (plainroot_ui_widget_set_visible_v1(widget, next ? 1U : 0U) !=
          PLAINROOT_UI_RESULT_OK) {
        restore();
        return false;
      }
    }
    for (auto *widget : condition.enabled_widgets) {
      if (plainroot_ui_widget_set_enabled_v1(widget, next ? 1U : 0U) !=
          PLAINROOT_UI_RESULT_OK) {
        restore();
        return false;
      }
    }
    return true;
  };
  for (size_t index = 0; index < values.size(); ++index) {
    auto &condition = view->state_conditions[index];
    if (!apply_one(condition, values[index] != 0)) {
      *error = "unable to apply external condition state to Lua widgets";
      for (size_t rollback = applied.size(); rollback != 0; --rollback) {
        const size_t prior = rollback - 1;
        (void)apply_one(view->state_conditions[prior], applied[prior] != 0);
        view->state_conditions[prior].value = applied[prior] != 0;
      }
      return false;
    }
    applied.push_back(condition.value ? 1U : 0U);
    condition.value = values[index] != 0;
  }
  return true;
}

bool apply_external_values(plainroot_toolkit_lua_view *view,
                           const std::vector<ExternalValueUpdate> &updates,
                           std::string *error) {
  std::vector<char> applied;
  applied.reserve(updates.size());
  std::array<char, 512> local_error{};
  view->applying_external_state = true;
  const auto apply_one = [&](const ExternalValueUpdate &update,
                             const ExternalValue &value) {
    local_error.fill('\0');
    const auto id_size = static_cast<uint32_t>(update.binding_id.size());
    if (const auto *text = std::get_if<std::string>(&value))
      return plainroot_toolkit_lua_view_set_string_v1(
          view, update.binding_id.data(), id_size, text->data(),
          static_cast<uint32_t>(text->size()), local_error.data(),
          local_error.size());
    if (const auto *checked = std::get_if<bool>(&value))
      return plainroot_toolkit_lua_view_set_boolean_v1(
          view, update.binding_id.data(), id_size, *checked ? 1U : 0U,
          local_error.data(), local_error.size());
    return plainroot_toolkit_lua_view_set_number_v1(
        view, update.binding_id.data(), id_size, std::get<double>(value),
        local_error.data(), local_error.size());
  };

  for (const auto &update : updates) {
    if (apply_one(update, update.value) == PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      applied.push_back(1);
      continue;
    }
    *error = local_error[0] == '\0'
        ? "unable to apply an external state value to the Lua view"
        : local_error.data();
    for (size_t index = applied.size(); index != 0; --index)
      (void)apply_one(updates[index - 1], updates[index - 1].previous);
    view->applying_external_state = false;
    return false;
  }
  view->applying_external_state = false;
  return true;
}

plainroot_toolkit_lua_result_v1 commit_external_value(
    plainroot_toolkit_lua_view *view, plainroot_state_key_v1 key,
    const plainroot_state_value_v1 &value, std::string *error) {
  if (view == nullptr || view->state_store == nullptr ||
      view->applying_external_state)
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;

  constexpr uint32_t kCommitRetries = 8;
  for (uint32_t attempt = 0; attempt < kCommitRetries; ++attempt) {
    plainroot_state_snapshot *snapshot = nullptr;
    auto result = plainroot_state_store_acquire_snapshot_v1(
        view->state_store, &snapshot);
    if (result != PLAINROOT_STATE_OK) {
      *error = "unable to read the external state store";
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }

    plainroot_state_transaction *transaction = nullptr;
    result = plainroot_state_transaction_begin_v1(snapshot, &transaction);
    plainroot_state_snapshot_release_v1(snapshot);
    if (result != PLAINROOT_STATE_OK) {
      *error = "unable to begin an external state update";
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }

    result = plainroot_state_transaction_set_v1(transaction, key, &value);
    uint64_t revision = 0;
    if (result == PLAINROOT_STATE_OK)
      result = plainroot_state_transaction_commit_v1(transaction, &revision);
    else
      (void)plainroot_state_transaction_abort_v1(transaction);
    plainroot_state_transaction_release_v1(transaction);

    if (result == PLAINROOT_STATE_CONFLICT)
      continue;
    if (result == PLAINROOT_STATE_OK || result == PLAINROOT_STATE_UNCHANGED)
      return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
    if (result == PLAINROOT_STATE_WAKEUP_FAILED) {
      // The state commit is already published. A failed wakeup can be drained
      // synchronously here because view setters and widget events run on the
      // application thread.
      plainroot_state_dispatch_report_v1 report{};
      report.struct_size = sizeof(report);
      (void)plainroot_state_store_dispatch_v1(view->state_store, 128, &report);
      return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
    }
    *error = "the external state store rejected a Lua view update";
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  *error = "external state kept changing while committing a Lua view update";
  return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
}

plainroot_state_result_v1 external_state_reaction(
    const plainroot_state_change_batch *batch, void *context) {
  auto *link = static_cast<plainroot_toolkit_lua_state_link *>(context);
  if (batch == nullptr || link == nullptr || link->view == nullptr)
    return PLAINROOT_STATE_CALLBACK_FAILED;
  plainroot_state_snapshot *snapshot = nullptr;
  const auto snapshot_result =
      plainroot_state_change_batch_after_snapshot_v1(batch, &snapshot);
  if (snapshot_result != PLAINROOT_STATE_OK) {
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                       "Lua view could not read an external state update.",
                       "result", snapshot_result);
    return PLAINROOT_STATE_CALLBACK_FAILED;
  }
  try {
    std::vector<ExternalValueUpdate> updates;
    std::vector<uint8_t> condition_values;
    std::string error;
    const bool collected =
        collect_external_values(link->view, snapshot, &updates, &error) &&
        collect_external_condition_values(link->view, snapshot,
                                          &condition_values, &error);
    const bool applied = collected &&
        apply_external_values(link->view, updates, &error) &&
        apply_external_condition_values(link->view, condition_values, &error);
    if (applied) {
      log_lua_diagnostic(
          PLAINROOT_LOG_LEVEL_DEBUG,
          "Lua view applied an external state update.", "binding_count",
          static_cast<uint64_t>(updates.size() + condition_values.size()));
    } else {
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                         "Lua view could not apply an external state update.",
                         "result", PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR);
    }
  } catch (...) {
    // Leave the last valid UI values in place. Keep the subscription active so
    // a later valid state revision can recover the binding.
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                       "Lua view could not apply an external state update.",
                       "result", PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR);
  }
  plainroot_state_snapshot_release_v1(snapshot);
  return PLAINROOT_STATE_OK;
}

bool initialize_external_state(plainroot_toolkit_lua_view *view,
                               std::string *error,
                               plainroot_toolkit_lua_result_v1 *result) {
  bool has_external = false;
  for (const auto &[id, binding] : view->bindings)
    has_external |= !binding->state_key_name.empty();
  for (const auto &[id, binding] : view->boolean_bindings)
    has_external |= !binding->state_key_name.empty();
  for (const auto &[id, binding] : view->number_bindings)
    has_external |= !binding->state_key_name.empty();
  has_external |= !view->state_conditions.empty();
  if (!has_external)
    return true;
  if (view->application == nullptr || view->state_store == nullptr) {
    *error = "state_key bindings require an application and state store";
    *result = PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    return false;
  }

  auto link = std::make_unique<plainroot_toolkit_lua_state_link>();
  link->view = view;
  link->application = view->application;
  link->store = view->state_store;
  view->state_link = std::move(link);
  if (plainroot_toolkit_application_attach_state_store_v1(
          view->application, view->state_store) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    *error = "unable to attach the state store to the toolkit application";
    *result = PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    return false;
  }
  view->state_link->attached = true;

  std::vector<plainroot_state_key_v1> keys;
  for (auto &[id, binding] : view->bindings) {
    if (binding->state_key_name.empty())
      continue;
    if (!resolve_state_key(view, binding->state_key_name,
                           PLAINROOT_STATE_VALUE_TEXT, &binding->state_key,
                           "binding '" + id + "'", error)) {
      *result = PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      return false;
    }
    add_state_key(&keys, binding->state_key);
  }
  for (auto &[id, binding] : view->boolean_bindings) {
    if (binding->state_key_name.empty())
      continue;
    if (!resolve_state_key(view, binding->state_key_name,
                           PLAINROOT_STATE_VALUE_BOOL, &binding->state_key,
                           "binding '" + id + "'", error)) {
      *result = PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      return false;
    }
    add_state_key(&keys, binding->state_key);
  }
  for (auto &[id, binding] : view->number_bindings) {
    if (binding->state_key_name.empty())
      continue;
    if (!resolve_state_key(view, binding->state_key_name,
                           PLAINROOT_STATE_VALUE_F64, &binding->state_key,
                           "binding '" + id + "'", error)) {
      *result = PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      return false;
    }
    add_state_key(&keys, binding->state_key);
  }
  for (auto &condition : view->state_conditions) {
    if (!resolve_state_key(view, condition.state_key_name,
                           PLAINROOT_STATE_VALUE_BOOL, &condition.state_key,
                           "state condition '" + condition.state_key_name +
                               "'",
                           error)) {
      *result = PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      return false;
    }
    add_state_key(&keys, condition.state_key);
  }

  plainroot_state_subscription_options_v1 options{};
  options.struct_size = sizeof(options);
  options.keys = keys.data();
  options.key_count = keys.size();
  options.reaction = external_state_reaction;
  options.context = view->state_link.get();
  plainroot_state_snapshot *snapshot = nullptr;
  const auto subscribe_result =
      plainroot_state_store_subscribe_and_snapshot_v1(
          view->state_store, &options, &view->state_link->subscription,
          &snapshot);
  if (subscribe_result != PLAINROOT_STATE_OK) {
    *error = "unable to subscribe to external state keys";
    *result = PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    return false;
  }

  bool success = false;
  try {
    std::vector<ExternalValueUpdate> updates;
    std::vector<uint8_t> condition_values;
    success = collect_external_values(view, snapshot, &updates, error) &&
              collect_external_condition_values(view, snapshot,
                                                &condition_values, error) &&
              apply_external_values(view, updates, error) &&
              apply_external_condition_values(view, condition_values, error);
  } catch (const std::bad_alloc &) {
    *error = "out of memory while reading external state values";
    *result = PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    *error = "unexpected failure while reading external state values";
  }
  plainroot_state_snapshot_release_v1(snapshot);
  if (!success && *result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
    *result = PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  return success;
}

void notify_row_edit(plainroot_toolkit_lua_view *view, const RowField &field, const ModelScalar &value) {
  const plainroot_toolkit_lua_row_edit_v1 event{
      sizeof(event), field.collection.data(), static_cast<uint32_t>(field.collection.size()),
      model_value_view(field.key), field.name.data(), static_cast<uint32_t>(field.name.size()),
      model_value_view(value)};
  struct Guard {
    bool &flag;
    bool previous;
    ~Guard() { flag = previous; }
  } guard{view->dispatching_row_edit, view->dispatching_row_edit};
  view->dispatching_row_edit = true;
  view->row_edit(view->user_data, &event);
}

void dispatch_string_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding = static_cast<plainroot_toolkit_lua_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr)
    return;
  const char *value_utf8 = nullptr;
  uint32_t value_length = 0;
  if (plainroot_ui_text_field_get_text_v1(source, &value_utf8, &value_length) !=
          PLAINROOT_UI_RESULT_OK ||
      (value_length != 0 && value_utf8 == nullptr))
    return;

  try {
    std::string value(value_utf8 == nullptr ? "" : value_utf8, value_length);
    auto *view = binding->view;
    std::string previous = binding->value;
    binding->value.swap(value);
    binding->dirty = binding->value != binding->initial_value;
    if (!binding->state_key_name.empty() && !view->applying_external_state) {
      plainroot_state_value_v1 state_value{};
      state_value.struct_size = sizeof(state_value);
      state_value.type = PLAINROOT_STATE_VALUE_TEXT;
      state_value.as.text.data = binding->value.data();
      state_value.as.text.size = binding->value.size();
      std::string error;
      if (commit_external_value(view, binding->state_key, state_value,
                                &error) != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        binding->value.swap(previous);
        binding->dirty = binding->value != binding->initial_value;
        (void)set_bound_text(
            source, binding->value.data(),
            static_cast<uint32_t>(binding->value.size()));
        return;
      }
    }
    std::string form_error;
    if (set_form_draft(view, binding->id, binding->value, true, &form_error) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      binding->value.swap(previous);
      binding->dirty = binding->value != binding->initial_value;
      (void)set_bound_text(
          source, binding->value.data(),
          static_cast<uint32_t>(binding->value.size()));
      return;
    }
    for (auto *widget : binding->widgets) {
      if (widget != source)
        (void)set_bound_text(
            widget, binding->value.data(),
            static_cast<uint32_t>(binding->value.size()));
    }
    refresh_form_field_validation(view, binding->id);
    if (binding->row_field) {
      notify_row_edit(view, *binding->row_field, binding->value);
      return;
    }
    if (view->string_changed != nullptr) {
      view->string_changed(view->string_changed_user_data, binding->id.data(),
                           static_cast<uint32_t>(binding->id.size()),
                           binding->value.data(),
                           static_cast<uint32_t>(binding->value.size()));
    }
  } catch (...) {
    // Never propagate exceptions across this C callback boundary.
  }
}

template <auto get_checked>
void dispatch_boolean_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding =
      static_cast<plainroot_toolkit_lua_boolean_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr ||
      binding->updating_widgets)
    return;

  uint32_t checked = 0;
  if (get_checked(source, &checked) != PLAINROOT_UI_RESULT_OK)
    return;
  auto *view = binding->view;
  const bool previous = binding->value;
  binding->value = checked != 0;
  binding->dirty = binding->value != binding->initial_value;
  if (!binding->state_key_name.empty() && !view->applying_external_state) {
    plainroot_state_value_v1 state_value{};
    state_value.struct_size = sizeof(state_value);
    state_value.type = PLAINROOT_STATE_VALUE_BOOL;
    state_value.as.boolean = static_cast<uint8_t>(checked);
    std::string error;
    if (commit_external_value(view, binding->state_key, state_value, &error) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      binding->value = previous;
      binding->dirty = binding->value != binding->initial_value;
      binding->updating_widgets = true;
      for (const auto &peer : binding->widgets)
        (void)peer.set_checked(peer.widget, binding->value ? 1U : 0U);
      binding->updating_widgets = false;
      return;
    }
  }
  binding->updating_widgets = true;
  for (const auto &peer : binding->widgets) {
    if (peer.widget != source)
      (void)peer.set_checked(peer.widget, binding->value ? 1U : 0U);
  }
  binding->updating_widgets = false;

  try {
    if (binding->row_field) notify_row_edit(view, *binding->row_field, binding->value);
    else if (view->boolean_changed != nullptr) {
      view->boolean_changed(
          view->boolean_changed_user_data, binding->id.data(),
          static_cast<uint32_t>(binding->id.size()),
          binding->value ? 1U : 0U);
    }
  } catch (...) {
    // Never propagate exceptions across this C callback boundary.
  }
}

void dispatch_number_changed(void *user_data, plainroot_ui_widget *source) {
  auto *binding = static_cast<plainroot_toolkit_lua_number_binding *>(user_data);
  if (binding == nullptr || binding->view == nullptr || source == nullptr ||
      binding->updating_widgets)
    return;

  double value = 0.0;
  const auto source_widget = std::find_if(
      binding->widgets.begin(), binding->widgets.end(),
      [source](const auto &entry) { return entry.first == source; });
  if (source_widget == binding->widgets.end() ||
      get_number_widget(source, source_widget->second, &value) !=
          PLAINROOT_UI_RESULT_OK ||
      !std::isfinite(value))
    return;
  auto *view = binding->view;
  const double previous = binding->value;
  binding->value = value;
  binding->dirty = binding->value != binding->initial_value;
  if (!binding->state_key_name.empty() && !view->applying_external_state) {
    plainroot_state_value_v1 state_value{};
    state_value.struct_size = sizeof(state_value);
    state_value.type = PLAINROOT_STATE_VALUE_F64;
    state_value.as.f64 = value;
    std::string error;
    if (commit_external_value(view, binding->state_key, state_value, &error) !=
        PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      binding->value = previous;
      binding->dirty = binding->value != binding->initial_value;
      binding->updating_widgets = true;
      for (const auto &[widget, stepper] : binding->widgets)
        (void)set_number_widget(widget, stepper, binding->value);
      binding->updating_widgets = false;
      return;
    }
  }
  binding->updating_widgets = true;
  for (const auto &[widget, stepper] : binding->widgets)
    if (widget != source)
      (void)set_number_widget(widget, stepper, binding->value);
  binding->updating_widgets = false;

  try {
    if (binding->row_field) {
      const auto &field = *binding->row_field;
      ModelScalar proposed = binding->value;
      if (field.type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64) proposed = static_cast<int64_t>(binding->value);
      if (field.type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64) proposed = static_cast<uint64_t>(binding->value);
      notify_row_edit(view, field, proposed);
    } else if (view->number_changed != nullptr) {
      view->number_changed(
          view->number_changed_user_data, binding->id.data(),
          static_cast<uint32_t>(binding->id.size()), binding->value);
    }
  } catch (...) {
    // Never propagate exceptions across this C callback boundary.
  }
}

plainroot_ui_widget *build_node(
    plainroot_toolkit_lua_view *view, const Node &node, std::string_view path,
    std::string *error, plainroot_ui_widget* model_row = nullptr) {
  WidgetGuard guard;
  switch (node.type) {
    case NodeType::menu_button:
      guard = build_menu_button(view, node);
      break;
    case NodeType::app_bar:
      guard = build_app_bar(view, node);
      break;
    case NodeType::column:
    case NodeType::row:
    case NodeType::host_slot:
      guard.widget = plainroot_ui_box_create_v1(
          view->context,
          node.type == NodeType::row ? PLAINROOT_UI_AXIS_HORIZONTAL
                                     : PLAINROOT_UI_AXIS_VERTICAL,
          node.spacing, node.flex);
      break;
    case NodeType::adaptive_grid:
      guard.widget = plainroot_ui_adaptive_grid_create_v1(
          view->context, node.min_column_width, node.max_columns,
          node.spacing, node.spacing, node.flex);
      break;
    case NodeType::grid:
      guard.widget = plainroot_ui_grid_create_v1(
          view->context, node.max_columns, node.spacing, node.row_spacing, node.flex);
      break;
    case NodeType::wrap:
      guard.widget = plainroot_ui_wrap_create_v1(
          view->context, node.spacing, node.row_spacing, node.flex);
      break;
    case NodeType::adaptive_box:
      guard.widget = plainroot_ui_adaptive_box_create_v1(
          view->context, node.compact_axis, node.expanded_axis,
          node.breakpoint, node.spacing, node.flex);
      break;
    case NodeType::alignment:
      guard.widget = plainroot_ui_alignment_create_v1(
          view->context, node.horizontal_alignment, node.vertical_alignment, node.flex);
      break;
    case NodeType::centered_row:
      guard.widget = plainroot_ui_centered_row_create_v1(view->context, node.spacing, node.flex);
      break;
    case NodeType::overlay:
      guard.widget = plainroot_ui_overlay_create_v1(view->context, node.flex);
      break;
    case NodeType::toolbar:
      guard.widget = plainroot_ui_toolbar_create_v1(view->context,
          node.accessible_name.data(), node.accessible_name.size(), node.flex);
      if (guard.widget && plainroot_ui_toolbar_set_end_slot_v1(
            guard.widget, node.toolbar_end) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not configure the toolbar";
        return nullptr;
      }
      break;
    case NodeType::split_pane:
      guard.widget = plainroot_ui_split_pane_create_v1(view->context, node.split_axis,
          node.first_percent / 100.0F, node.first_minimum, node.second_minimum, node.divider_size, node.flex);
      if (guard.widget && !node.accessible_name.empty() &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(), node.accessible_name.size()) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not name the split pane";
        return nullptr;
      }
      break;
    case NodeType::pagination:
      guard.widget = plainroot_ui_pagination_create_v1(view->context,
          node.previous_label.data(), static_cast<uint32_t>(node.previous_label.size()),
          node.next_label.data(), static_cast<uint32_t>(node.next_label.size()),
          node.accessible_name.data(), static_cast<uint32_t>(node.accessible_name.size()),
          node.flex, nullptr, nullptr);
      if (guard.widget &&
          (plainroot_ui_pagination_set_page_count_v1(guard.widget, node.page_count) != PLAINROOT_UI_RESULT_OK ||
           plainroot_ui_pagination_set_page_v1(guard.widget, node.page_index) != PLAINROOT_UI_RESULT_OK)) {
        *error = std::string(path) + " could not initialize pagination";
        return nullptr;
      }
      break;
    case NodeType::carousel: {
      const plainroot_ui_carousel_options_v1 carousel{
          sizeof(carousel), node.previous_label.data(), static_cast<uint32_t>(node.previous_label.size()),
          node.next_label.data(), static_cast<uint32_t>(node.next_label.size()),
          node.accessible_name.data(), static_cast<uint32_t>(node.accessible_name.size())};
      guard.widget = plainroot_ui_carousel_create_v1(view->context, &carousel, node.flex);
      break;
    }
    case NodeType::date_picker: {
      const auto& authored = std::get<DatePicker>(node.picker);
      plainroot_ui_date_picker_options_v1 options{};
      options.struct_size = sizeof(options);
      options.has_selected_date = 1;
      options.selected_date = authored.value;
      options.has_today = authored.today.struct_size != 0;
      options.today = authored.today;
      options.has_minimum_date = authored.minimum.struct_size != 0;
      options.minimum_date = authored.minimum;
      options.has_maximum_date = authored.maximum.struct_size != 0;
      options.maximum_date = authored.maximum;
      options.first_day_of_week = authored.first_weekday;
      options.accessible_name = {node.accessible_name.data(),
                                 static_cast<uint32_t>(node.accessible_name.size())};
      guard.widget = plainroot_ui_date_picker_create_v1(view->context, &options, node.flex);
      if (guard.widget && plainroot_ui_date_picker_set_calendar_system_v1(
              guard.widget, authored.calendar) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " cannot display the selected date in the requested calendar";
        return nullptr;
      }
      break;
    }
    case NodeType::time_picker: {
      const auto& authored = std::get<TimePicker>(node.picker);
      const auto label = [](const std::string& text) -> plainroot_ui_string_v1 {
        return {text.data(), static_cast<uint32_t>(text.size())};
      };
      const plainroot_ui_time_picker_options_v1 options{
          sizeof(options), authored.value, authored.use_24_hour_time, authored.mode,
          label(authored.am_label), label(authored.pm_label), label(authored.dial_label),
          label(authored.input_label), label(node.accessible_name), nullptr, nullptr};
      guard.widget = plainroot_ui_time_picker_create_v1(view->context, &options, node.flex);
      if (guard.widget && plainroot_ui_time_picker_set_bounds_v1(guard.widget,
              authored.minimum.struct_size == 0 ? nullptr : &authored.minimum,
              authored.maximum.struct_size == 0 ? nullptr : &authored.maximum)
              != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not apply time picker limits";
        return nullptr;
      }
      break;
    }
    case NodeType::tabs:
    case NodeType::view_switcher:
      guard.widget = node.type == NodeType::tabs
          ? plainroot_ui_tabs_create_v1(view->context, node.flex)
          : plainroot_ui_view_switcher_create_v1(view->context, node.flex);
      if (guard.widget && !node.accessible_name.empty() &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(), node.accessible_name.size()) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not name the page selector";
        return nullptr;
      }
      break;
    case NodeType::tab_page:
      guard.widget = plainroot_ui_tab_create_v1(view->context, node.text.data(), node.text.size());
      break;
    case NodeType::list:
    case NodeType::list_item: {
      const bool item = node.type == NodeType::list_item;
      guard.widget = item ? plainroot_ui_list_item_create_v1(view->context, node.flex)
                          : plainroot_ui_list_create_v1(view->context, node.flex);
      if (!guard.widget) break;
      if ((item && plainroot_ui_list_item_set_variant_v1(guard.widget, node.list_item_variant) !=
                       PLAINROOT_UI_RESULT_OK) ||
          (!node.accessible_name.empty() && plainroot_ui_widget_set_accessible_name_v1(
               guard.widget, node.accessible_name.data(), node.accessible_name.size()) != PLAINROOT_UI_RESULT_OK)) {
        *error = std::string(path) + " could not configure the list widget";
        return nullptr;
      }
      break;
    }
    case NodeType::disclosure:
      guard.widget = plainroot_ui_disclosure_create_v1(
          view->context, node.text.data(), node.text.size(), node.expanded, node.flex, nullptr, nullptr);
      break;
    case NodeType::responsive_view:
      guard.widget = plainroot_ui_responsive_view_create_v1(
          view->context, node.flex);
      break;
    case NodeType::vertical_scroll:
      guard.widget = plainroot_ui_vertical_scroll_area_create_v1(
          view->context, node.viewport_width, node.viewport_height, node.flex);
      break;
    case NodeType::horizontal_scroll:
    case NodeType::scroll_area: {
      guard.widget = node.type == NodeType::horizontal_scroll
          ? plainroot_ui_horizontal_scroll_area_create_v1(view->context, node.viewport_width, node.flex)
          : plainroot_ui_scroll_area_create_v1(view->context, node.viewport_width, node.viewport_height, node.flex);
      if (!guard.widget) break;
      if (plainroot_ui_scroll_area_set_keyboard_navigation_v1(guard.widget, 1) != PLAINROOT_UI_RESULT_OK ||
          (!node.accessible_name.empty() && plainroot_ui_widget_set_accessible_name_v1(
               guard.widget, node.accessible_name.data(), node.accessible_name.size()) != PLAINROOT_UI_RESULT_OK) ||
          (node.content_width > 0 && plainroot_ui_scroll_area_set_content_size_v1(
               guard.widget, node.content_width, node.content_height) != PLAINROOT_UI_RESULT_OK)) {
        *error = std::string(path) + " could not configure the scroll area";
        return nullptr;
      }
      break;
    }
    case NodeType::padding:
      guard.widget = plainroot_ui_padding_create_v1(
          view->context, node.spacing, node.spacing, node.spacing,
          node.spacing, node.flex);
      break;
    case NodeType::card:
      guard.widget = plainroot_ui_card_create_v1(
          view->context, node.card_variant, node.flex);
      break;
    case NodeType::callout:
      guard.widget = plainroot_ui_callout_create_v1(
          view->context, node.callout_color, node.flex);
      break;
    case NodeType::divider:
      guard.widget = plainroot_ui_divider_create_v1(
          view->context, node.divider_axis, PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, node.flex);
      break;
    case NodeType::label: {
      auto *binding = node.binding.empty()
          ? nullptr : find_binding(view, node.binding);
      if (!node.binding.empty() && binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      const std::string &text = binding == nullptr ? node.text : binding->value;
      guard.widget = plainroot_ui_label_create_v1(
          view->context, text.data(), static_cast<uint32_t>(text.size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_V3, node.flex);
      if (guard.widget != nullptr &&
          plainroot_ui_label_set_typography_v1(guard.widget,
                                               node.typography) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set label typography";
        return nullptr;
      }
      if (guard.widget != nullptr && binding != nullptr)
        binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::paragraph: {
      auto *binding = node.binding.empty() ? nullptr : find_binding(view, node.binding);
      if (!node.binding.empty() && binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      const auto &text = binding == nullptr ? node.text : binding->value;
      guard.widget = plainroot_ui_rich_text_create_v1(
          view->context, 0.0F, node.flex);
      if (guard.widget != nullptr &&
          plainroot_ui_rich_text_set_plain_text_v1(
              guard.widget, text.data(), static_cast<uint32_t>(text.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not create wrapped text";
        return nullptr;
      }
      if (guard.widget != nullptr && binding != nullptr)
        binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::link: {
      auto* binding = register_link(view, node.action);
      guard.widget = plainroot_ui_link_create_v1(view->context, node.text.data(),
          static_cast<uint32_t>(node.text.size()), node.action.data(),
          static_cast<uint32_t>(node.action.size()), node.flex, dispatch_link, binding);
      binding->widget = guard.widget;
      break;
    }
    case NodeType::rich_text: {
      guard.widget = plainroot_ui_rich_text_create_v1(view->context, 0.0F, node.flex);
      if (!guard.widget) break;
      std::vector<plainroot_ui_rich_text_span_v1> spans;
      spans.reserve(node.spans.size());
      for (const auto& span : node.spans) {
        auto* binding = span.action.empty() ? nullptr : register_link(view, span.action);
        if (binding) binding->widget = guard.widget;
        spans.push_back({sizeof(plainroot_ui_rich_text_span_v1), span.text.data(),
            static_cast<uint32_t>(span.text.size()), PLAINROOT_UI_COLOR_ON_SURFACE_V3,
            span.decoration, span.action.data(), static_cast<uint32_t>(span.action.size()),
            binding ? dispatch_link : nullptr, binding});
      }
      if (plainroot_ui_rich_text_append_spans_v1(guard.widget, spans.data(), spans.size()) !=
              PLAINROOT_UI_RESULT_OK ||
          (!node.accessible_name.empty() &&
           plainroot_ui_widget_set_accessible_name_v1(guard.widget, node.accessible_name.data(),
               static_cast<uint32_t>(node.accessible_name.size())) != PLAINROOT_UI_RESULT_OK)) {
        *error = std::string(path) + " could not create rich text";
        return nullptr;
      }
      break;
    }
    case NodeType::image:
      guard.widget = plainroot_ui_image_create_v2(view->context, 0, 1, 1,
          node.media.width, node.media.height, node.media.fit,
          node.media.decorative ? nullptr : node.accessible_name.data(),
          static_cast<uint32_t>(node.accessible_name.size()), node.media.decorative, node.flex);
      break;
    case NodeType::icon:
      guard.widget = plainroot_ui_icon_create_v2(view->context, node.icon,
          node.media.size, node.media.color,
          node.media.decorative ? nullptr : node.accessible_name.data(),
          static_cast<uint32_t>(node.accessible_name.size()), node.media.decorative, node.flex);
      break;
    case NodeType::code_block:
      guard.widget = plainroot_ui_code_block_create_v1(
          view->context, node.text.data(), static_cast<uint32_t>(node.text.size()),
          node.viewport_width, node.visible_lines, node.flex);
      if (guard.widget && plainroot_ui_widget_set_accessible_name_v1(guard.widget,
          node.accessible_name.data(), static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not name the code block";
        return nullptr;
      }
      break;
    case NodeType::progress_indicator:
      guard.widget = plainroot_ui_progress_indicator_create_v1(view->context, node.progress_shape,
          !node.progress_indeterminate, static_cast<float>(node.number_value), node.flex);
      if (guard.widget && plainroot_ui_widget_set_accessible_name_v1(guard.widget,
          node.accessible_name.data(), static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not name the progress indicator";
        return nullptr;
      }
      break;
    case NodeType::form_field:
      guard.widget = plainroot_ui_form_field_create_v1(
          view->context, node.text.data(),
          static_cast<uint32_t>(node.text.size()), node.description.data(),
          static_cast<uint32_t>(node.description.size()),
          node.spacing, node.flex);
      break;
    case NodeType::text_field:
    case NodeType::search_field:
    case NodeType::password_field: {
      auto *binding = find_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      const auto create = node.type == NodeType::search_field ? plainroot_ui_search_field_create_v1
          : node.type == NodeType::password_field ? plainroot_ui_password_field_create_v1
          : plainroot_ui_text_field_create_v1;
      guard.widget = create(
          view->context, binding->value.data(),
          static_cast<uint32_t>(binding->value.size()),
          node.placeholder.data(),
          static_cast<uint32_t>(node.placeholder.size()),
          node.maximum_bytes, node.flex,
          dispatch_string_changed, binding);
      if (guard.widget != nullptr && !node.accessible_name.empty() &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set text field accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr && !node.action.empty()) {
        auto submit = std::make_unique<plainroot_toolkit_lua_action_binding>();
        submit->view = view;
        submit->action_id = node.action;
        submit->widget = guard.widget;
        if (plainroot_ui_text_field_set_submit_callback_v1(
                guard.widget, dispatch_action, submit.get()) != PLAINROOT_UI_RESULT_OK) {
          *error = std::string(path) + " could not bind the field submit action";
          return nullptr;
        }
        view->actions.push_back(std::move(submit));
      }
      if (guard.widget != nullptr) binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::text_area: {
      auto *binding = find_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      guard.widget = plainroot_ui_text_area_create_v1(
          view->context, binding->value.data(),
          static_cast<uint32_t>(binding->value.size()),
          node.placeholder.data(),
          static_cast<uint32_t>(node.placeholder.size()),
          node.maximum_bytes, node.visible_lines, node.flex,
          dispatch_string_changed, binding);
      if (guard.widget != nullptr && !node.accessible_name.empty() &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set text area accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr) binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::switch_control:
    case NodeType::checkbox:
    case NodeType::toggle_icon_button:
    case NodeType::filter_chip: {
      auto *binding = find_boolean_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing boolean binding";
        return nullptr;
      }
      const bool checkbox = node.type == NodeType::checkbox;
      const bool icon_toggle = node.type == NodeType::toggle_icon_button;
      const auto create = checkbox ? plainroot_ui_checkbox_create_v1
                                   : plainroot_ui_switch_create_v1;
      const auto changed = checkbox
          ? dispatch_boolean_changed<plainroot_ui_checkbox_get_checked_v1>
          : dispatch_boolean_changed<plainroot_ui_switch_get_checked_v1>;
      if (node.type == NodeType::filter_chip) {
        guard.widget = plainroot_ui_chip_create_v2(view->context, PLAINROOT_UI_CHIP_FILTER, node.text.data(),
            static_cast<uint32_t>(node.text.size()), binding->value, node.show_selection_indicator,
            node.flex, dispatch_boolean_changed<plainroot_ui_chip_get_selected_v1>, binding);
      } else if (icon_toggle) {
        guard.widget = plainroot_ui_toggle_icon_button_create_v1(view->context, node.icon,
            node.accessible_name.data(), static_cast<uint32_t>(node.accessible_name.size()), binding->value,
            node.flex, dispatch_boolean_changed<plainroot_ui_icon_button_get_checked_v1>, binding);
      } else {
        guard.widget = create(view->context, node.text.data(), static_cast<uint32_t>(node.text.size()),
                              binding->value, node.flex, changed, binding);
      }
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set boolean control accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr) {
        const auto set_checked = node.type == NodeType::filter_chip ? plainroot_ui_chip_set_selected_v1
            : icon_toggle ? plainroot_ui_icon_button_set_checked_v1
                          : checkbox ? plainroot_ui_checkbox_set_checked_v1 : plainroot_ui_switch_set_checked_v1;
        binding->widgets.push_back({guard.widget, set_checked});
      }
      break;
    }
    case NodeType::slider_control:
    case NodeType::number_stepper: {
      auto *binding = find_number_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing numeric binding";
        return nullptr;
      }
      const bool stepper = node.type == NodeType::number_stepper;
      guard.widget = stepper
          ? plainroot_ui_number_stepper_create_v1(
                view->context, node.text.data(),
                static_cast<uint32_t>(node.text.size()), node.minimum,
                node.maximum, node.step, binding->value, node.flex,
                dispatch_number_changed, binding)
          : plainroot_ui_slider_create_v1(
                view->context, node.text.data(),
                static_cast<uint32_t>(node.text.size()), node.minimum,
                node.maximum, node.step, binding->value, node.flex,
                dispatch_number_changed, binding);
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set numeric control accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr)
        binding->widgets.emplace_back(guard.widget, stepper);
      break;
    }
    case NodeType::dropdown:
    case NodeType::radio_group:
    case NodeType::list_box:
    case NodeType::button_group: {
      auto *binding = find_number_binding(view, node.binding);
      if (binding == nullptr) {
        *error = std::string(path) + " refers to a missing numeric binding";
        return nullptr;
      }
      auto create_option = plainroot_ui_list_box_option_create_v1;
      switch (node.type) {
        case NodeType::radio_group:
          guard.widget = plainroot_ui_radio_group_create_v1(
              view->context, node.spacing, node.flex, dispatch_number_changed, binding);
          create_option = plainroot_ui_radio_button_create_v1;
          break;
        case NodeType::list_box:
          guard.widget = plainroot_ui_list_box_create_v1(
              view->context, node.spacing, node.flex, dispatch_number_changed, binding);
          break;
        case NodeType::button_group:
          guard.widget = plainroot_ui_button_group_create_v1(
              view->context, node.flex, dispatch_number_changed, binding);
          create_option = plainroot_ui_button_group_option_create_v1;
          break;
        default:
          guard.widget = plainroot_ui_dropdown_create_v1(
              view->context, node.placeholder.data(), static_cast<uint32_t>(node.placeholder.size()),
              node.flex, dispatch_number_changed, binding);
          break;
      }
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) +
                 " could not set selection control accessible name";
        return nullptr;
      }
      if (guard.widget == nullptr)
        break;
      for (const auto &option : node.options) {
        const auto label_length = static_cast<uint32_t>(option.label.size());
        WidgetGuard option_widget{option.icon == 0 ?
            create_option(view->context, option.label.data(), label_length, option.value, 0.0F) :
            plainroot_ui_button_group_option_create_v2(view->context, option.label.data(), label_length,
                                                       option.value, option.icon, 0.0F)};
        if (option_widget.widget == nullptr ||
            plainroot_ui_widget_add_child_v1(guard.widget,
                                             option_widget.widget) !=
                PLAINROOT_UI_RESULT_OK) {
          *error = std::string(path) + " could not create selection options";
          return nullptr;
        }
        (void)option_widget.release();
      }
      if (set_number_widget(guard.widget, false, binding->value) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not select its initial option";
        return nullptr;
      }
      binding->widgets.emplace_back(guard.widget, false);
      break;
    }
    case NodeType::navigation_drawer: {
      auto binding = std::make_unique<plainroot_toolkit_lua_action_binding>();
      binding->view = view;
      guard.widget = plainroot_ui_navigation_drawer_create_v1(
          view->context, node.flex, dispatch_drawer, binding.get());
      if (!guard.widget ||
          plainroot_ui_widget_set_accessible_name_v1(guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_navigation_drawer_set_compact_v1(guard.widget, node.compact_drawer) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not create the navigation drawer";
        return nullptr;
      }
      for (const auto& option : node.options) {
        WidgetGuard item{plainroot_ui_navigation_drawer_item_create_v2(view->context, option.label.data(),
            static_cast<uint32_t>(option.label.size()), option.value, option.icon, 0)};
        if (!item.widget || plainroot_ui_widget_add_child_v1(guard.widget, item.widget) != PLAINROOT_UI_RESULT_OK) {
          *error = std::string(path) + " could not create a drawer destination";
          return nullptr;
        }
        (void)item.release();
      }
      if (plainroot_ui_navigation_drawer_set_value_v1(guard.widget, static_cast<int32_t>(node.number_value)) !=
          PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set its initial destination";
        return nullptr;
      }
      binding->drawer_actions.reserve(node.options.size());
      for (const auto& option : node.options) {
        auto* action = register_link(view, option.action);
        action->widget = guard.widget;
        binding->drawer_actions.emplace_back(option.value, action);
      }
      binding->widget = guard.widget;
      view->actions.push_back(std::move(binding));
      break;
    }
    case NodeType::row_selection:
    case NodeType::button:
    case NodeType::split_button:
    case NodeType::assist_chip:
    case NodeType::suggestion_chip:
    case NodeType::input_chip:
    case NodeType::icon_button:
    case NodeType::fab:
    case NodeType::extended_fab: {
      auto *text_binding = node.binding.empty()
          ? nullptr : find_binding(view, node.binding);
      if (!node.binding.empty() && text_binding == nullptr) {
        *error = std::string(path) + " refers to a missing string binding";
        return nullptr;
      }
      const std::string &text =
          text_binding == nullptr ? node.text : text_binding->value;
      auto binding = std::make_unique<plainroot_toolkit_lua_action_binding>();
      binding->view = view;
      binding->action_id = node.action;
      binding->destination = node.destination;
      binding->arguments.reserve(node.action_arguments.size());
      for (const auto &source : node.action_arguments) {
        plainroot_toolkit_lua_action_binding::Argument argument;
        argument.name = source.name;
        argument.value_type = source.value_type;
        argument.value = source.value;
        binding->arguments.push_back(std::move(argument));
      }
      auto *binding_pointer = binding.get();
      view->actions.push_back(std::move(binding));
      const auto name_length = static_cast<uint32_t>(node.accessible_name.size());
      if (node.type == NodeType::row_selection) {
        guard.widget = plainroot_ui_checkbox_create_v1(view->context,
            text.data(), static_cast<uint32_t>(text.size()), node.checked, node.flex, dispatch_action, binding_pointer);
      } else if (node.type == NodeType::split_button) {
        guard.widget = plainroot_ui_split_button_create_v1(view->context,
            text.data(), static_cast<uint32_t>(text.size()), node.flex,
            dispatch_action, dispatch_secondary_action, binding_pointer);
        auto secondary = std::make_unique<plainroot_toolkit_lua_action_binding>();
        secondary->view = view;
        secondary->widget = guard.widget;
        secondary->action_id = node.secondary_action;
        binding_pointer->secondary = secondary.get();
        view->actions.push_back(std::move(secondary));
      } else if (node.type == NodeType::assist_chip || node.type == NodeType::suggestion_chip) {
        const auto type = node.type == NodeType::assist_chip ? PLAINROOT_UI_CHIP_ASSIST : PLAINROOT_UI_CHIP_SUGGESTION;
        guard.widget = plainroot_ui_chip_create_v2(view->context, type, text.data(), static_cast<uint32_t>(text.size()),
            0, 0, node.flex, dispatch_action, binding_pointer);
      } else if (node.type == NodeType::input_chip) {
        guard.widget = plainroot_ui_input_chip_create_v1(view->context,
            text.data(), static_cast<uint32_t>(text.size()), node.flex, dispatch_action, binding_pointer);
      } else if (node.type == NodeType::icon_button) {
        guard.widget = plainroot_ui_icon_button_create_v1(view->context, node.icon,
            node.accessible_name.data(), name_length, node.flex, dispatch_action, binding_pointer);
      } else if (node.type == NodeType::fab) {
        guard.widget = plainroot_ui_fab_create_v1(view->context, node.icon,
            node.accessible_name.data(), name_length, node.fab_size, node.flex, dispatch_action, binding_pointer);
      } else if (node.type == NodeType::extended_fab) {
        guard.widget = plainroot_ui_extended_fab_create_v1(view->context, node.icon,
            text.data(), static_cast<uint32_t>(text.size()), node.flex, dispatch_action, binding_pointer);
      } else {
        guard.widget = plainroot_ui_button_create_v1(view->context,
            text.data(), static_cast<uint32_t>(text.size()), node.flex, dispatch_action, binding_pointer);
      }
      binding_pointer->widget = guard.widget;
      if (guard.widget != nullptr && (node.type == NodeType::button || node.type == NodeType::split_button) &&
          plainroot_ui_button_set_style_v1(guard.widget, node.style) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set button style";
        return nullptr;
      }
      if (guard.widget != nullptr &&
          plainroot_ui_widget_set_accessible_name_v1(
              guard.widget, node.accessible_name.data(),
              static_cast<uint32_t>(node.accessible_name.size())) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " could not set button accessible name";
        return nullptr;
      }
      if (guard.widget != nullptr && text_binding != nullptr)
        text_binding->widgets.push_back(guard.widget);
      break;
    }
    case NodeType::table: {
      const auto *collection = find_model_collection(view->model_collections, node.model_collection);
      if (collection == nullptr) {
        *error = std::string(path) + " lost its model collection";
        return nullptr;
      }
      std::vector<plainroot_ui_table_column_v1> columns;
      std::vector<std::string_view> fields;
      columns.reserve(node.table_columns.size());
      fields.reserve(node.table_columns.size());
      for (const auto &column : node.table_columns) {
        columns.push_back({sizeof(plainroot_ui_table_column_v1), column.header.data(),
            static_cast<uint32_t>(column.header.size()), column.width_weight});
        fields.push_back(column.field);
      }
      plainroot_ui_widget *table = nullptr;
      guard.widget = plainroot_toolkit_model_table_create_v1(view->context, columns.data(),
          static_cast<uint32_t>(columns.size()), node.accessible_name.data(),
          static_cast<uint32_t>(node.accessible_name.size()), node.flex, &table);
      if (guard.widget == nullptr) break;
      if (!node.classes.empty() && plainroot_ui_widget_set_style_classes_v1(
              table, node.classes.data(), static_cast<uint32_t>(node.classes.size())) != PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " has invalid table CSS classes";
        return nullptr;
      }
      std::string projection_error;
      if (plainroot::toolkit::model::set_table_rows(table, *collection, fields, &projection_error) !=
              PLAINROOT_UI_RESULT_OK) {
        *error = std::string(path) + " " + projection_error;
        return nullptr;
      }
      break;
    }
    case NodeType::repeat:
      *error = std::string(path) + " was not expanded before widget creation";
      return nullptr;
  }

  if (guard.widget == nullptr) {
    *error = std::string(path) + " could not create its UI widget";
    return nullptr;
  }
  if (!node.tooltip_text.empty()) {
    const auto length = static_cast<uint32_t>(node.tooltip_text.size());
    const auto result = node.tooltip_details.empty()
        ? plainroot_ui_widget_set_tooltip_v1(guard.widget, node.tooltip_text.data(), length)
        : plainroot_ui_widget_set_rich_tooltip_v1(guard.widget, node.tooltip_text.data(), length,
              node.tooltip_details.data(), static_cast<uint32_t>(node.tooltip_details.size()));
    if (result != PLAINROOT_UI_RESULT_OK) {
      *error = std::string(path) + " could not set the tooltip";
      return nullptr;
    }
  }
  if (!node.badge_description.empty() && plainroot_ui_widget_set_badge_v1(guard.widget,
      node.badge_label.empty() ? PLAINROOT_UI_BADGE_DOT : PLAINROOT_UI_BADGE_LABEL,
      node.badge_label.data(), static_cast<uint32_t>(node.badge_label.size()), node.badge_description.data(),
      static_cast<uint32_t>(node.badge_description.size())) != PLAINROOT_UI_RESULT_OK) {
    *error = std::string(path) + " could not set the badge";
    return nullptr;
  }
  if (node.type == NodeType::host_slot) {
    const auto [slot, inserted] =
        view->host_slots.emplace(node.slot_id, guard.widget);
    (void)slot;
    if (!inserted) {
      *error = std::string(path) + " duplicates host slot '" + node.slot_id +
               "'";
      return nullptr;
    }
  }
  if (!node.classes.empty() &&
      plainroot_ui_widget_set_style_classes_v1(
          guard.widget, node.classes.data(),
          static_cast<uint32_t>(node.classes.size())) != PLAINROOT_UI_RESULT_OK) {
    *error = std::string(path) + " has invalid CSS classes";
    return nullptr;
  }
  if ((!node.row_visible && plainroot_ui_widget_set_visible_v1(guard.widget, 0)) ||
      (!node.row_enabled && plainroot_ui_widget_set_enabled_v1(guard.widget, 0))) {
    *error = std::string(path) + " could not apply an item condition";
    return nullptr;
  }
  const auto register_state_condition = [&](
      const std::string &key, bool visible_condition) {
    if (key.empty()) return true;
    auto *condition = find_state_condition(view, key);
    if (condition == nullptr) {
      *error = std::string(path) + " lost its Boolean state condition";
      return false;
    }
    const auto result = visible_condition
        ? plainroot_ui_widget_set_visible_v1(
              guard.widget, condition->value ? 1U : 0U)
        : plainroot_ui_widget_set_enabled_v1(
              guard.widget, condition->value ? 1U : 0U);
    if (result != PLAINROOT_UI_RESULT_OK) {
      *error = std::string(path) + " could not apply its state condition";
      return false;
    }
    (visible_condition ? condition->visible_widgets
                       : condition->enabled_widgets)
        .push_back(guard.widget);
    return true;
  };
  if (!register_state_condition(node.visible_state_key, true) ||
      !register_state_condition(node.enabled_state_key, false))
    return nullptr;
  if (!node.repeat_id.empty())
    view->model_repeats.push_back(
        plainroot_toolkit_lua_view::ModelRepeatWidget{node.repeat_id,
                                                      guard.widget});

  if (node.model_key.has_value()) model_row = guard.widget;
  if (model_row) view->widget_rows.emplace(guard.widget, model_row);
  if (node.type == NodeType::image)
    view->images.push_back({node.media.resource, guard.widget, model_row});
  for (size_t index = 0; index < node.children.size(); ++index) {
    std::string child_path;
    if (node.type == NodeType::responsive_view) {
      if (node.responsive_default_index.has_value() &&
          *node.responsive_default_index == index) {
        child_path = std::string(path) + ".default";
      } else {
        const auto rule = std::find_if(
            node.responsive_rules.begin(), node.responsive_rules.end(),
            [index](const ResponsiveRule &entry) {
              return entry.branch_index == index;
            });
        const size_t rule_index = rule == node.responsive_rules.end()
            ? 0U
            : static_cast<size_t>(rule - node.responsive_rules.begin()) + 1U;
        child_path = std::string(path) + ".rules[" +
                     std::to_string(rule_index) + "].view";
      }
    } else {
      child_path = std::string(path) + ".children[" +
                   std::to_string(index + 1) + "]";
    }
    WidgetGuard child{build_node(view, node.children[index], child_path, error, model_row)};
    if (child.widget == nullptr) return nullptr;
    auto *child_widget = child.widget;
    const auto attach = node.type == NodeType::carousel ? plainroot_ui_carousel_add_slide_v1
        : node.header_action_index == index ? plainroot_ui_disclosure_set_header_action_v1
                                           : plainroot_ui_widget_add_child_v1;
    const auto attach_result = attach(guard.widget, child.widget);
    if (attach_result != PLAINROOT_UI_RESULT_OK) {
      *error = child_path + " cannot be attached to its parent";
      return nullptr;
    }
    (void)child.release();
    if (node.type == NodeType::responsive_view) {
      plainroot_ui_result_v1 result = PLAINROOT_UI_RESULT_OK;
      if (node.responsive_default_index.has_value() &&
          *node.responsive_default_index == index)
        result = plainroot_ui_responsive_view_set_default_v1(
            guard.widget, child_widget);
      if (result == PLAINROOT_UI_RESULT_OK) {
        const auto rule = std::find_if(
            node.responsive_rules.begin(), node.responsive_rules.end(),
            [index](const ResponsiveRule &entry) {
              return entry.branch_index == index;
            });
        if (rule != node.responsive_rules.end())
          result = plainroot_ui_responsive_view_add_rule_v1(
              guard.widget, child_widget, &rule->rule);
      }
      if (result != PLAINROOT_UI_RESULT_OK) {
        *error = child_path + " could not configure its responsive branch";
        return nullptr;
      }
    }
    if (node.children[index].model_key.has_value()) {
      const auto row = std::find_if(
          view->model_rows.begin(), view->model_rows.end(),
          [child_widget](const auto &candidate) {
            return candidate.widget == child_widget;
          });
      if (row != view->model_rows.end()) row->parent = guard.widget;
    }
    if (!node.children[index].repeat_id.empty()) {
      const auto repeat = std::find_if(
          view->model_repeats.begin(), view->model_repeats.end(),
          [child_widget](const auto &candidate) {
            return candidate.widget == child_widget;
          });
      if (repeat != view->model_repeats.end()) repeat->parent = guard.widget;
    }
  }
  if (node.initial_tab_index) {
    const auto select = node.type == NodeType::tabs ? plainroot_ui_tabs_set_active_v1
        : node.type == NodeType::carousel ? plainroot_ui_carousel_set_active_v1
                                          : plainroot_ui_view_switcher_set_active_v1;
    if (select(guard.widget, *node.initial_tab_index) != PLAINROOT_UI_RESULT_OK) {
      *error = std::string(path) + " could not select the initial page";
      return nullptr;
    }
  }
  if (!node.page_binding.empty() &&
      !view->page_bindings.try_emplace(node.page_binding, plainroot_toolkit_lua_view::PageBinding{
          guard.widget, node.page_crossfade, is_paged_widget(node.type)}).second) {
    *error = std::string(path) + " has a duplicate page_binding";
    return nullptr;
  }
  if (node.type == NodeType::progress_indicator &&
      !view->progress_indicators.try_emplace(node.binding, guard.widget).second) {
    *error = std::string(path) + " has a duplicate progress binding";
    return nullptr;
  }
  if (is_date_time_picker(node.type) &&
      !view->date_time_pickers.try_emplace(node.binding, guard.widget).second) {
    *error = std::string(path) + " has a duplicate date/time picker binding";
    return nullptr;
  }
  if (node.type == NodeType::form_field) {
    auto *field = find_form_field(view, node.binding);
    if (field == nullptr) {
      *error = std::string(path) + " has no registered validation field";
      return nullptr;
    }
    field->widget = guard.widget;
  }
  if (node.model_key.has_value()) {
    view->model_rows.push_back(plainroot_toolkit_lua_view::ModelRowWidget{
        node.model_collection, node.model_repeat_id, *node.model_key,
        node.model_item_index.value_or(0), guard.widget, nullptr});
  }
  return guard.release();
}

plainroot_toolkit_lua_result_v1
copy_compatible_binding_state(const plainroot_toolkit_lua_view *source,
                              plainroot_toolkit_lua_view *destination,
                              char *error_buffer, size_t error_buffer_size) {
  for (const auto &[id, binding] : source->bindings) {
    const auto found = destination->bindings.find(id);
    if (source->external_form_controller && has_form_field(source, id))
      continue;
    if (binding->row_field || !binding->dirty || binding->state_key_name.size() != 0 ||
        found == destination->bindings.end() ||
        !found->second->state_key_name.empty())
      continue;
    const auto result = plainroot_toolkit_lua_view_set_string_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value.data(), static_cast<uint32_t>(binding->value.size()),
        error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return result;
  }

  for (const auto &[id, binding] : source->boolean_bindings) {
    const auto found = destination->boolean_bindings.find(id);
    if (binding->row_field || !binding->dirty || !binding->state_key_name.empty() ||
        found == destination->boolean_bindings.end() ||
        !found->second->state_key_name.empty())
      continue;
    const auto result = plainroot_toolkit_lua_view_set_boolean_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value ? 1U : 0U, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return result;
  }

  for (const auto &[id, binding] : source->number_bindings) {
    const auto found = destination->number_bindings.find(id);
    if (binding->row_field || !binding->dirty || !binding->state_key_name.empty() ||
        found == destination->number_bindings.end() ||
        !found->second->state_key_name.empty() ||
        found->second->minimum != binding->minimum ||
        found->second->maximum != binding->maximum ||
        found->second->step != binding->step)
      continue;
    const auto result = plainroot_toolkit_lua_view_set_number_v1(
        destination, id.data(), static_cast<uint32_t>(id.size()),
        binding->value, error_buffer, error_buffer_size);
    if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      return result;
  }

  if (!source->external_form_controller &&
      source->form_controller != nullptr &&
      destination->form_controller != nullptr) {
    plainroot_state_form_snapshot *snapshot = nullptr;
    auto state_result = plainroot_state_form_snapshot_acquire_v1(
        source->form_controller.get(), &snapshot);
    if (state_result != PLAINROOT_STATE_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to snapshot local form state for Lua reload");
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    size_t field_count = 0;
    state_result =
        plainroot_state_form_snapshot_field_count_v1(snapshot, &field_count);
    for (size_t index = 0;
         state_result == PLAINROOT_STATE_OK && index < field_count; ++index) {
      plainroot_state_form_field_v1 field{};
      field.struct_size = sizeof(field);
      state_result =
          plainroot_state_form_snapshot_field_v1(snapshot, index, &field);
      if (state_result != PLAINROOT_STATE_OK)
        break;
      const std::string_view name(field.name, field.name_size);
      if (find_form_field(destination, name) == nullptr)
        continue;
      state_result = plainroot_state_form_set_touched_v1(
          destination->form_controller.get(), field.name, field.name_size,
          field.touched);
      if (state_result == PLAINROOT_STATE_UNCHANGED)
        state_result = PLAINROOT_STATE_OK;
    }
    plainroot_state_form_snapshot_release_v1(snapshot);
    if (state_result != PLAINROOT_STATE_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to preserve local form interaction state on reload");
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
  }

  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

void rebind_view_callbacks(plainroot_toolkit_lua_view *view) noexcept {
  for (auto &action : view->actions) action->view = view;
  for (auto &entry : view->bindings) entry.second->view = view;
  for (auto &entry : view->boolean_bindings) entry.second->view = view;
  for (auto &entry : view->number_bindings) entry.second->view = view;
  if (view->state_link != nullptr)
    view->state_link->view = view;
  if (view->lifetime != nullptr)
    view->lifetime->view.store(view, std::memory_order_release);
}

void discard_replacement(
    std::unique_ptr<plainroot_toolkit_lua_view> &replacement,
    plainroot_ui_widget *parent) noexcept {
  if (replacement == nullptr || replacement->root == nullptr) return;
  for (auto &fragment : replacement->dialogs) {
    if (fragment.widget != nullptr &&
        plainroot_ui_widget_destroy_subtree_v1(fragment.widget) !=
            PLAINROOT_UI_RESULT_OK) {
      (void)replacement.release();
      return;
    }
    fragment.widget = nullptr;
  }
  (void)plainroot_ui_widget_remove_child_v1(parent, replacement->root);
  if (plainroot_ui_widget_destroy_subtree_v1(replacement->root) ==
      PLAINROOT_UI_RESULT_OK) {
    replacement->root = nullptr;
  } else {
    // Keep callback records alive if the UI refuses destruction. The view is
    // not published, but leaking it is safer than leaving widget callbacks
    // pointing at freed records.
    (void)replacement.release();
  }
}

std::string model_row_identity(const ModelRowWidget &row) {
  std::string result;
  append_node_signature_part(&result, row.repeat_id);
  append_node_signature_part(&result, row.collection);
  append_node_signature_scalar(&result, row.key);
  return result;
}

const ModelItem *model_row_item(const plainroot_toolkit_lua_view *view,
                                const ModelRowWidget &row) {
  const auto *collection = find_model_collection(view->model_collections,
                                                  row.collection);
  if (collection == nullptr || row.item_index >= collection->items.size())
    return nullptr;
  return &collection->items[row.item_index];
}

bool model_row_content_equal(const plainroot_toolkit_lua_view *left_view,
                             const ModelRowWidget &left,
                             const plainroot_toolkit_lua_view *right_view,
                             const ModelRowWidget &right) {
  if (left.repeat_id != right.repeat_id || left.collection != right.collection ||
      left.key != right.key)
    return false;
  const auto left_template =
      left_view->model_repeat_templates.find(left.repeat_id);
  const auto right_template =
      right_view->model_repeat_templates.find(right.repeat_id);
  if (left_template == left_view->model_repeat_templates.end() ||
      right_template == right_view->model_repeat_templates.end() ||
      left_template->second != right_template->second)
    return false;
  const auto *left_item = model_row_item(left_view, left);
  const auto *right_item = model_row_item(right_view, right);
  return left_item != nullptr && right_item != nullptr &&
      left_item->key == right_item->key &&
      left_item->fields == right_item->fields;
}

plainroot_ui_widget *bound_widget(plainroot_ui_widget *widget) { return widget; }
plainroot_ui_widget *bound_widget(const plainroot_toolkit_lua_boolean_binding::Widget &peer) { return peer.widget; }
plainroot_ui_widget *bound_widget(const std::pair<plainroot_ui_widget *, bool> &peer) { return peer.first; }

struct ModelFocusSnapshot {
  enum class Binding { none, text, boolean, number };
  bool in_row = false;
  std::string repeat_id;
  ModelScalar key;
  size_t position = 0;
  plainroot_ui_widget *widget = nullptr;
  std::vector<ModelScalar> old_keys;
  std::string binding_id;
  Binding binding = Binding::none;
  size_t binding_peer = 0;
  size_t anchor = 0, caret = 0;
  bool editable = false;
};

ModelFocusSnapshot capture_model_focus(
    const plainroot_toolkit_lua_view *view) {
  ModelFocusSnapshot snapshot;
  const auto capture_binding = [&snapshot](const auto &bindings,
                                            ModelFocusSnapshot::Binding kind) {
    for (const auto &[id, binding] : bindings) {
      if (binding->row_field.has_value() != snapshot.in_row) continue;
      for (size_t i = 0; i < binding->widgets.size(); ++i) {
        if (bound_widget(binding->widgets[i]) != snapshot.widget) continue;
        snapshot.binding_id = id;
        snapshot.binding = kind;
        snapshot.binding_peer = i;
        return true;
      }
    }
    return false;
  };
  for (const auto &row : view->model_rows) {
    auto *focused = focused_widget_in_subtree(row.widget);
    if (focused == nullptr) continue;
    snapshot.in_row = true;
    snapshot.repeat_id = row.repeat_id;
    snapshot.key = row.key;
    snapshot.widget = focused;
    for (const auto &same_repeat : view->model_rows) {
      if (same_repeat.repeat_id != row.repeat_id) continue;
      if (same_repeat.widget == row.widget)
        snapshot.position = snapshot.old_keys.size();
      snapshot.old_keys.push_back(same_repeat.key);
    }
    break;
  }
  if (!snapshot.in_row) snapshot.widget = focused_widget_in_subtree(view->root);
  if (snapshot.widget != nullptr) {
    using Binding = ModelFocusSnapshot::Binding;
    if (capture_binding(view->bindings, Binding::text)) {
      plainroot_ui_accessible_details_v1 detail{};
      detail.struct_size = sizeof(detail);
      if (!plainroot_ui_widget_accessible_details_v1(snapshot.widget, &detail)) {
        snapshot.editable = detail.editable;
        snapshot.caret = detail.caret_byte;
        snapshot.anchor = detail.anchor_byte;
      }
    } else if (!capture_binding(view->boolean_bindings, Binding::boolean)) {
      capture_binding(view->number_bindings, Binding::number);
    }
  }
  return snapshot;
}

size_t find_model_row(const plainroot_toolkit_lua_view *view,
                      std::string_view repeat_id, const ModelScalar &key) {
  for (size_t index = 0; index < view->model_rows.size(); ++index) {
    const auto &row = view->model_rows[index];
    if (row.repeat_id == repeat_id && row.key == key) return index;
  }
  return std::numeric_limits<size_t>::max();
}

const ModelRepeatWidget *find_model_repeat(
    const plainroot_toolkit_lua_view *view, std::string_view repeat_id) {
  const auto found = std::find_if(
      view->model_repeats.begin(), view->model_repeats.end(),
      [repeat_id](const auto &repeat) { return repeat.id == repeat_id; });
  return found == view->model_repeats.end() ? nullptr : &*found;
}

void restore_model_focus(const plainroot_toolkit_lua_view *view,
                         const ModelFocusSnapshot &snapshot) {
  if (snapshot.widget == nullptr) return;
  const auto restore_binding = [&](const auto &bindings) {
    auto binding = bindings.find(snapshot.binding_id);
    if (binding == bindings.end() || binding->second->widgets.empty() ||
        binding->second->row_field.has_value() != snapshot.in_row)
      return false;
    const auto &peers = binding->second->widgets;
    auto *widget = bound_widget(peers[std::min(snapshot.binding_peer, peers.size() - 1)]);
    if (plainroot_ui_widget_accessibility_perform_action_v1(widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS))
      return false;
    if (snapshot.editable) {
      plainroot_ui_accessible_details_v1 detail{};
      detail.struct_size = sizeof(detail);
      if (!plainroot_ui_widget_accessible_details_v1(widget, &detail) && detail.editable) {
        auto boundary = [&](size_t index) {
          index = std::min(index, detail.text_length);
          while (index && index < detail.text_length &&
                 (static_cast<unsigned char>(detail.text_utf8[index]) & 0xc0) == 0x80) --index;
          return index;
        };
        plainroot_ui_widget_accessible_select_text_v1(widget, boundary(snapshot.anchor), boundary(snapshot.caret));
      }
    }
    return true;
  };
  const auto restore_bound_widget = [&] {
    switch (snapshot.binding) {
    case ModelFocusSnapshot::Binding::text: return restore_binding(view->bindings);
    case ModelFocusSnapshot::Binding::boolean: return restore_binding(view->boolean_bindings);
    case ModelFocusSnapshot::Binding::number: return restore_binding(view->number_bindings);
    case ModelFocusSnapshot::Binding::none: return false;
    }
    return false;
  };
  // Replacing a collection also replaces bound controls outside its repeat.
  if (!snapshot.in_row) {
    (void)restore_bound_widget();
    return;
  }
  const size_t same_row = find_model_row(view, snapshot.repeat_id, snapshot.key);
  if (same_row != std::numeric_limits<size_t>::max()) {
    auto *row = view->model_rows[same_row].widget;
    if (widget_in_subtree(row, snapshot.widget) &&
        plainroot_ui_widget_accessibility_perform_action_v1(
            snapshot.widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
            PLAINROOT_UI_RESULT_OK)
      return;
    if (restore_bound_widget() || try_focus_subtree(row, false)) return;
  }

  for (size_t index = snapshot.position + 1;
       index < snapshot.old_keys.size(); ++index) {
    const size_t target = find_model_row(view, snapshot.repeat_id,
                                         snapshot.old_keys[index]);
    if (target != std::numeric_limits<size_t>::max() &&
        try_focus_subtree(view->model_rows[target].widget, false))
      return;
  }
  for (size_t index = snapshot.position; index > 0; --index) {
    const size_t target = find_model_row(view, snapshot.repeat_id,
                                         snapshot.old_keys[index - 1]);
    if (target != std::numeric_limits<size_t>::max() &&
        try_focus_subtree(view->model_rows[target].widget, false))
      return;
  }

  const auto *repeat = find_model_repeat(view, snapshot.repeat_id);
  if (repeat == nullptr || repeat->parent == nullptr ||
      repeat->widget == view->root)
    return;
  focus_adjacent_widget(repeat->parent, repeat->widget);
}

struct ModelRowReconciliation {
  std::unordered_set<std::string> kept_row_ids;
  std::vector<plainroot_ui_widget *> candidate_widgets;
  std::vector<plainroot_ui_widget *> selected_widgets;
  std::vector<uint8_t> candidate_alive;
  std::vector<size_t> duplicate_candidate_indices;
  std::vector<plainroot_toolkit_lua_action_binding *>
      duplicate_candidate_actions;
  std::vector<std::pair<size_t, plainroot_toolkit_lua_action_binding *>>
      transferred_actions;
  bool rows_applied = false;
  bool actions_transferred = false;
  std::vector<plainroot_toolkit_lua_view::ImageBinding> images;
};

bool prepare_model_row_reconciliation(
    const plainroot_toolkit_lua_view *current,
    plainroot_toolkit_lua_view *replacement,
    ModelRowReconciliation *plan, std::string *error) {
  std::unordered_map<std::string, size_t> old_rows_by_identity;
  old_rows_by_identity.reserve(current->model_rows.size());
  for (size_t index = 0; index < current->model_rows.size(); ++index) {
    if (!old_rows_by_identity.emplace(
             model_row_identity(current->model_rows[index]), index)
             .second) {
      *error = "current model rows contain duplicate repeat keys";
      return false;
    }
  }

  plan->candidate_widgets.reserve(replacement->model_rows.size());
  plan->selected_widgets.reserve(replacement->model_rows.size());
  plan->candidate_alive.assign(replacement->model_rows.size(), 1U);
  for (const auto &row : replacement->model_rows) {
    plan->candidate_widgets.push_back(row.widget);
    plan->selected_widgets.push_back(row.widget);
  }
  // The published snapshot is authoritative. Rebuild rows whose widgets
  // contain outstanding edits even if the host re-publishes the old fields.
  std::unordered_set<std::string> dirty_rows;
  const auto collect_dirty_rows = [&](const auto &bindings) {
    for (const auto &[id, binding] : bindings)
      if (binding->row_field && binding->dirty) dirty_rows.insert(binding->row_field->row_id);
  };
  collect_dirty_rows(current->bindings);
  collect_dirty_rows(current->boolean_bindings);
  collect_dirty_rows(current->number_bindings);
  std::unordered_set<plainroot_ui_widget *> stale_condition_rows;
  for (const auto &condition : replacement->state_conditions) {
    const auto previous = std::ranges::find(current->state_conditions, condition.state_key_name,
        &plainroot_toolkit_lua_state_condition::state_key_name);
    if (previous == current->state_conditions.end() || previous->value == condition.value) continue;
    const auto mark_stale = [&](const auto &widgets) {
      for (auto *widget : widgets) {
        const auto it = current->widget_rows.find(widget);
        if (it != current->widget_rows.end()) stale_condition_rows.insert(it->second);
      }
    };
    mark_stale(previous->visible_widgets);
    mark_stale(previous->enabled_widgets);
  }
  for (size_t new_index = 0; new_index < replacement->model_rows.size();
       ++new_index) {
    const auto &row = replacement->model_rows[new_index];
    const auto identity = model_row_identity(row);
    if (dirty_rows.contains(identity)) continue;
    const auto found = old_rows_by_identity.find(identity);
    if (found == old_rows_by_identity.end()) continue;
    const size_t old_index = found->second;
    if (stale_condition_rows.contains(current->model_rows[old_index].widget)) continue;
    if (!model_row_content_equal(current, current->model_rows[old_index],
                                 replacement, row))
      continue;
    plan->selected_widgets[new_index] = current->model_rows[old_index].widget;
    plan->duplicate_candidate_indices.push_back(new_index);
    plan->kept_row_ids.insert(identity);
  }

  std::unordered_set<plainroot_ui_widget *> kept_widgets, discarded_widgets;
  for (const auto index : plan->duplicate_candidate_indices) {
    kept_widgets.insert(plan->selected_widgets[index]);
    discarded_widgets.insert(plan->candidate_widgets[index]);
  }
  auto in_rows = [](const auto &widgets, const auto &roots, plainroot_ui_widget *widget) {
    const auto it = widgets.find(widget);
    return it != widgets.end() && roots.contains(it->second);
  };
  const auto discarded = [&](plainroot_ui_widget *widget) {
    return in_rows(replacement->widget_rows, discarded_widgets, widget);
  };
  const auto retained = [&](plainroot_ui_widget *widget) {
    return in_rows(current->widget_rows, kept_widgets, widget);
  };
  for (const auto &action : replacement->actions)
    if (action && discarded(action->widget)) plan->duplicate_candidate_actions.push_back(action.get());
  for (size_t i = 0; i < current->actions.size(); ++i) {
    const auto &action = current->actions[i];
    if (action && retained(action->widget)) plan->transferred_actions.emplace_back(i, action.get());
  }
  replacement->actions.reserve(replacement->actions.size() +
                                plan->transferred_actions.size());
  plan->images.reserve(replacement->images.size() + current->images.size());
  for (const auto& image : replacement->images) {
    const bool discarded = std::ranges::any_of(plan->duplicate_candidate_indices,
        [&](size_t index) { return plan->candidate_widgets[index] == image.model_row; });
    if (!discarded) plan->images.push_back(image);
  }
  for (const auto& image : current->images)
    if (image.model_row &&
        std::ranges::find(plan->selected_widgets, image.model_row) != plan->selected_widgets.end())
      plan->images.push_back(image);
  // Candidate controls are about to be destroyed for retained rows. Subscribe
  // their surviving counterparts to the replacement view's state listener.
  for (auto &condition : replacement->state_conditions) {
    const auto previous = std::ranges::find(current->state_conditions, condition.state_key_name,
        &plainroot_toolkit_lua_state_condition::state_key_name);
    if (previous == current->state_conditions.end()) continue;
    const auto remap = [&](auto &widgets, const auto &old_widgets) {
      std::erase_if(widgets, discarded);
      for (auto *widget : old_widgets)
        if (retained(widget)) widgets.push_back(widget);
    };
    remap(condition.visible_widgets, previous->visible_widgets);
    remap(condition.enabled_widgets, previous->enabled_widgets);
  }
  std::erase_if(replacement->widget_rows, [&](const auto &entry) { return discarded_widgets.contains(entry.second); });
  for (const auto &entry : current->widget_rows)
    if (kept_widgets.contains(entry.second)) replacement->widget_rows.insert(entry);
  return true;
}

void restore_candidate_rows(
    plainroot_toolkit_lua_view *replacement,
    const ModelRowReconciliation &plan) noexcept {
  for (size_t index = 0; index < plan.candidate_widgets.size(); ++index) {
    if (plan.candidate_alive[index] == 0U) continue;
    const auto &row = replacement->model_rows[index];
    (void)plainroot_ui_widget_add_child_v1(row.parent,
                                           plan.candidate_widgets[index]);
  }
}

void restore_current_rows(
    plainroot_toolkit_lua_view *current) noexcept {
  for (const auto &row : current->model_rows)
    (void)plainroot_ui_widget_add_child_v1(row.parent, row.widget);
}

void reset_candidate_row_records(
    plainroot_toolkit_lua_view *replacement,
    const ModelRowReconciliation &plan) noexcept {
  for (size_t index = 0; index < replacement->model_rows.size(); ++index) {
    replacement->model_rows[index].widget = plan.candidate_widgets[index];
    // The replacement's repeat wrapper remains the model row parent.
  }
}

void rollback_model_rows(plainroot_toolkit_lua_view *current,
                         plainroot_toolkit_lua_view *replacement,
                         const ModelRowReconciliation &plan) noexcept {
  for (size_t index = plan.selected_widgets.size(); index > 0; --index) {
    const size_t row_index = index - 1;
    (void)plainroot_ui_widget_remove_child_v1(
        replacement->model_rows[row_index].parent,
        plan.selected_widgets[row_index]);
  }
  restore_current_rows(current);
  restore_candidate_rows(replacement, plan);
  reset_candidate_row_records(replacement, plan);
}

void transfer_model_row_actions(
    plainroot_toolkit_lua_view *current,
    plainroot_toolkit_lua_view *replacement,
    ModelRowReconciliation *plan) noexcept {
  for (const auto &[index, binding] : plan->transferred_actions) {
    (void)binding;
    replacement->actions.push_back(std::move(current->actions[index]));
  }
  plan->actions_transferred = true;
}

void restore_model_row_actions(
    plainroot_toolkit_lua_view *current,
    plainroot_toolkit_lua_view *replacement,
    ModelRowReconciliation *plan) noexcept {
  if (!plan->actions_transferred) return;
  for (const auto &[index, binding] : plan->transferred_actions) {
    const auto found = std::find_if(
        replacement->actions.begin(), replacement->actions.end(),
        [binding](const auto &candidate) {
          return candidate.get() == binding;
        });
    if (found != replacement->actions.end())
      current->actions[index] = std::move(*found);
  }
  plan->actions_transferred = false;
}

bool apply_model_row_reconciliation(
    plainroot_toolkit_lua_view *current,
    plainroot_toolkit_lua_view *replacement,
    ModelRowReconciliation *plan, std::string *error) {
  for (const auto &row : current->model_rows) {
    if (row.parent == nullptr || row.widget == nullptr) {
      *error = "current model row has no attached repeat parent";
      return false;
    }
  }
  for (const auto &row : replacement->model_rows) {
    if (row.parent == nullptr || row.widget == nullptr) {
      *error = "replacement model row has no attached repeat parent";
      return false;
    }
  }

  for (size_t index = replacement->model_rows.size(); index > 0; --index) {
    const auto &row = replacement->model_rows[index - 1];
    if (plainroot_ui_widget_remove_child_v1(row.parent, row.widget) !=
        PLAINROOT_UI_RESULT_OK) {
      restore_candidate_rows(replacement, *plan);
      *error = "unable to stage replacement model rows";
      return false;
    }
  }
  for (size_t index = current->model_rows.size(); index > 0; --index) {
    const auto &row = current->model_rows[index - 1];
    if (plainroot_ui_widget_remove_child_v1(row.parent, row.widget) !=
        PLAINROOT_UI_RESULT_OK) {
      restore_current_rows(current);
      restore_candidate_rows(replacement, *plan);
      *error = "unable to detach current model rows for reconciliation";
      return false;
    }
  }

  size_t attached_rows = 0;
  for (size_t index = 0; index < replacement->model_rows.size(); ++index) {
    const auto &row = replacement->model_rows[index];
    if (plainroot_ui_widget_add_child_v1(row.parent,
                                         plan->selected_widgets[index]) !=
        PLAINROOT_UI_RESULT_OK) {
      for (size_t attached = attached_rows; attached > 0; --attached) {
        const size_t attached_index = attached - 1;
        (void)plainroot_ui_widget_remove_child_v1(
            replacement->model_rows[attached_index].parent,
            plan->selected_widgets[attached_index]);
      }
      restore_current_rows(current);
      restore_candidate_rows(replacement, *plan);
      *error = "unable to order reconciled model rows";
      return false;
    }
    ++attached_rows;
  }
  for (size_t index = 0; index < replacement->model_rows.size(); ++index)
    replacement->model_rows[index].widget = plan->selected_widgets[index];

  for (const size_t index : plan->duplicate_candidate_indices) {
    if (plainroot_ui_widget_destroy_subtree_v1(
            plan->candidate_widgets[index]) != PLAINROOT_UI_RESULT_OK) {
      rollback_model_rows(current, replacement, *plan);
      *error = "unable to discard superseded model row widgets";
      return false;
    }
    plan->candidate_alive[index] = 0U;
  }
  std::erase_if(replacement->actions, [plan](const auto &action) {
    return action != nullptr &&
        std::find(plan->duplicate_candidate_actions.begin(),
                  plan->duplicate_candidate_actions.end(), action.get()) !=
            plan->duplicate_candidate_actions.end();
  });
  replacement->images = std::move(plan->images);
  plan->rows_applied = true;
  return true;
}

void rollback_model_row_reconciliation(
    plainroot_toolkit_lua_view *current,
    plainroot_toolkit_lua_view *replacement,
    ModelRowReconciliation *plan) noexcept {
  restore_model_row_actions(current, replacement, plan);
  if (plan->rows_applied) {
    rollback_model_rows(current, replacement, *plan);
    plan->rows_applied = false;
  }
}

plainroot_toolkit_lua_result_v1 create_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, plainroot_toolkit_lua_view **output,
    char *error_buffer, size_t error_buffer_size);

plainroot_toolkit_lua_result_v1 replace_view(
    plainroot_toolkit_lua_view *view,
    const std::vector<ModelCollection> &model_collections,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr || view->context == nullptr || view->parent == nullptr ||
      view->root == nullptr || view->source_path.empty()) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view is not reloadable");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  if (view->dispatching_row_edit) {
    set_error(error_buffer, error_buffer_size, "defer view replacement or destruction until the row edit returns");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  if (!view->dialogs.empty()) {
    uint8_t modal_open = 0;
    if (plainroot_ui_context_has_modal_v1(view->context, &modal_open) !=
            PLAINROOT_UI_RESULT_OK ||
        modal_open != 0) {
      set_error(error_buffer, error_buffer_size,
                "cannot reload a Lua view while a modal is open");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
  }

  std::unique_ptr<plainroot_toolkit_lua_view> replacement;
  try {
    PublicModelStorage public_models(model_collections);
    plainroot_toolkit_lua_view_options_v1 options{};
    options.struct_size = sizeof(options);
    options.maximum_nodes = view->maximum_nodes;
    options.maximum_depth = view->maximum_depth;
    options.translate = view->translate;
    options.action = view->action;
    options.action_event = view->action_event;
    options.action_event_v2 = view->action_event_v2;
    options.action_result = view->action_result;
    options.row_edit = view->row_edit;
    options.route = view->route;
    options.user_data = view->user_data;
    options.application = view->application;
    options.state_store = view->state_store;
    options.form_controller = view->external_form_controller
        ? view->form_controller.get() : nullptr;
    options.model_collections = public_models.collections.empty()
        ? nullptr : public_models.collections.data();
    options.model_collection_count =
        static_cast<uint32_t>(public_models.collections.size());

    std::vector<std::vector<
        plainroot_toolkit_lua_action_argument_definition_v1>> action_arguments;
    std::vector<plainroot_toolkit_lua_action_definition_v1> action_definitions;
    action_arguments.reserve(view->action_definitions.size());
    action_definitions.reserve(view->action_definitions.size());
    for (const auto &source : view->action_definitions) {
      action_arguments.emplace_back();
      auto &arguments = action_arguments.back();
      arguments.reserve(source.arguments.size());
      for (const auto &source_argument : source.arguments) {
        plainroot_toolkit_lua_action_argument_definition_v1 argument{};
        argument.struct_size = sizeof(argument);
        argument.name_utf8 = source_argument.name.data();
        argument.name_length = static_cast<uint32_t>(source_argument.name.size());
        argument.value_type = source_argument.value_type;
        arguments.push_back(argument);
      }
      plainroot_toolkit_lua_action_definition_v1 definition{};
      definition.struct_size = sizeof(definition);
      definition.action_id_utf8 = source.action_id.data();
      definition.action_id_length = static_cast<uint32_t>(source.action_id.size());
      definition.arguments = arguments.empty() ? nullptr : arguments.data();
      definition.argument_count = static_cast<uint32_t>(arguments.size());
      action_definitions.push_back(definition);
    }
    options.action_definitions = action_definitions.empty()
        ? nullptr : action_definitions.data();
    options.action_definition_count =
        static_cast<uint32_t>(action_definitions.size());

    std::vector<plainroot_toolkit_lua_route_definition_v1> route_definitions;
    route_definitions.reserve(view->route_definitions.size());
    for (const auto &source : view->route_definitions) {
      plainroot_toolkit_lua_route_definition_v1 definition{};
      definition.struct_size = sizeof(definition);
      definition.route_id_utf8 = source.route_id.data();
      definition.route_id_length =
          static_cast<uint32_t>(source.route_id.size());
      route_definitions.push_back(definition);
    }
    options.route_definitions = route_definitions.empty()
        ? nullptr : route_definitions.data();
    options.route_definition_count =
        static_cast<uint32_t>(route_definitions.size());

    plainroot_toolkit_lua_view *replacement_raw = nullptr;
    const auto create_result = create_view(
        view->context, view->parent, view->source_path.c_str(), &options,
        view->manifest.get(), view->resource_id, &replacement_raw,
        error_buffer, error_buffer_size);
    if (create_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) return create_result;
    replacement.reset(replacement_raw);

    const auto state_result = copy_compatible_binding_state(
        view, replacement.get(), error_buffer, error_buffer_size);
    if (state_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      discard_replacement(replacement, view->parent);
      return state_result;
    }

    replacement->string_changed = view->string_changed;
    replacement->string_changed_user_data = view->string_changed_user_data;
    replacement->boolean_changed = view->boolean_changed;
    replacement->boolean_changed_user_data = view->boolean_changed_user_data;
    replacement->number_changed = view->number_changed;
    replacement->number_changed_user_data = view->number_changed_user_data;

    if (view->validation_attempted) {
      bool form_valid = false;
      std::string validation_error;
      const auto validation_result =
          validate_form(replacement.get(), &form_valid, &validation_error);
      if (validation_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        discard_replacement(replacement, view->parent);
        set_error(error_buffer, error_buffer_size, validation_error);
        return validation_result;
      }
    }

    const ModelFocusSnapshot focus_snapshot = capture_model_focus(view);
    ModelRowReconciliation row_reconciliation;
    std::string reconciliation_error;
    if (!prepare_model_row_reconciliation(view, replacement.get(),
                                          &row_reconciliation,
                                          &reconciliation_error) ||
        !apply_model_row_reconciliation(view, replacement.get(),
                                        &row_reconciliation,
                                        &reconciliation_error)) {
      restore_model_focus(view, focus_snapshot);
      discard_replacement(replacement, view->parent);
      set_error(error_buffer, error_buffer_size, reconciliation_error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    transfer_model_row_actions(view, replacement.get(), &row_reconciliation);

    if (plainroot_ui_widget_destroy_subtree_v1(view->root) !=
        PLAINROOT_UI_RESULT_OK) {
      rollback_model_row_reconciliation(view, replacement.get(),
                                         &row_reconciliation);
      restore_model_focus(view, focus_snapshot);
      discard_replacement(replacement, view->parent);
      set_error(error_buffer, error_buffer_size,
                "unable to replace toolkit Lua view while its subtree is active");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    for (auto &fragment : view->dialogs) {
      if (fragment.widget != nullptr &&
          plainroot_ui_widget_destroy_subtree_v1(fragment.widget) !=
              PLAINROOT_UI_RESULT_OK) {
        rollback_model_row_reconciliation(view, replacement.get(),
                                           &row_reconciliation);
        set_error(error_buffer, error_buffer_size,
                  "unable to replace toolkit Lua dialog fragments");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
      fragment.widget = nullptr;
    }
    // All fallible widget replacement steps have succeeded. The old binding
    // records contain the callbacks installed on surviving controls.
    const auto retain_bindings = [&](auto &old, auto &next) {
      for (auto &[id, binding] : next) {
        if (binding->row_field && row_reconciliation.kept_row_ids.contains(binding->row_field->row_id))
          binding.swap(old.find(id)->second);
      }
    };
    retain_bindings(view->bindings, replacement->bindings);
    retain_bindings(view->boolean_bindings, replacement->boolean_bindings);
    retain_bindings(view->number_bindings, replacement->number_bindings);
    if (view->lifetime != nullptr)
      view->lifetime->view.store(nullptr, std::memory_order_release);

    static_assert(std::is_nothrow_move_assignable_v<
                  plainroot_toolkit_lua_view>);
    *view = std::move(*replacement);
    replacement->root = nullptr;
    rebind_view_callbacks(view);
    restore_model_focus(view, focus_snapshot);
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    discard_replacement(replacement, view->parent);
    set_error(error_buffer, error_buffer_size,
              "out of memory while replacing toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    discard_replacement(replacement, view->parent);
    set_error(error_buffer, error_buffer_size,
              "unexpected error while replacing toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

}  // namespace

extern "C" uint32_t plainroot_toolkit_lua_abi_version(void) {
  return PLAINROOT_TOOLKIT_LUA_ABI_VERSION;
}

namespace {

plainroot_toolkit_lua_result_v1 create_view(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, plainroot_toolkit_lua_view **output,
    char *error_buffer, size_t error_buffer_size) {
  if (output != nullptr) *output = nullptr;
  plainroot_toolkit_lua_view_options_v1 copied_options{};
  if (options != nullptr) {
    const uint32_t provided_size = options->struct_size;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, application)) {
      set_error(error_buffer, error_buffer_size,
                "invalid toolkit Lua view options size");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    std::memcpy(&copied_options, options,
                std::min<size_t>(provided_size,
                                 sizeof(copied_options)));
    if (provided_size < offsetof(plainroot_toolkit_lua_view_options_v1, row_edit) + sizeof(copied_options.row_edit))
      copied_options.row_edit = nullptr;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, action_event) +
            sizeof(copied_options.action_event))
      copied_options.action_event = nullptr;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, action_event_v2) +
            sizeof(copied_options.action_event_v2)) {
      copied_options.action_event_v2 = nullptr;
      copied_options.action_result = nullptr;
    }
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, action_definitions) +
            sizeof(copied_options.action_definitions))
      copied_options.action_definitions = nullptr;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1,
                 action_definition_count) +
            sizeof(copied_options.action_definition_count))
      copied_options.action_definition_count = 0;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, route) +
            sizeof(copied_options.route))
      copied_options.route = nullptr;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1, route_definitions) +
            sizeof(copied_options.route_definitions))
      copied_options.route_definitions = nullptr;
    if (provided_size <
        offsetof(plainroot_toolkit_lua_view_options_v1,
                 route_definition_count) +
            sizeof(copied_options.route_definition_count))
      copied_options.route_definition_count = 0;
    options = &copied_options;
  }
  if (context == nullptr || parent == nullptr || path_utf8 == nullptr ||
      path_utf8[0] == '\0' || output == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua view arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    std::unique_ptr<const plainroot_toolkit_lua_application_manifest, ManifestRelease> manifest_owner;
    std::vector<plainroot_toolkit_lua_route_definition_v1> manifest_routes;
    if (manifest != nullptr) {
      plainroot::toolkit::lua::retain_manifest(manifest);
      manifest_owner.reset(manifest);
      if (!plainroot::toolkit::lua::manifest_route_schema(manifest, &manifest_routes)) {
        set_error(error_buffer, error_buffer_size, "unable to read manifest routes");
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
      copied_options.route_definitions = manifest_routes.data();
      copied_options.route_definition_count = static_cast<uint32_t>(manifest_routes.size());
      options = &copied_options;
    }
    std::string error;
    std::vector<plainroot_toolkit_lua_action_definition> action_definitions;
    std::vector<plainroot_toolkit_lua_route_definition> route_definitions;
    std::vector<ModelCollection> model_collections;
    if (!copy_action_definitions(options, &action_definitions, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    if (!copy_route_definitions(options, &route_definitions, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    if (options != nullptr &&
        !copy_model_collections(options->model_collections,
                                options->model_collection_count,
                                &model_collections, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    if (manifest != nullptr && !plainroot::toolkit::lua::manifest_models_match(
                                    manifest, model_collections, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    const bool has_action_event = options != nullptr &&
        (options->action_event != nullptr ||
         options->action_event_v2 != nullptr);
    const bool has_route_callback =
        options != nullptr && options->route != nullptr;
    if ((options != nullptr && options->action_event != nullptr &&
         options->action_event_v2 != nullptr) ||
        (has_action_event && options->action != nullptr)) {
      set_error(error_buffer, error_buffer_size,
                "provide either the v1 action callback or action-event callback");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    if (options != nullptr && options->action_result != nullptr &&
        options->action_event_v2 == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "action result notifications require the v2 action handler");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }
    uint32_t maximum_nodes = options == nullptr || options->maximum_nodes == 0
        ? kDefaultMaximumNodes : options->maximum_nodes;
    uint32_t maximum_depth = options == nullptr || options->maximum_depth == 0
        ? kDefaultMaximumDepth : options->maximum_depth;
    if (maximum_nodes > kHardMaximumNodes || maximum_nodes == 0 ||
        maximum_depth > kHardMaximumDepth || maximum_depth == 0) {
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua view limits exceed their hard maximum");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }

    plainroot::config::Document document;
    std::string load_error;
    const bool loaded = manifest == nullptr
        ? plainroot::config::Document::load_lua(path_utf8, &document, &load_error)
        : plainroot::config::Document::load_lua_at(
              plainroot_toolkit_lua_application_manifest_get_directory_root_v1(manifest),
              path_utf8, &document, &load_error);
    if (!loaded) {
      set_error(error_buffer, error_buffer_size, load_error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_LOAD_ERROR;
    }

    const Value root = document.root();
    if (!object_keys_are(root,
                         {"api_version", "root", "components", "navigation",
                          "dialogs"},
                         "document", &error) ||
        !object_has(root, "api_version") || !object_has(root, "root")) {
      if (error.empty()) error = "document requires api_version and root";
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    int64_t api_version = 0;
    if (!root.get("api_version").integer(&api_version) || api_version != 1) {
      set_error(error_buffer, error_buffer_size,
                "document.api_version must be the integer 1");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    LuaNavigationManifest navigation;
    if (object_has(root, "navigation") &&
        !parse_navigation_manifest(root.get("navigation"), options,
                                   route_definitions,
                                   &navigation, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    ComponentDefinitions components;
    if (object_has(root, "components") &&
        !parse_component_definitions(root.get("components"), &components,
                                     &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }

    plainroot_toolkit_lua_view_options_v1 validation_options{};
    const plainroot_toolkit_lua_view_options_v1 *validation_options_pointer =
        nullptr;
    if (options != nullptr) {
      std::memcpy(&validation_options, options,
                  std::min<size_t>(options->struct_size,
                                   sizeof(validation_options)));
      validation_options.translate = nullptr;
      validation_options.application = nullptr;
      validation_options.state_store = nullptr;
      validation_options_pointer = &validation_options;
    }
    uint32_t validated_component_nodes = 0;
    for (const auto &[name, definition] : components) {
      if (contains_model_item_reference(definition.root)) continue;
      Node validated_component;
      std::vector<std::string> component_stack{name};
      const std::string component_path = "components." + name + ".root";
      if (!parse_node(definition.root, component_path, 1, maximum_depth,
                      kHardMaximumNodes, &validated_component_nodes,
                      validation_options_pointer, components, model_collections,
                      nullptr, &definition.parameters, &component_stack,
                      &validated_component, &error)) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
    }

    Node descriptor;
    std::vector<std::pair<std::string, Node>> dialog_descriptors;
    uint32_t node_count = 0;
    std::vector<std::string> component_stack;
    if (!parse_node(root.get("root"), "root", 1, maximum_depth,
                    maximum_nodes, &node_count, options, components,
                    model_collections, nullptr, nullptr, &component_stack,
                    &descriptor, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    if (object_has(root, "dialogs")) {
      const Value dialogs = root.get("dialogs");
      if ((dialogs.type() != PLAINROOT_CONFIG_VALUE_OBJECT &&
           dialogs.type() != PLAINROOT_CONFIG_VALUE_EMPTY_TABLE) ||
          dialogs.size() > 16) {
        set_error(error_buffer, error_buffer_size,
                  "document.dialogs must be an object with at most 16 entries");
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
      dialog_descriptors.reserve(dialogs.size());
      for (size_t index = 0; index < dialogs.size(); ++index) {
        const std::string id(dialogs.key_at(index));
        if (!valid_identifier(id)) {
          set_error(error_buffer, error_buffer_size,
                    "dialog fragment names must be identifiers");
          return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
        }
        dialog_descriptors.emplace_back(id, Node{});
        auto &[fragment_id, fragment_node] = dialog_descriptors.back();
        const std::string fragment_path = "dialogs." + fragment_id;
        if (!parse_node(dialogs.member_at(index), fragment_path, 1,
                        maximum_depth, maximum_nodes, &node_count, options,
                        components, model_collections, nullptr, nullptr,
                        &component_stack, &fragment_node, &error) ||
            !validate_action_nodes(&fragment_node, action_definitions,
                                   route_definitions, has_action_event,
                                   has_route_callback, &error)) {
          set_error(error_buffer, error_buffer_size, error);
          return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
        }
      }
    }
    if (!validate_action_nodes(&descriptor, action_definitions,
                               route_definitions, has_action_event,
                               has_route_callback, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    uint32_t expanded_nodes = 0;
    size_t expanded_model_bytes = 0;
    std::unordered_map<std::string, std::string> model_repeat_templates;
    if (!expand_repeats(&descriptor, model_collections, maximum_nodes,
                        &expanded_nodes, &expanded_model_bytes,
                        &model_repeat_templates, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    for (auto &[id, fragment] : dialog_descriptors) {
      if (!expand_repeats(&fragment, model_collections, maximum_nodes,
                          &expanded_nodes, &expanded_model_bytes,
                          &model_repeat_templates, &error)) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
      }
    }

    std::unordered_set<std::string> host_slot_ids;
    std::unordered_set<std::string> progress_binding_ids;
    std::unordered_set<std::string> picker_binding_ids;
    const auto collect_native_bindings = [&](const auto &self,
                                        const Node &node) -> bool {
      if (node.type == NodeType::host_slot &&
          !host_slot_ids.insert(node.slot_id).second) {
        error = "view contains duplicate host slot '" + node.slot_id + "'";
        return false;
      }
      if (node.type == NodeType::progress_indicator &&
          !progress_binding_ids.insert(node.binding).second) {
        error = "view contains duplicate progress binding '" + node.binding + "'";
        return false;
      }
      if (is_date_time_picker(node.type) && !picker_binding_ids.insert(node.binding).second) {
        error = "view contains duplicate date/time picker binding '" + node.binding + "'";
        return false;
      }
      for (const auto &child : node.children)
        if (!self(self, child)) return false;
      return true;
    };
    if (!collect_native_bindings(collect_native_bindings, descriptor)) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    for (const auto &[id, fragment] : dialog_descriptors) {
      if (!collect_native_bindings(collect_native_bindings, fragment)) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
    }

    bool has_action = false;
    bool has_submit = false;
    bool has_route = false;
    const auto inspect_actions = [&](const auto &self, const Node &node) -> void {
      if (is_action_button(node.type)) {
        has_action |= node.destination.empty();
        has_route |= !node.destination.empty();
      }
      has_action |= node.type == NodeType::link || node.type == NodeType::navigation_drawer ||
          std::ranges::any_of(node.spans, [](const auto& span) { return !span.action.empty(); });
      has_action |= !visit_chrome_actions(node, [](const auto&) { return false; });
      if (is_field_variant(node.type) && !node.action.empty()) {
        has_action = true;
        has_submit = true;
      }
      for (const auto &child : node.children) self(self, child);
    };
    inspect_actions(inspect_actions, descriptor);
    for (const auto &[id, fragment] : dialog_descriptors)
      inspect_actions(inspect_actions, fragment);
    const bool missing_action = has_action &&
        (options == nullptr ||
         (options->action == nullptr && options->action_event == nullptr &&
          options->action_event_v2 == nullptr));
    if (missing_action || (has_route && (options == nullptr || options->route == nullptr))) {
      set_error(error_buffer, error_buffer_size,
                missing_action && has_submit ? "view contains named field submissions without a host callback"
                                             : "view contains controls without their required host callbacks");
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
    }

    auto view = std::make_unique<plainroot_toolkit_lua_view>();
    view->context = context;
    view->parent = parent;
    view->source_path = path_utf8;
    view->manifest = std::move(manifest_owner);
    view->resource_id = resource_id;
    view->maximum_nodes = maximum_nodes;
    view->maximum_depth = maximum_depth;
    view->translate = options == nullptr ? nullptr : options->translate;
    view->action = options == nullptr ? nullptr : options->action;
    view->action_event = options == nullptr ? nullptr : options->action_event;
    view->action_event_v2 =
        options == nullptr ? nullptr : options->action_event_v2;
    view->action_result = options == nullptr ? nullptr : options->action_result;
    view->row_edit = options == nullptr ? nullptr : options->row_edit;
    view->route = options == nullptr ? nullptr : options->route;
    view->action_definitions = std::move(action_definitions);
    view->route_definitions = std::move(route_definitions);
    view->navigation = std::move(navigation);
    view->dialogs.reserve(dialog_descriptors.size());
    for (const auto &[id, fragment] : dialog_descriptors)
      view->dialogs.push_back({id, nullptr});
    view->model_collections = std::move(model_collections);
    view->model_repeat_templates = std::move(model_repeat_templates);
    view->user_data = options == nullptr ? nullptr : options->user_data;
    if (options != nullptr &&
        options->struct_size >=
            offsetof(plainroot_toolkit_lua_view_options_v1, application) +
                sizeof(options->application))
      view->application = options->application;
    if (options != nullptr &&
        options->struct_size >=
            offsetof(plainroot_toolkit_lua_view_options_v1, state_store) +
                sizeof(options->state_store))
      view->state_store = options->state_store;
    if (options != nullptr &&
        options->struct_size >=
            offsetof(plainroot_toolkit_lua_view_options_v1,
                     form_controller) + sizeof(options->form_controller) &&
        options->form_controller != nullptr) {
      const auto retain_result =
          plainroot_state_form_retain_v1(options->form_controller);
      if (retain_result != PLAINROOT_STATE_OK) {
        set_error(error_buffer, error_buffer_size,
                  "unable to retain the supplied Lua form controller");
        return retain_result == PLAINROOT_STATE_OUT_OF_MEMORY
                   ? PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY
                   : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      view->form_controller.reset(options->form_controller);
      view->external_form_controller = true;
    }
    view->lifetime = std::make_shared<LuaViewLifetime>();
    view->lifetime->view.store(view.get(), std::memory_order_release);
    const auto collect_bindings = [&](const Node &node,
                                      std::string_view node_path) {
      return collect_field_bindings(view.get(), node, node_path, &error) &&
             collect_text_bindings(view.get(), node, node_path, &error) &&
             collect_boolean_bindings(view.get(), node, node_path, &error) &&
             collect_number_bindings(view.get(), node, node_path, &error) &&
             collect_form_fields(view.get(), node, node_path, &error) &&
             collect_state_conditions(view.get(), node, node_path, &error);
    };
    if (!collect_bindings(descriptor, "root")) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
    }
    for (const auto &[id, fragment] : dialog_descriptors) {
      if (!collect_bindings(fragment, "dialogs." + id)) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
      }
    }
    const auto form_result = initialize_form_controller(view.get(), &error);
    if (form_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      set_error(error_buffer, error_buffer_size, error);
      return form_result;
    }
    plainroot_toolkit_lua_result_v1 state_result =
        PLAINROOT_TOOLKIT_LUA_RESULT_OK;
    if (!initialize_external_state(view.get(), &error, &state_result)) {
      set_error(error_buffer, error_buffer_size, error);
      return state_result;
    }
    WidgetGuard built_root{build_node(view.get(), descriptor, "root", &error)};
    if (built_root.widget == nullptr) {
      set_error(error_buffer, error_buffer_size, error);
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    std::vector<WidgetGuard> built_dialogs;
    built_dialogs.reserve(dialog_descriptors.size());
    for (const auto &[id, fragment] : dialog_descriptors) {
      WidgetGuard built_fragment{
          build_node(view.get(), fragment, "dialogs." + id, &error)};
      if (built_fragment.widget == nullptr) {
        set_error(error_buffer, error_buffer_size, error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
      built_dialogs.push_back(std::move(built_fragment));
    }
    if (!view->form_fields.empty()) {
      const auto projection_result =
          refresh_form_projection(view.get(), &error);
      if (projection_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        set_error(error_buffer, error_buffer_size, error);
        return projection_result;
      }
    }
    if (manifest != nullptr) {
      const auto result = plainroot::toolkit::lua::validate_manifest_view(
          manifest, view->resource_id, view.get(), &error);
      if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        set_error(error_buffer, error_buffer_size, error);
        return result;
      }
    }
    if (plainroot_ui_widget_add_child_v1(parent, built_root.widget) !=
        PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "view root cannot be attached to the supplied parent");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    view->root = built_root.release();
    for (size_t index = 0; index < view->dialogs.size(); ++index)
      view->dialogs[index].widget = built_dialogs[index].release();
    *output = view.release();
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while creating toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (const std::exception &exception) {
    set_error(error_buffer, error_buffer_size, exception.what());
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while creating toolkit Lua view");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_DOCUMENT;
  }
}

}  // namespace

plainroot_toolkit_lua_result_v1 plainroot::toolkit::lua::create_manifest_view(
    const plainroot_toolkit_lua_application_manifest *manifest,
    std::string_view resource_id, const char *path,
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size) {
  return create_view(context, parent, path, options, manifest, resource_id,
                     output, error_buffer, error_buffer_size);
}

extern "C" plainroot_toolkit_lua_result_v1 plainroot_toolkit_lua_view_create_v1(
    plainroot_ui_context *context, plainroot_ui_widget *parent,
    const char *path_utf8,
    const plainroot_toolkit_lua_view_options_v1 *options,
    plainroot_toolkit_lua_view **output, char *error_buffer,
    size_t error_buffer_size) {
  return create_view(context, parent, path_utf8, options, nullptr, {}, output,
                     error_buffer, error_buffer_size);
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_root_v1(
    const plainroot_toolkit_lua_view *view) {
  return view == nullptr ? nullptr : view->root;
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_slot_v1(
    const plainroot_toolkit_lua_view *view, const char *slot_id_utf8,
    uint32_t slot_id_length) {
  if (view == nullptr || slot_id_utf8 == nullptr || slot_id_length == 0)
    return nullptr;
  try {
    const auto found =
        view->host_slots.find(std::string(slot_id_utf8, slot_id_length));
    return found == view->host_slots.end() ? nullptr : found->second;
  } catch (...) {
    return nullptr;
  }
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_progress_indicator_v1(
    const plainroot_toolkit_lua_view *view, const char *binding, uint32_t binding_length) {
  if (!view || !binding || binding_length == 0 || binding_length > kMaximumBindingBytes) return nullptr;
  const auto indicator = view->progress_indicators.find(std::string_view(binding, binding_length));
  return indicator == view->progress_indicators.end() ? nullptr : indicator->second;
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_paged_widget_v1(
    const plainroot_toolkit_lua_view *view, const char *binding, uint32_t binding_length) {
  if (!view || !binding || binding_length == 0 || binding_length > kMaximumBindingBytes) return nullptr;
  const auto page = view->page_bindings.find(std::string_view(binding, binding_length));
  return page == view->page_bindings.end() || !page->second.native_paging ? nullptr : page->second.widget;
}

extern "C" plainroot_ui_widget *plainroot_toolkit_lua_view_get_date_time_picker_v1(
    const plainroot_toolkit_lua_view *view, const char *binding, uint32_t binding_length) {
  if (!view || !binding || binding_length == 0 || binding_length > kMaximumBindingBytes)
    return nullptr;
  const auto picker = view->date_time_pickers.find(std::string_view(binding, binding_length));
  return picker == view->date_time_pickers.end() ? nullptr : picker->second;
}

extern "C" plainroot_toolkit_lua_result_v1 plainroot_toolkit_lua_view_set_image_resource_v1(
    plainroot_toolkit_lua_view* view, const char* resource, uint32_t resource_length,
    plainroot_render_image_id image_id, uint32_t source_width, uint32_t source_height) {
  if (!view || !resource || resource_length == 0 || resource_length > kMaximumBindingBytes ||
      source_width == 0 || source_height == 0)
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const std::string_view key(resource, resource_length);
  bool found = false;
  for (const auto& image : view->images) {
    if (image.resource != key) continue;
    if (plainroot_ui_image_set_resource_v1(image.widget, image_id, source_width, source_height) !=
        PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    found = true;
  }
  return found ? PLAINROOT_TOOLKIT_LUA_RESULT_OK : PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_active_page_v1(
    const plainroot_toolkit_lua_view *view, const char *binding,
    uint32_t binding_length, uint32_t *index) {
  if (!view || !binding || binding_length == 0 || binding_length > kMaximumBindingBytes || !index)
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto page = view->page_bindings.find(std::string_view(binding, binding_length));
  if (page == view->page_bindings.end() || page->second.native_paging)
    return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
  return plainroot_ui_view_switcher_get_active_v1(page->second.widget, index) == PLAINROOT_UI_RESULT_OK
      ? PLAINROOT_TOOLKIT_LUA_RESULT_OK : PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_select_page_v1(
    plainroot_toolkit_lua_view *view, const char *binding,
    uint32_t binding_length, uint32_t index) {
  if (!view || !binding || binding_length == 0 || binding_length > kMaximumBindingBytes)
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto page = view->page_bindings.find(std::string_view(binding, binding_length));
  if (page == view->page_bindings.end() || page->second.native_paging)
    return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
  const plainroot_ui_transition_options_v1 motion{sizeof(motion),
      PLAINROOT_UI_TRANSITION_CROSSFADE, PLAINROOT_UI_TRANSITION_AXIS_NONE,
      PLAINROOT_UI_TRANSITION_FORWARD, 1, PLAINROOT_UI_TRANSITION_EASING_STANDARD, 0.2F};
  const auto result = page->second.crossfade
      ? plainroot_ui_view_switcher_set_active_transition_v1(page->second.widget, index, &motion)
      : plainroot_ui_view_switcher_set_active_v1(page->second.widget, index);
  if (result == PLAINROOT_UI_RESULT_OK) return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  if (result == PLAINROOT_UI_RESULT_INVALID_ARGUMENT) return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_v1(
    const plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_navigation_manifest_v1 *manifest) {
  constexpr size_t minimum_size =
      offsetof(plainroot_toolkit_lua_navigation_manifest_v1,
               destination_count) + sizeof(manifest->destination_count);
  if (view == nullptr || manifest == nullptr ||
      manifest->struct_size < minimum_size)
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  manifest->application_title_utf8 = view->navigation.application_title.data();
  manifest->application_title_length =
      static_cast<uint32_t>(view->navigation.application_title.size());
  manifest->open_navigation_utf8 = view->navigation.open_navigation.data();
  manifest->open_navigation_length =
      static_cast<uint32_t>(view->navigation.open_navigation.size());
  manifest->close_navigation_utf8 = view->navigation.close_navigation.data();
  manifest->close_navigation_length =
      static_cast<uint32_t>(view->navigation.close_navigation.size());
  manifest->start_destination_utf8 =
      view->navigation.start_destination.data();
  manifest->start_destination_length =
      static_cast<uint32_t>(view->navigation.start_destination.size());
  manifest->destination_count =
      static_cast<uint32_t>(view->navigation.destinations.size());
  if (manifest->struct_size >=
      offsetof(plainroot_toolkit_lua_navigation_manifest_v1, action_count) +
          sizeof(manifest->action_count))
    manifest->action_count =
        static_cast<uint32_t>(view->navigation.actions.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_destination_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_navigation_destination_v1 *destination) {
  if (view == nullptr || destination == nullptr ||
      destination->struct_size < sizeof(*destination) ||
      index >= view->navigation.destinations.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = view->navigation.destinations[index];
  destination->destination_id = source.destination_id;
  destination->route_id_utf8 = source.route_id.data();
  destination->route_id_length =
      static_cast<uint32_t>(source.route_id.size());
  destination->label_utf8 = source.label.data();
  destination->label_length = static_cast<uint32_t>(source.label.size());
  destination->icon = source.icon;
  destination->page_id_utf8 = source.page_id.data();
  destination->page_id_length =
      static_cast<uint32_t>(source.page_id.size());
  destination->tab_count = static_cast<uint32_t>(source.tabs.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_tab_v1(
    const plainroot_toolkit_lua_view *view, uint32_t destination_index,
    uint32_t tab_index, plainroot_toolkit_lua_navigation_tab_v1 *tab) {
  if (view == nullptr || tab == nullptr ||
      tab->struct_size < sizeof(*tab) ||
      destination_index >= view->navigation.destinations.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &destination =
      view->navigation.destinations[destination_index];
  if (tab_index >= destination.tabs.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = destination.tabs[tab_index];
  tab->page_id_utf8 = source.page_id.data();
  tab->page_id_length = static_cast<uint32_t>(source.page_id.size());
  tab->label_utf8 = source.label.data();
  tab->label_length = static_cast<uint32_t>(source.label.size());
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_navigation_action_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_navigation_action_v1 *action) {
  if (view == nullptr || action == nullptr ||
      action->struct_size < sizeof(*action) ||
      index >= view->navigation.actions.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = view->navigation.actions[index];
  action->action_id_utf8 = source.action_id.data();
  action->action_id_length = static_cast<uint32_t>(source.action_id.size());
  action->label_utf8 = source.label.data();
  action->label_length = static_cast<uint32_t>(source.label.size());
  action->destination_route_utf8 = source.destination_route.data();
  action->destination_route_length =
      static_cast<uint32_t>(source.destination_route.size());
  action->icon = source.icon;
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" uint32_t
plainroot_toolkit_lua_view_dialog_fragment_count_v1(
    const plainroot_toolkit_lua_view *view) {
  return view == nullptr ? 0U
                         : static_cast<uint32_t>(view->dialogs.size());
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_dialog_fragment_v1(
    const plainroot_toolkit_lua_view *view, uint32_t index,
    plainroot_toolkit_lua_dialog_fragment_v1 *fragment) {
  if (view == nullptr || fragment == nullptr ||
      fragment->struct_size < sizeof(*fragment) ||
      index >= view->dialogs.size())
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  const auto &source = view->dialogs[index];
  fragment->id_utf8 = source.id.data();
  fragment->id_length = static_cast<uint32_t>(source.id.size());
  fragment->widget = source.widget;
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" void plainroot_toolkit_lua_action_request_retain_v1(
    plainroot_toolkit_lua_action_request *request) {
  if (request != nullptr)
    request->references.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void plainroot_toolkit_lua_action_request_release_v1(
    plainroot_toolkit_lua_action_request *request) {
  if (request != nullptr &&
      request->references.fetch_sub(1, std::memory_order_acq_rel) == 1)
    delete request;
}

extern "C" uint64_t plainroot_toolkit_lua_action_request_id_v1(
    const plainroot_toolkit_lua_action_request *request) {
  return request == nullptr ? 0 : request->id;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_action_request_complete_v1(
    plainroot_toolkit_lua_action_request *request, uint32_t status,
    const char *message_utf8, uint32_t message_length) {
  if (request == nullptr || request->application == nullptr ||
      !valid_command_status(status, false) ||
      message_length > kMaximumTextBytes ||
      (message_length != 0 && message_utf8 == nullptr) ||
      (message_utf8 != nullptr &&
       !valid_utf8(std::string_view(message_utf8, message_length))))
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  ActionCompletionPayload *payload = nullptr;
  try {
    payload = new ActionCompletionPayload();
    payload->request = request;
    payload->status = status;
    if (message_length != 0)
      payload->message.assign(message_utf8, message_length);
  } catch (...) {
    delete payload;
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  }
  bool expected = false;
  if (!request->completed.compare_exchange_strong(
          expected, true, std::memory_order_acq_rel)) {
    delete payload;
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  plainroot_toolkit_lua_action_request_retain_v1(request);
  const auto posted = plainroot_toolkit_application_post_v1(
      request->application, action_completion_dispatch, payload,
      action_completion_destroy);
  if (posted != PLAINROOT_TOOLKIT_RESULT_OK) {
    request->completed.store(false, std::memory_order_release);
    action_completion_destroy(payload);
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_validate_v1(plainroot_toolkit_lua_view *view,
                                       uint32_t *valid, char *error_buffer,
                                       size_t error_buffer_size) {
  if (valid != nullptr)
    *valid = 0;
  if (view == nullptr || valid == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua form validation arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    bool is_valid = false;
    std::string error;
    const auto result = validate_form(view, &is_valid, &error);
    set_error(error_buffer, error_buffer_size, error);
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      *valid = is_valid ? 1U : 0U;
    return result;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while validating toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while validating toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_validate_field_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t *valid, char *error_buffer,
    size_t error_buffer_size) {
  if (valid != nullptr) *valid = 0;
  if (view == nullptr || binding_id_utf8 == nullptr ||
      binding_id_length == 0 || valid == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua field validation arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    const std::string_view binding_id(binding_id_utf8, binding_id_length);
    auto *field = find_form_field(view, binding_id);
    if (field == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua form field was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    if (view->form_controller != nullptr) {
      const auto touched = plainroot_state_form_set_touched_v1(
          view->form_controller.get(), binding_id.data(), binding_id.size(), 1);
      if (touched != PLAINROOT_STATE_OK &&
          touched != PLAINROOT_STATE_UNCHANGED) {
        set_error(error_buffer, error_buffer_size,
                  "unable to mark toolkit Lua form field touched");
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
    }
    view->validation_attempted = true;
    bool is_valid = false;
    std::string error;
    const auto result = evaluate_form_field(view, field, &is_valid, &error);
    set_error(error_buffer, error_buffer_size, error);
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK)
      *valid = is_valid ? 1U : 0U;
    return result;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while validating toolkit Lua form field");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while validating toolkit Lua form field");
    return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_snapshot_v1(
    const plainroot_toolkit_lua_view *view,
    plainroot_state_form_snapshot **snapshot, char *error_buffer,
    size_t error_buffer_size) {
  if (snapshot != nullptr)
    *snapshot = nullptr;
  if (view == nullptr || snapshot == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua form snapshot arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  if (view->form_controller == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view does not declare form fields");
    return PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR;
  }
  const auto result = plainroot_state_form_snapshot_acquire_v1(
      view->form_controller.get(), snapshot);
  if (result != PLAINROOT_STATE_OK) {
    set_error(error_buffer, error_buffer_size,
              "unable to acquire toolkit Lua form snapshot");
    return result == PLAINROOT_STATE_OUT_OF_MEMORY
               ? PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY
               : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_accept_v1(plainroot_toolkit_lua_view *view,
                                          char *error_buffer,
                                          size_t error_buffer_size) {
  if (view == nullptr || view->form_controller == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view does not declare form fields");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    plainroot_state_form_snapshot *snapshot_handle = nullptr;
    auto state_result = plainroot_state_form_snapshot_acquire_v1(
        view->form_controller.get(), &snapshot_handle);
    if (state_result != PLAINROOT_STATE_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to snapshot toolkit Lua form before accept");
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    std::unique_ptr<plainroot_state_form_snapshot,
                    decltype(&plainroot_state_form_snapshot_release_v1)>
        snapshot(snapshot_handle, &plainroot_state_form_snapshot_release_v1);
    std::vector<std::string> accepted_values;
    accepted_values.reserve(view->form_fields.size());
    for (const auto &form_field : view->form_fields) {
      plainroot_state_form_field_v1 field{};
      field.struct_size = sizeof(field);
      state_result = form_snapshot_field_by_name(
          snapshot.get(), form_field->binding_id, &field);
      if (state_result != PLAINROOT_STATE_OK) {
        set_error(error_buffer, error_buffer_size,
                  "unable to read toolkit Lua form draft");
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      accepted_values.emplace_back(field.draft == nullptr ? "" : field.draft,
                                   field.draft_size);
    }
    state_result = plainroot_state_form_accept_v1(view->form_controller.get());
    if (state_result != PLAINROOT_STATE_OK &&
        state_result != PLAINROOT_STATE_UNCHANGED) {
      set_error(
          error_buffer, error_buffer_size,
          "toolkit Lua form cannot be accepted before all fields validate");
      return state_result == PLAINROOT_STATE_REJECTED
                 ? PLAINROOT_TOOLKIT_LUA_RESULT_VALIDATION_ERROR
                 : PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    for (size_t index = 0; index < view->form_fields.size(); ++index) {
      auto *binding = find_binding(view, view->form_fields[index]->binding_id);
      if (binding == nullptr)
        continue;
      binding->initial_value.swap(accepted_values[index]);
      binding->dirty = binding->value != binding->initial_value;
    }
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while accepting toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while accepting toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_form_reset_v1(plainroot_toolkit_lua_view *view,
                                         char *error_buffer,
                                         size_t error_buffer_size) {
  if (view == nullptr || view->form_controller == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view does not declare form fields");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    plainroot_state_form_snapshot *snapshot_handle = nullptr;
    auto state_result = plainroot_state_form_snapshot_acquire_v1(
        view->form_controller.get(), &snapshot_handle);
    if (state_result != PLAINROOT_STATE_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to snapshot toolkit Lua form before reset");
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    std::unique_ptr<plainroot_state_form_snapshot,
                    decltype(&plainroot_state_form_snapshot_release_v1)>
        snapshot(snapshot_handle, &plainroot_state_form_snapshot_release_v1);
    std::vector<std::string> reset_values;
    reset_values.reserve(view->form_fields.size());
    for (const auto &form_field : view->form_fields) {
      plainroot_state_form_field_v1 field{};
      field.struct_size = sizeof(field);
      state_result = form_snapshot_field_by_name(
          snapshot.get(), form_field->binding_id, &field);
      if (state_result != PLAINROOT_STATE_OK) {
        set_error(error_buffer, error_buffer_size,
                  "unable to read toolkit Lua form baseline");
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
      reset_values.emplace_back(field.baseline == nullptr ? "" : field.baseline,
                                field.baseline_size);
    }
    const auto restore_widgets = [&]() noexcept {
      for (const auto &field : view->form_fields) {
        auto *binding = find_binding(view, field->binding_id);
        if (binding == nullptr)
          continue;
        for (auto *widget : binding->widgets)
          (void)set_bound_text(
              widget, binding->value.data(),
              static_cast<uint32_t>(binding->value.size()));
      }
    };
    for (size_t index = 0; index < view->form_fields.size(); ++index) {
      auto *binding = find_binding(view, view->form_fields[index]->binding_id);
      if (binding == nullptr)
        continue;
      for (auto *widget : binding->widgets) {
        if (set_bound_text(
                widget, reset_values[index].data(),
                static_cast<uint32_t>(reset_values[index].size())) !=
            PLAINROOT_UI_RESULT_OK) {
          restore_widgets();
          set_error(error_buffer, error_buffer_size,
                    "unable to restore toolkit Lua form widgets");
          return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
        }
      }
    }
    state_result = plainroot_state_form_reset_v1(view->form_controller.get());
    if (state_result != PLAINROOT_STATE_OK &&
        state_result != PLAINROOT_STATE_UNCHANGED) {
      restore_widgets();
      set_error(error_buffer, error_buffer_size,
                "unable to reset toolkit Lua form state");
      return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
    }
    for (size_t index = 0; index < view->form_fields.size(); ++index) {
      auto *binding = find_binding(view, view->form_fields[index]->binding_id);
      if (binding == nullptr)
        continue;
      binding->value.swap(reset_values[index]);
      binding->dirty = false;
      if (view->form_fields[index]->widget != nullptr)
        (void)plainroot_ui_form_field_set_error_v1(
            view->form_fields[index]->widget, "", 0);
    }
    view->validation_attempted = false;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while resetting toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while resetting toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_refresh_form_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::string error;
    const auto result = refresh_form_projection(view, &error);
    set_error(error_buffer, error_buffer_size, error);
    return result;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while refreshing toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while refreshing toolkit Lua form");
    return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reset_validation_v1(plainroot_toolkit_lua_view *view,
                                               char *error_buffer,
                                               size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  for (const auto &field : view->form_fields) {
    if (view->form_controller != nullptr) {
      const auto result = plainroot_state_form_clear_validation_v1(
          view->form_controller.get(), field->binding_id.data(),
          field->binding_id.size());
      if (result != PLAINROOT_STATE_OK && result != PLAINROOT_STATE_UNCHANGED) {
        set_error(error_buffer, error_buffer_size,
                  "unable to clear toolkit Lua form state validation");
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
    }
    if (field->widget != nullptr &&
        plainroot_ui_form_field_set_error_v1(field->widget, "", 0) !=
            PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to clear toolkit Lua form validation feedback");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
  }
  view->validation_attempted = false;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reload_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  return replace_view(view, view->model_collections, error_buffer,
                      error_buffer_size);
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_collection_v1(
    plainroot_toolkit_lua_view *view,
    const plainroot_toolkit_lua_model_collection_v1 *collection,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr || collection == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua collection update arguments");
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                       "Lua model update was rejected.", "result",
                       PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT);
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  try {
    std::vector<ModelCollection> incoming;
    std::string error;
    if (!copy_model_collections(collection, 1, &incoming, &error)) {
      set_error(error_buffer, error_buffer_size, error);
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                         "Lua model update was rejected.", "result",
                         PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    const auto current = std::find_if(
        view->model_collections.begin(), view->model_collections.end(),
        [&incoming](const auto &candidate) {
          return candidate.name == incoming.front().name;
        });
    if (current == view->model_collections.end()) {
      set_error(error_buffer, error_buffer_size,
                "model collection was not registered when the view was created");
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                         "Lua model update was rejected.", "result",
                         PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    if (!same_model_schema(*current, incoming.front())) {
      set_error(error_buffer, error_buffer_size,
                "model collection updates must preserve the declared schema");
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                         "Lua model update was rejected.", "result",
                         PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR);
      return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
    }
    const auto item_count = incoming.front().items.size();
    auto replacement_models = view->model_collections;
    replacement_models[static_cast<size_t>(
        current - view->model_collections.begin())] =
        std::move(incoming.front());
    const auto result = replace_view(view, replacement_models, error_buffer,
                                     error_buffer_size);
    if (result == PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_DEBUG,
                         "Lua model update was applied.", "item_count",
                         static_cast<uint64_t>(item_count));
    } else {
      log_lua_diagnostic(PLAINROOT_LOG_LEVEL_WARN,
                         "Lua model update was rejected.", "result", result);
    }
    return result;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua model collection");
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_ERROR,
                       "Lua model update failed.", "result",
                       PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY);
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua model collection");
    log_lua_diagnostic(PLAINROOT_LOG_LEVEL_ERROR,
                       "Lua model update failed.", "result",
                       PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR);
    return PLAINROOT_TOOLKIT_LUA_RESULT_MODEL_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_string_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->string_changed = changed;
  view->string_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_boolean_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->boolean_changed = changed;
  view->boolean_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_changed_v1(
    plainroot_toolkit_lua_view *view,
    plainroot_toolkit_lua_number_changed_fn changed, void *user_data,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size, "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  view->number_changed = changed;
  view->number_changed_user_data = changed == nullptr ? nullptr : user_data;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char **value_utf8,
    uint32_t *value_length, char *error_buffer, size_t error_buffer_size) {
  if (value_utf8 != nullptr) *value_utf8 = nullptr;
  if (value_length != nullptr) *value_length = 0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || value_utf8 == nullptr ||
      value_length == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua string binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    const auto *binding = find_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_boolean_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not string type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua string binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *value_utf8 = binding->value.data();
    *value_length = static_cast<uint32_t>(binding->value.size());
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_string_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, const char *value_utf8, uint32_t value_length,
    char *error_buffer, size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes ||
      value_length > kMaximumTextBytes ||
      (value_length != 0 && value_utf8 == nullptr) ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length)) ||
      !valid_utf8(std::string_view(value_utf8 == nullptr ? "" : value_utf8,
                                   value_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua string binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_boolean_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(
            error_buffer, error_buffer_size,
            "toolkit Lua binding has another value type, not string type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua string binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    std::string new_value(value_utf8 == nullptr ? "" : value_utf8,
                          value_length);
    for (auto *widget : binding->widgets) {
      if (set_bound_text(
              widget, new_value.data(),
              static_cast<uint32_t>(new_value.size())) !=
          PLAINROOT_UI_RESULT_OK) {
        for (auto *rollback_widget : binding->widgets)
          (void)set_bound_text(
              rollback_widget, binding->value.data(),
              static_cast<uint32_t>(binding->value.size()));
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua string binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    binding->value.swap(new_value);
    binding->dirty = binding->value != binding->initial_value;
    if (!binding->state_key_name.empty() && !view->applying_external_state) {
      plainroot_state_value_v1 state_value{};
      state_value.struct_size = sizeof(state_value);
      state_value.type = PLAINROOT_STATE_VALUE_TEXT;
      state_value.as.text.data = binding->value.data();
      state_value.as.text.size = binding->value.size();
      std::string state_error;
      if (commit_external_value(view, binding->state_key, state_value,
                                &state_error) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        binding->value.swap(new_value);
        binding->dirty = binding->value != binding->initial_value;
        for (auto *widget : binding->widgets)
          (void)set_bound_text(
              widget, binding->value.data(),
              static_cast<uint32_t>(binding->value.size()));
        set_error(error_buffer, error_buffer_size, state_error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
    }
    std::string form_error;
    const auto form_result =
        set_form_draft(view, binding->id, binding->value, false, &form_error);
    if (form_result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
      binding->value.swap(new_value);
      binding->dirty = binding->value != binding->initial_value;
      for (auto *widget : binding->widgets)
        (void)set_bound_text(
            widget, binding->value.data(),
            static_cast<uint32_t>(binding->value.size()));
      set_error(error_buffer, error_buffer_size, form_error);
      return form_result;
    }
    refresh_form_field_validation(view, binding->id);
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua string binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t *checked, char *error_buffer,
    size_t error_buffer_size) {
  if (checked != nullptr) *checked = 0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || checked == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua boolean binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_boolean_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not boolean type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua boolean binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *checked = binding->value ? 1U : 0U;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_boolean_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, uint32_t checked, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || checked > 1 ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua boolean binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    auto *binding = find_boolean_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_number_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not boolean type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua boolean binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    const bool new_value = checked != 0;
    const bool old_value = binding->value;
    binding->updating_widgets = true;
    for (const auto &peer : binding->widgets) {
      if (peer.set_checked(peer.widget, checked) != PLAINROOT_UI_RESULT_OK) {
        const uint32_t rollback = old_value ? 1U : 0U;
        for (const auto &rollback_peer : binding->widgets)
          (void)rollback_peer.set_checked(rollback_peer.widget, rollback);
        binding->updating_widgets = false;
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua boolean binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    binding->value = new_value;
    binding->dirty = binding->value != binding->initial_value;
    binding->updating_widgets = false;
    if (!binding->state_key_name.empty() && !view->applying_external_state) {
      plainroot_state_value_v1 state_value{};
      state_value.struct_size = sizeof(state_value);
      state_value.type = PLAINROOT_STATE_VALUE_BOOL;
      state_value.as.boolean = static_cast<uint8_t>(new_value);
      std::string state_error;
      if (commit_external_value(view, binding->state_key, state_value,
                                &state_error) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        binding->value = old_value;
        binding->dirty = binding->value != binding->initial_value;
        binding->updating_widgets = true;
        for (const auto &peer : binding->widgets)
          (void)peer.set_checked(peer.widget, old_value ? 1U : 0U);
        binding->updating_widgets = false;
        set_error(error_buffer, error_buffer_size, state_error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
    }
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua boolean binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_get_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double *value, char *error_buffer,
    size_t error_buffer_size) {
  if (value != nullptr) *value = 0.0;
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || value == nullptr ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua numeric binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    const auto *binding = find_number_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_boolean_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not numeric type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua numeric binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }
    *value = binding->value;
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while reading toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while reading toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_set_number_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, double value, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes || !std::isfinite(value) ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua numeric binding arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  plainroot_toolkit_lua_number_binding *binding = nullptr;
  double old_value = 0.0;
  try {
    const std::string binding_id(binding_id_utf8, binding_id_length);
    binding = find_number_binding(view, binding_id);
    if (binding == nullptr) {
      if (find_binding(view, binding_id) != nullptr ||
          find_boolean_binding(view, binding_id) != nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "toolkit Lua binding has another value type, not numeric type");
        return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_TYPE_MISMATCH;
      }
      set_error(error_buffer, error_buffer_size,
                "toolkit Lua numeric binding was not found");
      return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
    }

    old_value = binding->value;
    binding->updating_widgets = true;
    for (const auto &[widget, stepper] : binding->widgets) {
      if (set_number_widget(widget, stepper, value) != PLAINROOT_UI_RESULT_OK) {
        rollback_number_widgets(binding, old_value);
        set_error(error_buffer, error_buffer_size,
                  "unable to update toolkit Lua numeric binding widgets");
        return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
      }
    }
    double normalized_value = value;
    if (!binding->widgets.empty() &&
        get_number_widget(binding->widgets.front().first,
                          binding->widgets.front().second,
                          &normalized_value) != PLAINROOT_UI_RESULT_OK) {
      rollback_number_widgets(binding, old_value);
      set_error(error_buffer, error_buffer_size,
                "unable to read updated toolkit Lua numeric binding");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    binding->value = normalized_value;
    binding->dirty = binding->value != binding->initial_value;
    binding->updating_widgets = false;
    if (!binding->state_key_name.empty() && !view->applying_external_state) {
      plainroot_state_value_v1 state_value{};
      state_value.struct_size = sizeof(state_value);
      state_value.type = PLAINROOT_STATE_VALUE_F64;
      state_value.as.f64 = binding->value;
      std::string state_error;
      if (commit_external_value(view, binding->state_key, state_value,
                                &state_error) !=
          PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
        rollback_number_widgets(binding, old_value);
        set_error(error_buffer, error_buffer_size, state_error);
        return PLAINROOT_TOOLKIT_LUA_RESULT_STATE_ERROR;
      }
    }
    set_error(error_buffer, error_buffer_size, "");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
  } catch (const std::bad_alloc &) {
    if (binding != nullptr && binding->updating_widgets)
      rollback_number_widgets(binding, old_value);
    set_error(error_buffer, error_buffer_size,
              "out of memory while updating toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    if (binding != nullptr && binding->updating_widgets)
      rollback_number_widgets(binding, old_value);
    set_error(error_buffer, error_buffer_size,
              "unexpected error while updating toolkit Lua numeric binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_reset_binding_v1(
    plainroot_toolkit_lua_view *view, const char *binding_id_utf8,
    uint32_t binding_id_length, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr || binding_id_utf8 == nullptr || binding_id_length == 0 ||
      binding_id_length > kMaximumBindingBytes ||
      !valid_utf8(std::string_view(binding_id_utf8, binding_id_length))) {
    set_error(error_buffer, error_buffer_size,
              "invalid toolkit Lua binding reset arguments");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }

  try {
    const std::string_view binding_id(binding_id_utf8, binding_id_length);
    if (auto *binding = find_binding(view, binding_id); binding != nullptr) {
      if (!binding->state_key_name.empty()) {
        set_error(error_buffer, error_buffer_size,
                  "external state bindings must be reset through their state store");
        return PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING;
      }
      return plainroot_toolkit_lua_view_set_string_v1(
          view, binding_id_utf8, binding_id_length,
          binding->initial_value.data(),
          static_cast<uint32_t>(binding->initial_value.size()), error_buffer,
          error_buffer_size);
    }
    if (auto *binding = find_boolean_binding(view, binding_id);
        binding != nullptr) {
      if (!binding->state_key_name.empty()) {
        set_error(error_buffer, error_buffer_size,
                  "external state bindings must be reset through their state store");
        return PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING;
      }
      return plainroot_toolkit_lua_view_set_boolean_v1(
          view, binding_id_utf8, binding_id_length,
          binding->initial_value ? 1U : 0U, error_buffer, error_buffer_size);
    }
    if (auto *binding = find_number_binding(view, binding_id);
        binding != nullptr) {
      if (!binding->state_key_name.empty()) {
        set_error(error_buffer, error_buffer_size,
                  "external state bindings must be reset through their state store");
        return PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING;
      }
      return plainroot_toolkit_lua_view_set_number_v1(
          view, binding_id_utf8, binding_id_length, binding->initial_value,
          error_buffer, error_buffer_size);
    }
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua binding was not found");
    return PLAINROOT_TOOLKIT_LUA_RESULT_BINDING_NOT_FOUND;
  } catch (const std::bad_alloc &) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while resetting toolkit Lua binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected error while resetting toolkit Lua binding");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
}

extern "C" plainroot_toolkit_lua_result_v1
plainroot_toolkit_lua_view_destroy_v1(
    plainroot_toolkit_lua_view *view, char *error_buffer,
    size_t error_buffer_size) {
  if (view == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "toolkit Lua view is null");
    return PLAINROOT_TOOLKIT_LUA_RESULT_INVALID_ARGUMENT;
  }
  if (view->dispatching_row_edit) {
    set_error(error_buffer, error_buffer_size, "defer view replacement or destruction until the row edit returns");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  if (!view->dialogs.empty()) {
    uint8_t modal_open = 0;
    if (plainroot_ui_context_has_modal_v1(view->context, &modal_open) !=
            PLAINROOT_UI_RESULT_OK ||
        modal_open != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to destroy toolkit Lua view while a modal is open");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
  }
  for (auto &fragment : view->dialogs) {
    if (fragment.widget != nullptr &&
        plainroot_ui_widget_destroy_subtree_v1(fragment.widget) !=
            PLAINROOT_UI_RESULT_OK) {
      set_error(error_buffer, error_buffer_size,
                "unable to destroy toolkit Lua dialog fragments");
      return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
    }
    fragment.widget = nullptr;
  }
  // The UI API detaches an attached subtree as part of destruction. Keeping
  // this as one operation avoids leaving a live view detached if destruction
  // is refused (for example, while a modal intersects the subtree).
  if (plainroot_ui_widget_destroy_subtree_v1(view->root) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error_buffer, error_buffer_size,
              "unable to destroy toolkit Lua view widgets");
    return PLAINROOT_TOOLKIT_LUA_RESULT_UI_ERROR;
  }
  if (view->lifetime != nullptr)
    view->lifetime->view.store(nullptr, std::memory_order_release);
  delete view;
  set_error(error_buffer, error_buffer_size, "");
  return PLAINROOT_TOOLKIT_LUA_RESULT_OK;
}

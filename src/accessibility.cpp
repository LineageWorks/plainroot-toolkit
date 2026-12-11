/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include "accessibility.hpp"
#include "internal.hpp"
#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/accessibility.h>
#include <atk/atk.h>
#include <atk-bridge.h>
#include <gio/gio.h>
#include <unicode/ubrk.h>
#include <unicode/utext.h>
#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
using States = std::bitset<ATK_STATE_LAST_DEFINED>;
struct Payload {
  plainroot_toolkit_window *window = nullptr;
  uint64_t id = 0, part = 0;
  std::unordered_map<uint64_t, AtkObject *> parts;
  uint64_t active_descendant = 0;
  unsigned columns = 0, rows = 0;
  std::vector<AtkObject *> children; // Window cache holds each child's reference.
  States states;
  bool published = false;
  bool pending_focus = false;
  bool pending_active_descendant = false;
  plainroot_ui_rect_v1 bounds{};
  std::vector<uint32_t> actions;
  std::string text, value_text;
  std::vector<plainroot_ui_accessible_text_span_v1> text_spans;
  int anchor = 0, caret = 0;
  double value = 0, minimum = 0, maximum = 0, step = 0;
  unsigned level = 0, position = 0, size = 0;
};
struct PlainNode { AtkObject parent; Payload *payload; };
struct PlainNodeClass { AtkObjectClass parent; };
Payload &data(gpointer node) { return *reinterpret_cast<PlainNode *>(node)->payload; }

plainroot_ui_widget *resolve(Payload &p) {
  if (!p.window || p.window->closed || plainroot::toolkit::transient_blocks_input(p.window)) return nullptr;
  return plainroot_ui_context_accessible_widget_v1(p.window->ui_context, p.id);
}
gboolean perform(AtkObject *object, uint32_t action) {
  auto &p = data(object);
  auto *widget = resolve(p);
  if (!widget || (p.part && action == PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)) return false;
  const auto result = p.part ? plainroot_ui_widget_activate_accessible_part_v1(widget, p.part)
                             : plainroot_ui_widget_accessibility_perform_action_v1(widget, action);
  if (result != PLAINROOT_UI_RESULT_OK) return false;
  // The action callback may have closed this window and detached this node.
  if (p.window) plainroot_toolkit_window_request_redraw(p.window);
  return true;
}
void component_init(AtkComponentIface *iface) {
  iface->grab_focus = [](AtkComponent *o) { return perform(ATK_OBJECT(o), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS); };
  iface->get_extents = [](AtkComponent *o, gint *x, gint *y, gint *w, gint *h, AtkCoordType cs) {
    auto b = data(o).bounds;
    if (cs == ATK_XY_PARENT) {
      if (auto *parent = atk_object_get_parent(ATK_OBJECT(o))) {
        b.x -= data(parent).bounds.x;
        b.y -= data(parent).bounds.y;
      }
    }
    // Wayland deliberately provides no global toplevel position.
    if (x) *x = cs == ATK_XY_SCREEN ? G_MININT : static_cast<int>(std::floor(b.x));
    if (y) *y = cs == ATK_XY_SCREEN ? G_MININT : static_cast<int>(std::floor(b.y));
    if (w) *w = static_cast<int>(std::ceil(b.width));
    if (h) *h = static_cast<int>(std::ceil(b.height));
  };
}
G_DEFINE_TYPE_WITH_CODE(PlainNode, plain_node, ATK_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_COMPONENT, component_init))
void plain_node_init(PlainNode *o) { o->payload = new Payload; }
void plain_node_class_init(PlainNodeClass *klass) {
  G_OBJECT_CLASS(klass)->finalize = [](GObject *o) {
    delete reinterpret_cast<PlainNode *>(o)->payload;
    G_OBJECT_CLASS(plain_node_parent_class)->finalize(o);
  };
  auto *k = ATK_OBJECT_CLASS(klass);
  k->get_n_children = [](AtkObject *o) { return static_cast<gint>(data(o).children.size()); };
  k->ref_child = [](AtkObject *o, gint index) -> AtkObject * {
    const auto &children = data(o).children;
    if (index < 0 || static_cast<size_t>(index) >= children.size()) return nullptr;
    auto *child = children[index];
    return ATK_OBJECT(g_object_ref(child));
  };
  k->get_index_in_parent = [](AtkObject *o) {
    auto *parent = atk_object_get_parent(o);
    if (!parent) return -1;
    const auto &children = data(parent).children;
    auto pos = std::find(children.begin(), children.end(), o);
    return pos == children.end() ? -1 : static_cast<int>(pos - children.begin());
  };
  k->ref_state_set = [](AtkObject *o) {
    auto *set = atk_state_set_new();
    const auto &states = data(o).states;
    for (size_t i = 1; i < states.size(); ++i)
      if (states[i]) atk_state_set_add_state(set, static_cast<AtkStateType>(i));
    return set;
  };
  k->get_attributes = [](AtkObject *o) -> AtkAttributeSet * {
    AtkAttributeSet *attributes = nullptr;
    auto add = [&](const char *name, unsigned number) {
      if (!number) return;
      auto *attr = g_new(AtkAttribute, 1);
      attr->name = g_strdup(name);
      attr->value = g_strdup_printf("%u", number);
      attributes = g_slist_prepend(attributes, attr);
    };
    add("level", data(o).level);
    add("posinset", data(o).position);
    add("setsize", data(o).size);
    return attributes;
  };
}

void action_init(gpointer type, gpointer) {
  auto *iface = static_cast<AtkActionIface *>(type);
  iface->get_n_actions = [](AtkAction *o) { return static_cast<gint>(data(o).actions.size()); };
  iface->get_name = [](AtkAction *o, int i) -> const char * {
    static const char *const names[] = {"", "activate", "focus", "increment", "decrement", "expand", "collapse", "select"};
    const auto &actions = data(o).actions;
    return i >= 0 && static_cast<size_t>(i) < actions.size() ? names[actions[i]] : nullptr;
  };
  iface->get_localized_name = [](AtkAction *o, int i) -> const char * {
    const auto &actions = data(o).actions;
    if (i < 0 || static_cast<size_t>(i) >= actions.size()) return nullptr;
    constexpr auto domain = "plainroot-toolkit-accessibility";
    using enum plainroot_ui_accessibility_action_v1;
    switch (actions[i]) {
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT: return plainroot_i18n_gettext_v1(domain, "Activate");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS: return plainroot_i18n_gettext_v1(domain, "Focus");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_INCREMENT: return plainroot_i18n_gettext_v1(domain, "Increase");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_DECREMENT: return plainroot_i18n_gettext_v1(domain, "Decrease");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND: return plainroot_i18n_gettext_v1(domain, "Expand");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_COLLAPSE: return plainroot_i18n_gettext_v1(domain, "Collapse");
      case PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT: return plainroot_i18n_gettext_v1(domain, "Select");
      default: return nullptr;
    }
  };
  iface->do_action = [](AtkAction *o, int i) -> gboolean {
    const auto &actions = data(o).actions;
    if (i < 0 || static_cast<size_t>(i) >= actions.size()) return false;
    return perform(ATK_OBJECT(o), actions[i]);
  };
}
int length(const std::string &s) { return static_cast<int>(g_utf8_strlen(s.data(), s.size())); }
gchar *text_range(AtkText *o, int first, int last) {
  const auto &s = data(o).text;
  const int count = length(s);
  if (first < 0 || first > count) return g_strdup("");
  last = last < 0 ? count : std::clamp(last, first, count);
  return g_utf8_substring(s.c_str(), first, last);
}
gboolean set_text_selection(AtkText *o, int start, int end) {
  auto &p = data(o);
  auto *widget = resolve(p);
  if (!widget || start < 0 || end < 0 || std::max(start, end) > length(p.text)) return false;
  const auto *text = p.text.c_str();
  if (plainroot_ui_widget_accessible_select_text_v1(widget,
        g_utf8_offset_to_pointer(text, start) - text, g_utf8_offset_to_pointer(text, end) - text))
    return false;
  if (p.window) plainroot_toolkit_window_request_redraw(p.window);
  return true;
}
struct EditableRange {
  plainroot_ui_widget *widget;
  std::string_view text;
  size_t start, end;
};

std::optional<EditableRange> editable_range(Payload &p, int start, int end) {
  auto *widget = resolve(p);
  if (!widget || !plainroot_ui_widget_supports_accessible_text_edit_v1(widget) || start < 0)
    return std::nullopt;

  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  constexpr auto available = PLAINROOT_UI_WIDGET_STATE_ENABLED | PLAINROOT_UI_WIDGET_STATE_SHOWING;
  if (plainroot_ui_widget_accessibility_v1(widget, &info) || (info.state & available) != available)
    return std::nullopt;

  plainroot_ui_accessible_details_v1 details{};
  details.struct_size = sizeof(details);
  if (plainroot_ui_widget_accessible_details_v1(widget, &details)) return std::nullopt;
  const auto *text = details.text_utf8;
  const auto count = g_utf8_strlen(text, details.text_length);
  if (count > G_MAXINT) return std::nullopt;
  if (end == -1) end = static_cast<int>(count);
  if (end < start || end > count) return std::nullopt;

  return EditableRange{widget, {text, details.text_length},
                       static_cast<size_t>(g_utf8_offset_to_pointer(text, start) - text),
                       static_cast<size_t>(g_utf8_offset_to_pointer(text, end) - text)};
}

bool replace_editable_range(Payload &p, const EditableRange &range, std::string_view replacement) {
  if (replacement.size() > UINT32_MAX ||
      plainroot_ui_widget_accessible_replace_text_v1(
          range.widget, range.start, range.end, replacement.data(),
          static_cast<uint32_t>(replacement.size())) != PLAINROOT_UI_RESULT_OK)
    return false;
  if (p.window) plainroot_toolkit_window_request_redraw(p.window);
  return true;
}

void copy_editable_range(AtkEditableText *object, int start, int end, bool cut) {
  auto &p = data(object);
  const auto range = editable_range(p, start, end);
  if (!range || range->start == range->end || !p.window->keyboard_focused) return;
  const auto copied = range->text.substr(range->start, range->end - range->start);
  if (plainroot_wayland_display_set_clipboard_text_v1(
          p.window->application->display, copied.data(), copied.size(), nullptr, 0) && cut)
    replace_editable_range(p, *range, {});
}

void editable_text_init(gpointer type, gpointer) {
  auto *iface = static_cast<AtkEditableTextIface *>(type);
  iface->set_text_contents = [](AtkEditableText *object, const gchar *replacement) {
    auto &p = data(object);
    if (const auto range = editable_range(p, 0, -1); range && replacement)
      replace_editable_range(p, *range, replacement);
  };
  iface->insert_text = [](AtkEditableText *object, const gchar *text, gint bytes, gint *position) {
    if (!text || !position || bytes < -1) return;
    auto &p = data(object);
    const auto range = editable_range(p, *position, *position);
    std::string_view replacement(text);
    if (bytes >= 0) replacement = replacement.substr(0, static_cast<size_t>(bytes));
    if (!range || !g_utf8_validate(replacement.data(), replacement.size(), nullptr)) return;
    const auto inserted = g_utf8_strlen(replacement.data(), replacement.size());
    if (inserted <= G_MAXINT - *position && replace_editable_range(p, *range, replacement))
      *position += static_cast<int>(inserted);
  };
  iface->delete_text = [](AtkEditableText *object, int start, int end) {
    auto &p = data(object);
    if (const auto range = editable_range(p, start, end))
      replace_editable_range(p, *range, {});
  };
  iface->copy_text = [](AtkEditableText *object, int start, int end) {
    copy_editable_range(object, start, end, false);
  };
  iface->cut_text = [](AtkEditableText *object, int start, int end) {
    copy_editable_range(object, start, end, true);
  };
  iface->paste_text = [](AtkEditableText *object, int position) {
    auto &p = data(object);
    if (!editable_range(p, position, position) || !p.window->keyboard_focused) return;
    const char *clipboard = nullptr;
    size_t size = 0;
    if (!plainroot_wayland_display_get_clipboard_text_v1(
            p.window->application->display, 1000, &clipboard, &size, nullptr, 0) || !size)
      return;
    if (const auto range = editable_range(p, position, position))
      replace_editable_range(p, *range, {clipboard, size});
  };
}

gchar *string_at_offset(AtkText *o, int offset, AtkTextGranularity granularity,
                        int *start, int *end) {
  const auto &s = data(o).text;
  *start = *end = -1;
  if (offset < 0 || offset >= length(s)) return nullptr;
  const char *first = s.c_str(), *at = g_utf8_offset_to_pointer(first, offset);
  if (granularity == ATK_TEXT_GRANULARITY_CHAR) {
    *start = offset;
    *end = offset + 1;
  } else if (granularity == ATK_TEXT_GRANULARITY_LINE || granularity == ATK_TEXT_GRANULARITY_PARAGRAPH) {
    const size_t byte = at - first;
    auto before = byte ? s.rfind('\n', byte - 1) : std::string::npos;
    auto after = s.find('\n', byte);
    *start = before == std::string::npos ? 0 : g_utf8_pointer_to_offset(first, first + before + 1);
    *end = after == std::string::npos ? length(s) : g_utf8_pointer_to_offset(first, first + after + 1);
  } else {
    UErrorCode error = U_ZERO_ERROR;
    UText text = UTEXT_INITIALIZER;
    utext_openUTF8(&text, first, s.size(), &error);
    auto *iterator = ubrk_open(granularity == ATK_TEXT_GRANULARITY_WORD ? UBRK_WORD : UBRK_SENTENCE,
                               nullptr, nullptr, 0, &error);
    if (U_SUCCESS(error)) ubrk_setUText(iterator, &text, &error);
    if (U_SUCCESS(error)) {
      const auto next = ubrk_following(iterator, static_cast<int32_t>(at - first));
      const auto prev = ubrk_previous(iterator);
      if (prev >= 0 && next >= 0) {
        *start = g_utf8_pointer_to_offset(first, first + prev);
        *end = g_utf8_pointer_to_offset(first, first + next);
      }
    }
    ubrk_close(iterator);
    utext_close(&text);
  }
  return *start < 0 ? nullptr : text_range(o, *start, *end);
}
AtkTextRectangle text_extents(AtkText *object, int start, int end, AtkCoordType coordinates) {
  const auto &p = data(object);
  AtkTextRectangle result{-1, -1, 0, 0};
  if (p.text_spans.empty() || !p.states[ATK_STATE_SHOWING] ||
      start < 0 || end <= start || end > length(p.text))
    return result;
  const auto *text = p.text.c_str();
  const auto first = g_utf8_offset_to_pointer(text, start) - text;
  const auto last = g_utf8_offset_to_pointer(text, end) - text;
  auto span = std::upper_bound(p.text_spans.begin(), p.text_spans.end(), first,
      [](auto byte, const auto &entry) { return byte < entry.end_byte; });
  if (span == p.text_spans.end() || span->start_byte >= last) return result;

  float left = span->bounds.x, top = span->bounds.y;
  float right = left + span->bounds.width, bottom = top + span->bounds.height;
  for (++span; span != p.text_spans.end() && span->start_byte < last; ++span) {
    const auto &bounds = span->bounds;
    left = std::min(left, bounds.x);
    top = std::min(top, bounds.y);
    right = std::max(right, bounds.x + bounds.width);
    bottom = std::max(bottom, bounds.y + bounds.height);
  }
  if (coordinates == ATK_XY_PARENT) {
    if (auto *parent = atk_object_get_parent(ATK_OBJECT(object))) {
      const auto &bounds = data(parent).bounds;
      left -= bounds.x;
      right -= bounds.x;
      top -= bounds.y;
      bottom -= bounds.y;
    }
  }
  const auto floor_left = std::floor(left), floor_top = std::floor(top);
  const auto width = std::ceil(right) - floor_left, height = std::ceil(bottom) - floor_top;
  constexpr double minimum = std::numeric_limits<int>::min();
  constexpr double maximum = std::numeric_limits<int>::max();
  const auto valid_coordinate = [](double value) { return value >= minimum && value <= maximum; };
  if (!valid_coordinate(floor_left) || !valid_coordinate(floor_top) ||
      !valid_coordinate(width) || !valid_coordinate(height))
    return result;
  // Compositor-neutral Wayland clients cannot resolve absolute screen positions.
  result.x = coordinates == ATK_XY_SCREEN ? G_MININT : static_cast<int>(floor_left);
  result.y = coordinates == ATK_XY_SCREEN ? G_MININT : static_cast<int>(floor_top);
  result.width = static_cast<int>(width);
  result.height = static_cast<int>(height);
  return result;
}

int text_offset_at_point(AtkText *object, int x, int y, AtkCoordType coordinates) {
  const auto &p = data(object);
  if (coordinates == ATK_XY_SCREEN || !p.states[ATK_STATE_SHOWING]) return -1;
  float window_x = x, window_y = y;
  if (coordinates == ATK_XY_PARENT) {
    if (auto *parent = atk_object_get_parent(ATK_OBJECT(object))) {
      window_x += data(parent).bounds.x;
      window_y += data(parent).bounds.y;
    }
  }
  for (const auto &span : p.text_spans) {
    const auto &bounds = span.bounds;
    if (window_x >= bounds.x && window_x < bounds.x + bounds.width &&
        window_y >= bounds.y && window_y < bounds.y + bounds.height)
      return g_utf8_pointer_to_offset(p.text.c_str(), p.text.c_str() + span.start_byte);
  }
  return -1;
}

void text_init(gpointer type, gpointer) {
  auto *iface = static_cast<AtkTextIface *>(type);
  iface->get_text = text_range;
  iface->get_string_at_offset = string_at_offset;
  iface->get_character_extents = [](AtkText *o, int offset, int *x, int *y, int *width,
                                    int *height, AtkCoordType coordinates) {
    const auto bounds = offset == G_MAXINT ? AtkTextRectangle{-1, -1, 0, 0}
                                           : text_extents(o, offset, offset + 1, coordinates);
    if (x) *x = bounds.x;
    if (y) *y = bounds.y;
    if (width) *width = bounds.width;
    if (height) *height = bounds.height;
  };
  iface->get_range_extents = [](AtkText *o, int start, int end, AtkCoordType coordinates,
                                AtkTextRectangle *bounds) {
    if (bounds) *bounds = text_extents(o, start, end, coordinates);
  };
  iface->get_offset_at_point = text_offset_at_point;
  iface->set_caret_offset = [](AtkText *o, int i) { return set_text_selection(o, i, i); };
  iface->set_selection = [](AtkText *o, int index, int start, int end) -> gboolean {
    return index == 0 && set_text_selection(o, start, end);
  };
  iface->add_selection = [](AtkText *o, int start, int end) -> gboolean {
    return data(o).anchor == data(o).caret && set_text_selection(o, start, end);
  };
  iface->remove_selection = [](AtkText *o, int index) -> gboolean {
    return index == 0 && set_text_selection(o, data(o).caret, data(o).caret);
  };
  iface->get_character_count = [](AtkText *o) { return length(data(o).text); };
  iface->get_character_at_offset = [](AtkText *o, gint i) -> gunichar {
    const auto &s = data(o).text;
    return i >= 0 && i < length(s) ? g_utf8_get_char(g_utf8_offset_to_pointer(s.c_str(), i)) : 0;
  };
  iface->get_n_selections = [](AtkText *o) { return data(o).caret == data(o).anchor ? 0 : 1; };
  iface->get_caret_offset = [](AtkText *o) { return data(o).caret; };
  iface->get_selection = [](AtkText *o, int i, int *start, int *end) -> gchar * {
    const auto &p = data(o);
    if (i || p.anchor == p.caret) return nullptr;
    *start = std::min(p.anchor, p.caret);
    *end = std::max(p.anchor, p.caret);
    return text_range(o, *start, *end);
  };
}
void value_init(gpointer type, gpointer) {
  auto *iface = static_cast<AtkValueIface *>(type);
  iface->set_value = [](AtkValue *o, gdouble value) {
    auto &p = data(o);
    auto *widget = resolve(p);
    if (widget && plainroot_ui_widget_set_accessible_value_v1(widget, value) == PLAINROOT_UI_RESULT_OK && p.window)
      plainroot_toolkit_window_request_redraw(p.window);
  };
  iface->get_value_and_text = [](AtkValue *o, gdouble *v, gchar **s) {
    if (v) *v = data(o).value;
    if (s) *s = data(o).value_text.empty() ? nullptr : g_strdup(data(o).value_text.c_str());
  };
  iface->get_range = [](AtkValue *o) { return atk_range_new(data(o).minimum, data(o).maximum, nullptr); };
  iface->get_increment = [](AtkValue *o) { return data(o).step; };
}

void table_init(gpointer type, gpointer) {
  auto *iface = static_cast<AtkTableIface *>(type);
  iface->get_n_rows = [](AtkTable *o) { return static_cast<int>(data(o).rows); };
  iface->get_n_columns = [](AtkTable *o) { return static_cast<int>(data(o).columns); };
  iface->get_column_header = [](AtkTable *o, int col) -> AtkObject * {
    const auto &p = data(o);
    if (col < 0 || static_cast<unsigned>(col) >= p.columns) return nullptr;
    const auto it = p.parts.find(1 + col);
    return it == p.parts.end() ? nullptr : it->second;
  };
  iface->ref_at = [](AtkTable *o, int row, int col) -> AtkObject * {
    const auto &p = data(o);
    if (row < 0 || col < 0 || static_cast<unsigned>(row) >= p.rows ||
        static_cast<unsigned>(col) >= p.columns) return nullptr;
    const uint64_t key = 1 + (static_cast<uint64_t>(row) + 1) * p.columns + col;
    const auto it = p.parts.find(key);
    if (it == p.parts.end()) return nullptr;
    auto *cell = it->second;
    return ATK_OBJECT(g_object_ref(cell));
  };
}
// AT-SPI infers supported interfaces from each instance's GType.
enum { Action = 1, Text = 2, Value = 4, Window = 8, Table = 16, EditableText = 32 };
GType accessible_type(unsigned mask) {
  if (!mask) return plain_node_get_type();
  static GType types[64]{};
  if (!types[mask]) {
    const auto name = "PlainrootAccessible" + std::to_string(mask);
    const auto type = g_type_register_static_simple(plain_node_get_type(), name.c_str(),
        sizeof(PlainNodeClass), nullptr, sizeof(PlainNode), nullptr, GTypeFlags(0));
    auto add = [&](unsigned bit, GType interface, GInterfaceInitFunc init) {
      if (mask & bit) {
        const GInterfaceInfo info{init, nullptr, nullptr};
        g_type_add_interface_static(type, interface, &info);
      }
    };
    add(Action, ATK_TYPE_ACTION, action_init);
    add(Text, ATK_TYPE_TEXT, text_init);
    add(EditableText, ATK_TYPE_EDITABLE_TEXT, editable_text_init);
    add(Value, ATK_TYPE_VALUE, value_init);
    add(Window, ATK_TYPE_WINDOW, nullptr);
    add(Table, ATK_TYPE_TABLE, table_init);
    types[mask] = type;
  }
  return types[mask];
}
AtkObject *make_node(unsigned interfaces, AtkRole role) {
  auto *node = ATK_OBJECT(g_object_new(accessible_type(interfaces), nullptr));
  atk_object_initialize(node, nullptr);
  atk_object_set_role(node, role);
  return node;
}

AtkRole role_for(unsigned role, const plainroot_ui_accessible_details_v1 &d) {
  // Indexed by the stable plainroot_ui_widget_role_v1 ABI.
  static constexpr AtkRole roles[] = {
    ATK_ROLE_UNKNOWN, ATK_ROLE_PANEL, ATK_ROLE_LABEL, ATK_ROLE_PUSH_BUTTON, ATK_ROLE_ENTRY,
    ATK_ROLE_CHECK_BOX, ATK_ROLE_GROUPING, ATK_ROLE_RADIO_BUTTON, ATK_ROLE_FORM, ATK_ROLE_TEXT,
    ATK_ROLE_SWITCH, ATK_ROLE_SLIDER, ATK_ROLE_SPIN_BUTTON, ATK_ROLE_LIST_BOX, ATK_ROLE_LIST_ITEM,
    ATK_ROLE_SCROLL_PANE, ATK_ROLE_IMAGE, ATK_ROLE_PANEL, ATK_ROLE_PANEL, ATK_ROLE_PANEL,
    ATK_ROLE_LAYERED_PANE, ATK_ROLE_PANEL, ATK_ROLE_SPLIT_PANE, ATK_ROLE_COMBO_BOX, ATK_ROLE_PANEL,
    ATK_ROLE_PAGE_TAB_LIST, ATK_ROLE_PAGE_TAB, ATK_ROLE_TEXT, ATK_ROLE_LINK, ATK_ROLE_INFO_BAR,
    ATK_ROLE_SEPARATOR, ATK_ROLE_TOGGLE_BUTTON, ATK_ROLE_GROUPING, ATK_ROLE_RADIO_BUTTON,
    ATK_ROLE_PUSH_BUTTON, ATK_ROLE_TABLE, ATK_ROLE_GROUPING, ATK_ROLE_LIST, ATK_ROLE_LIST_ITEM,
    ATK_ROLE_ICON, ATK_ROLE_PANEL, ATK_ROLE_PUSH_BUTTON, ATK_ROLE_MENU, ATK_ROLE_MENU_ITEM,
    ATK_ROLE_SEPARATOR, ATK_ROLE_PROGRESS_BAR, ATK_ROLE_NOTIFICATION, ATK_ROLE_CALENDAR,
    ATK_ROLE_DATE_EDITOR, ATK_ROLE_LIST_ITEM, ATK_ROLE_TREE, ATK_ROLE_TREE_ITEM, ATK_ROLE_GROUPING,
    ATK_ROLE_TABLE_ROW, ATK_ROLE_GROUPING, ATK_ROLE_PANEL, ATK_ROLE_TOOL_BAR,
    ATK_ROLE_TERMINAL, ATK_ROLE_CHART
  };
  static_assert(std::size(roles) == PLAINROOT_UI_WIDGET_CHART + 1);
  if (d.protected_text) return ATK_ROLE_PASSWORD_TEXT;
  if (d.checkable && role == PLAINROOT_UI_WIDGET_MENU_ITEM) return ATK_ROLE_CHECK_MENU_ITEM;
  if (d.checkable && (role == PLAINROOT_UI_WIDGET_CHIP || role == PLAINROOT_UI_WIDGET_BUTTON))
    return ATK_ROLE_TOGGLE_BUTTON;
  return role < std::size(roles) ? roles[role] : ATK_ROLE_UNKNOWN;
}
std::vector<uint32_t> actions_for(AtkRole role, bool expandable) {
  using enum plainroot_ui_accessibility_action_v1;
  switch (role) {
  case ATK_ROLE_SLIDER: case ATK_ROLE_SPIN_BUTTON:
    return {PLAINROOT_UI_ACCESSIBILITY_ACTION_INCREMENT, PLAINROOT_UI_ACCESSIBILITY_ACTION_DECREMENT};
  case ATK_ROLE_TREE_ITEM:
    if (expandable) return {PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT, PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND,
                           PLAINROOT_UI_ACCESSIBILITY_ACTION_COLLAPSE};
    return {PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT};
  case ATK_ROLE_PAGE_TAB: return {PLAINROOT_UI_ACCESSIBILITY_ACTION_SELECT};
  case ATK_ROLE_PUSH_BUTTON: case ATK_ROLE_TOGGLE_BUTTON: case ATK_ROLE_CHECK_BOX:
  case ATK_ROLE_RADIO_BUTTON: case ATK_ROLE_SWITCH: case ATK_ROLE_COMBO_BOX: case ATK_ROLE_LINK:
  case ATK_ROLE_MENU_ITEM: case ATK_ROLE_CHECK_MENU_ITEM:
    return {PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT};
  default: return {};
  }
}

void set_states(AtkObject *node, const States &states) {
  auto &payload = data(node);
  auto changed = payload.states ^ states;
  payload.states = states;
  if (changed[ATK_STATE_FOCUSED]) {
    payload.pending_focus = states[ATK_STATE_FOCUSED];
    if (payload.pending_focus) changed.reset(ATK_STATE_FOCUSED);
  }
  if (!payload.published) return;
  for (size_t i = 1; i < changed.size(); ++i)
    if (changed[i]) atk_object_notify_state_change(node, i, states[i]);
}

void notify_focus(AtkObject *node) {
  auto &payload = data(node);
  if (std::exchange(payload.pending_focus, false))
    atk_object_notify_state_change(node, ATK_STATE_FOCUSED, TRUE);
  if (std::exchange(payload.pending_active_descendant, false)) {
    auto active = payload.parts.find(payload.active_descendant);
    if (active != payload.parts.end())
      g_signal_emit_by_name(node, "active-descendant-changed", active->second);
  }
  for (auto *child : payload.children) notify_focus(child);
}

void publish_subtree(AtkObject *node) {
  if (data(node).published) return;
  data(node).published = true;
  for (auto *child : data(node).children) publish_subtree(child);
}
void set_children(AtkObject *parent, std::vector<AtkObject *> children) {
  auto &previous = data(parent).children;
  if (previous == children) return;
  // Announce removal at the old index and insertion at the new index.
  for (size_t i = previous.size(); i-- > 0;) {
    if (i < children.size() && children[i] == previous[i]) continue;
    auto *old = previous[i];
    previous.erase(previous.begin() + i);
    if (atk_object_get_parent(old) == parent) atk_object_set_parent(old, nullptr);
    if (data(parent).published) g_signal_emit_by_name(parent, "children-changed::remove", static_cast<guint>(i), old);
  }
  for (size_t i = 0; i < children.size(); ++i) {
    if (i < previous.size() && previous[i] == children[i]) continue;
    previous.insert(previous.begin() + i, children[i]);
    atk_object_set_parent(children[i], parent);
    if (data(parent).published) {
      publish_subtree(children[i]);
      g_signal_emit_by_name(parent, "children-changed::add", static_cast<guint>(i), children[i]);
    }
  }
}
void detach(AtkObject *node) {
  data(node).window = nullptr;
  data(node).children.clear();
  for (auto &[key, part] : data(node).parts) detach(part);
  data(node).parts.clear();
  atk_object_set_parent(node, nullptr);
  States defunct;
  defunct.set(ATK_STATE_DEFUNCT);
  set_states(node, defunct);
  g_object_unref(node);
}
struct WindowTree {
  AtkObject *frame = nullptr;
  uint64_t revision = 0;
  std::unordered_map<uint64_t, AtkObject *> nodes;
};
struct Bridge {
  AtkObject *root = nullptr;
  std::unordered_map<plainroot_toolkit_window *, WindowTree> windows;
  std::optional<bool> enabled;
  GDBusProxy *status = nullptr;
  bool watching = false;
};
Bridge &bridge() {
  static Bridge instance;
  return instance;
}

bool window_is_showing(const plainroot_toolkit_window *window) {
  return window->configured && !window->suspended && !window->closed && window->width && window->height;
}

void refresh_node(AtkObject *node, const plainroot_ui_widget *widget,
                  const plainroot_ui_accessibility_info_v1 &info,
                  const plainroot_ui_accessible_details_v1 &d) {
  auto &p = data(node);
  const char *name = info.name_utf8 ? info.name_utf8 : "";
  const char *description = info.description_utf8 ? info.description_utf8 : "";
  if (g_strcmp0(atk_object_get_name(node), name)) atk_object_set_name(node, name);
  if (g_strcmp0(atk_object_get_description(node), description)) atk_object_set_description(node, description);
  p.bounds.struct_size = sizeof(p.bounds);
  plainroot_ui_widget_accessible_bounds_v1(widget, &p.bounds);
  p.level = info.level;
  p.position = info.position_in_set;
  p.size = info.set_size;
  auto role = atk_object_get_role(node);
  States states;
  states.set(ATK_STATE_VISIBLE);
  states.set(ATK_STATE_SHOWING, window_is_showing(p.window) && (info.state & PLAINROOT_UI_WIDGET_STATE_SHOWING));
  states.set(ATK_STATE_MANAGES_DESCENDANTS, p.states[ATK_STATE_MANAGES_DESCENDANTS]);
  states.set(ATK_STATE_FOCUSABLE, d.focusable || role == ATK_ROLE_TREE_ITEM);
  states.set(ATK_STATE_SELECTABLE, role == ATK_ROLE_PAGE_TAB || role == ATK_ROLE_TREE_ITEM ||
      role == ATK_ROLE_RADIO_BUTTON || info.role == PLAINROOT_UI_WIDGET_LIST_BOX_OPTION ||
      info.role == PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM);
  states.set(ATK_STATE_CHECKABLE, d.checkable || role == ATK_ROLE_RADIO_BUTTON);
  states.set(ATK_STATE_EXPANDABLE, d.expandable);
  states.set(ATK_STATE_MODAL, role == ATK_ROLE_DIALOG);
  states.set(ATK_STATE_EDITABLE, d.editable);
  states.set(ATK_STATE_MULTI_LINE, info.role == PLAINROOT_UI_WIDGET_TEXT_AREA ||
      role == ATK_ROLE_TERMINAL);
  states.set(ATK_STATE_READ_ONLY, role == ATK_ROLE_TERMINAL);
  states.set(ATK_STATE_SINGLE_LINE, info.role == PLAINROOT_UI_WIDGET_TEXT_FIELD);
  states.set(ATK_STATE_ENABLED, info.state & PLAINROOT_UI_WIDGET_STATE_ENABLED);
  states.set(ATK_STATE_SENSITIVE, states[ATK_STATE_ENABLED]);
  states.set(ATK_STATE_FOCUSED, p.window->keyboard_focused && (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED));
  states.set(ATK_STATE_SELECTED, info.state & PLAINROOT_UI_WIDGET_STATE_SELECTED);
  states.set(ATK_STATE_CHECKED, (info.state & PLAINROOT_UI_WIDGET_STATE_CHECKED) ||
      (role == ATK_ROLE_RADIO_BUTTON && states[ATK_STATE_SELECTED]));
  states.set(ATK_STATE_PRESSED, info.state & PLAINROOT_UI_WIDGET_STATE_PRESSED);
  states.set(ATK_STATE_INVALID_ENTRY, info.state & PLAINROOT_UI_WIDGET_STATE_INVALID);
  states.set(ATK_STATE_EXPANDED, info.state & PLAINROOT_UI_WIDGET_STATE_EXPANDED);
  states.set(ATK_STATE_BUSY, info.state & PLAINROOT_UI_WIDGET_STATE_BUSY);
  if (d.has_text) {
    const plainroot_ui_accessible_text_span_v1 *spans = nullptr;
    size_t span_count = 0;
    if (plainroot_ui_widget_accessible_text_geometry_v1(widget, &spans, &span_count) ==
            PLAINROOT_UI_RESULT_OK && span_count)
      p.text_spans.assign(spans, spans + span_count);
    else
      p.text_spans.clear();
    if (p.text.compare(0, p.text.size(), d.text_utf8, d.text_length)) {
      // Report the edited span. Keep byte comparisons on UTF-8 boundaries
      // before converting to the character offsets required by AT-SPI.
      auto &old = p.text;
      std::string_view next(d.text_utf8, d.text_length);
      size_t prefix = 0;
      while (prefix < old.size() && prefix < next.size() && old[prefix] == next[prefix]) ++prefix;
      auto continuation = [](char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; };
      while (prefix && prefix < next.size() && continuation(next[prefix])) --prefix;
      size_t old_end = old.size(), new_end = next.size();
      while (old_end > prefix && new_end > prefix && old[old_end - 1] == next[new_end - 1]) {
        --old_end;
        --new_end;
      }
      while (new_end < next.size() && continuation(next[new_end])) { ++old_end; ++new_end; }
      const int offset = g_utf8_strlen(old.data(), prefix);
      const int removed = g_utf8_strlen(old.data() + prefix, old_end - prefix);
      const int added = g_utf8_strlen(next.data() + prefix, new_end - prefix);
      if (p.published && removed) g_signal_emit_by_name(node, "text-changed::delete", offset, removed);
      old.assign(next);
      if (p.published && added) g_signal_emit_by_name(node, "text-changed::insert", offset, added);
    }
    const auto caret = static_cast<int>(g_utf8_strlen(d.text_utf8, d.caret_byte));
    const auto anchor = static_cast<int>(g_utf8_strlen(d.text_utf8, d.anchor_byte));
    const bool selection_changed = (caret != anchor || p.caret != p.anchor) &&
        (caret != p.caret || anchor != p.anchor);
    const bool moved = caret != p.caret;
    p.caret = caret;
    p.anchor = anchor;
    if (p.published && moved) g_signal_emit_by_name(node, "text-caret-moved", caret);
    if (p.published && selection_changed) g_signal_emit_by_name(node, "text-selection-changed");
  }
  const char *value_text = info.value_utf8 ? info.value_utf8 : "";
  if (p.value != info.value || p.value_text != value_text) {
    p.value = info.value;
    p.value_text = value_text;
    if (p.published && ATK_IS_VALUE(node)) g_signal_emit_by_name(node, "value-changed", p.value, p.value_text.c_str());
  }
  p.minimum = d.minimum;
  p.maximum = d.maximum;
  p.step = d.increment;
  set_states(node, states);
}

void refresh_parts(AtkObject *owner, const plainroot_ui_widget *widget,
                   std::vector<AtkObject *> &children) {
  struct Parts {
    AtkObject *owner;
    std::vector<AtkObject *> &children;
    std::unordered_set<uint64_t> seen;
    uint64_t active_header = 0;
    bool sortable = false;
  } parts{owner, children, {}};
  auto &p = data(owner);
  p.rows = p.columns = 0;
  plainroot_ui_widget_visit_accessible_parts_v1(widget, [](void *user, const plainroot_ui_accessible_part_v1 *part) {
    auto &parts = *static_cast<Parts *>(user);
    auto &parent = data(parts.owner);
    auto &node = parent.parts[part->key];
    const bool header = part->role == PLAINROOT_UI_ACCESSIBLE_TABLE_HEADER;
    const bool interactive = part->role == PLAINROOT_UI_ACCESSIBLE_LINK ||
        part->role == PLAINROOT_UI_ACCESSIBLE_DATE || header;
    if (!node) {
      AtkRole role = ATK_ROLE_TABLE_CELL;
      if (header) role = ATK_ROLE_TABLE_COLUMN_HEADER;
      if (part->role == PLAINROOT_UI_ACCESSIBLE_LINK) role = ATK_ROLE_LINK;
      if (part->role == PLAINROOT_UI_ACCESSIBLE_DATE) role = ATK_ROLE_PUSH_BUTTON;
      node = make_node(interactive ? Action : 0, role);
      data(node).window = parent.window;
      data(node).id = parent.id;
      data(node).part = part->key;
    }
    auto &p = data(node);
    p.actions.clear();
    if (part->actionable) p.actions.push_back(PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT);
    p.bounds = part->bounds;
    const std::string name(part->name_utf8, part->name_length);
    if (g_strcmp0(atk_object_get_name(node), name.c_str())) atk_object_set_name(node, name.c_str());
    States states;
    states.set(ATK_STATE_VISIBLE);
    states.set(ATK_STATE_SHOWING, parent.states[ATK_STATE_SHOWING] && (part->state & PLAINROOT_UI_WIDGET_STATE_SHOWING));
    states.set(ATK_STATE_ENABLED, parent.states[ATK_STATE_ENABLED] && (part->state & PLAINROOT_UI_WIDGET_STATE_ENABLED));
    states.set(ATK_STATE_SENSITIVE, states[ATK_STATE_ENABLED]);
    const bool focused = parent.window->keyboard_focused &&
                         (part->state & PLAINROOT_UI_WIDGET_STATE_FOCUSED);
    const bool active_header = header && part->actionable && focused &&
                               parent.states[ATK_STATE_FOCUSED] && states[ATK_STATE_ENABLED];
    states.set(ATK_STATE_FOCUSED, focused && !header);
    states.set(ATK_STATE_ACTIVE, active_header);
    states.set(ATK_STATE_SELECTED, part->state & PLAINROOT_UI_WIDGET_STATE_SELECTED);
    if (part->role == PLAINROOT_UI_ACCESSIBLE_DATE) states.set(ATK_STATE_SELECTABLE);
    set_states(node, states);
    if (header) {
      parent.columns = std::max(parent.columns, part->column + 1);
      parts.sortable |= part->actionable;
      if (active_header) parts.active_header = part->key;
    }
    if (part->role == PLAINROOT_UI_ACCESSIBLE_TABLE_CELL)
      parent.rows = std::max(parent.rows, part->row + 1);
    parts.children.push_back(node);
    parts.seen.insert(part->key);
  }, &parts);
  set_children(owner, std::move(children));
  for (auto it = p.parts.begin(); it != p.parts.end();) {
    if (parts.seen.contains(it->first)) { ++it; continue; }
    detach(it->second);
    it = p.parts.erase(it);
  }
  if (p.states[ATK_STATE_MANAGES_DESCENDANTS] != parts.sortable) {
    auto states = p.states;
    states.set(ATK_STATE_MANAGES_DESCENDANTS, parts.sortable);
    set_states(owner, states);
  }
  // Keep input focus on the table and announce a header after its accessible
  // child is published. Periodic row updates preserve the same header key.
  if (p.active_descendant != parts.active_header) {
    p.active_descendant = parts.active_header;
    p.pending_active_descendant = p.active_descendant != 0;
  }
}
AtkObject *visit(plainroot_toolkit_window *window, WindowTree &tree,
                 const plainroot_ui_widget *widget, std::unordered_set<uint64_t> &seen, bool modal = false) {
  uint64_t id;
  plainroot_ui_accessibility_info_v1 info{};
  plainroot_ui_accessible_details_v1 d{};
  info.struct_size = sizeof(info);
  d.struct_size = sizeof(d);
  if (plainroot_ui_widget_get_accessibility_id_v1(widget, &id) ||
      !seen.insert(id).second || plainroot_ui_widget_accessibility_v1(widget, &info) ||
      plainroot_ui_widget_accessible_details_v1(widget, &d)) return nullptr;
  auto role = modal ? ATK_ROLE_DIALOG : role_for(info.role, d);
  auto actions = actions_for(role, d.expandable);
  if (info.role == PLAINROOT_UI_WIDGET_LIST_BOX_OPTION || info.role == PLAINROOT_UI_WIDGET_NAVIGATION_DRAWER_ITEM)
    actions = {PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT};
  if (info.role == PLAINROOT_UI_WIDGET_DISCLOSURE || info.role == PLAINROOT_UI_WIDGET_DROPDOWN) {
    actions.push_back(PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND);
    actions.push_back(PLAINROOT_UI_ACCESSIBILITY_ACTION_COLLAPSE);
  } else if (info.role == PLAINROOT_UI_WIDGET_SPLIT_BUTTON) {
    actions.push_back(PLAINROOT_UI_ACCESSIBILITY_ACTION_EXPAND);
  }
  const unsigned interfaces = (info.role == PLAINROOT_UI_WIDGET_TABLE ? Table : 0) | (actions.empty() ? 0 : Action) | (d.has_text ? Text : 0) |
      (info.has_value && info.role != PLAINROOT_UI_WIDGET_DATE_PICKER ? Value : 0) |
      (plainroot_ui_widget_supports_accessible_text_edit_v1(widget) ? EditableText : 0);
  auto &node = tree.nodes[id];
  if (node && G_OBJECT_TYPE(node) != accessible_type(interfaces)) {
    // A widget may gain or lose an interface, e.g. determinate progress.
    // Defer releasing the old object until the parent has been reconciled.
    auto *old = node;
    if (auto *parent = atk_object_get_parent(old)) {
      auto siblings = data(parent).children;
      std::erase(siblings, old);
      set_children(parent, std::move(siblings));
    }
    set_children(old, {});
    detach(old);
    node = nullptr;
  }
  if (!node) {
    node = make_node(interfaces, role);
    data(node).window = window;
    data(node).id = id;
    const auto identifier = std::to_string(window->id) + "/" + std::to_string(id);
    atk_object_set_accessible_id(node, identifier.c_str());
  }
  if (atk_object_get_role(node) != role) atk_object_set_role(node, role);
  data(node).actions = std::move(actions);
  refresh_node(node, widget, info, d);
  std::vector<AtkObject *> children;
  size_t count = 0;
  plainroot_ui_widget_accessibility_child_count_v1(widget, &count);
  for (size_t i = 0; i < count; ++i) {
    const plainroot_ui_widget *child = nullptr;
    if (!plainroot_ui_widget_accessibility_child_at_v1(widget, i, &child))
      if (auto *object = visit(window, tree, child, seen)) children.push_back(object);
  }
  if (info.role == PLAINROOT_UI_WIDGET_TABLE || info.role == PLAINROOT_UI_WIDGET_DATE_PICKER ||
      info.role == PLAINROOT_UI_WIDGET_RICH_TEXT || !data(node).parts.empty())
    refresh_parts(node, widget, children);
  else set_children(node, std::move(children));
  return node;
}

void drain_events(plainroot_ui_context *context, const WindowTree *tree) {
  plainroot_ui_accessibility_event_v1 event{};
  event.struct_size = sizeof(event);
  while (plainroot_ui_context_next_accessibility_event_v1(context, &event) == PLAINROOT_UI_RESULT_OK &&
         event.changes) {
    if (!tree || !event.message_utf8 || !(event.changes & PLAINROOT_UI_ACCESSIBILITY_CHANGE_ANNOUNCEMENT)) continue;
    const auto it = tree->nodes.find(event.node_id);
    auto *source = it == tree->nodes.end() ? tree->frame : it->second;
    g_signal_emit_by_name(source, "notification", event.message_utf8,
        event.priority == PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_ASSERTIVE ? ATK_LIVE_ASSERTIVE : ATK_LIVE_POLITE);
  }
}

void attach(plainroot_toolkit_window *window, WindowTree &tree) {
  auto *root = bridge().root;
  if (!tree.frame) {
    tree.frame = make_node(Window, window->modal_parent_window ? ATK_ROLE_DIALOG : ATK_ROLE_FRAME);
    data(tree.frame).window = window;
    auto children = data(root).children;
    children.push_back(tree.frame);
    set_children(root, std::move(children));
  }
  if (g_strcmp0(atk_object_get_name(tree.frame), window->title.c_str()))
    atk_object_set_name(tree.frame, window->title.c_str());
  auto &frame = data(tree.frame);
  const auto revision = plainroot_ui_context_accessibility_revision_v1(window->ui_context);
  const bool showing = window_is_showing(window);
  const bool sensitive = !plainroot::toolkit::transient_blocks_input(window);
  if (frame.states[ATK_STATE_SENSITIVE] == sensitive && frame.states[ATK_STATE_SHOWING] == showing && tree.revision == revision && frame.bounds.width == window->width &&
      frame.bounds.height == window->height && frame.states[ATK_STATE_ACTIVE] == window->keyboard_focused)
    return;
  tree.revision = revision;
  frame.bounds = {sizeof(frame.bounds), 0, 0, static_cast<float>(window->width), static_cast<float>(window->height)};
  States states;
  states.set(ATK_STATE_ENABLED);
  states.set(ATK_STATE_SENSITIVE, sensitive);
  states.set(ATK_STATE_MODAL, window->modal_parent_window != nullptr);
  states.set(ATK_STATE_SHOWING, showing);
  states.set(ATK_STATE_VISIBLE);
  states.set(ATK_STATE_ACTIVE, window->keyboard_focused);
  const bool active_changed = states[ATK_STATE_ACTIVE] != frame.states[ATK_STATE_ACTIVE];
  set_states(tree.frame, states);
  if (active_changed) g_signal_emit_by_name(tree.frame, window->keyboard_focused ? "activate" : "deactivate");
  std::unordered_set<uint64_t> seen;
  std::vector<AtkObject *> surfaces;
  uint8_t modal = 0;
  plainroot_ui_context_has_modal_v1(window->ui_context, &modal);
  for (size_t i = 0;; ++i) {
    const plainroot_ui_widget *surface = nullptr;
    if (plainroot_ui_context_accessible_surface_v1(window->ui_context, i, &surface) || !surface) break;
    if (auto *node = visit(window, tree, surface, seen, i == 0 && modal)) surfaces.push_back(node);
  }
  set_children(tree.frame, std::move(surfaces));
  for (auto it = tree.nodes.begin(); it != tree.nodes.end();) {
    if (seen.contains(it->first)) { ++it; continue; }
    detach(it->second);
    it = tree.nodes.erase(it);
  }
  // A focused control can enter the tree with a modal or when a modal closes.
  // Let AT-SPI clients discover it before announcing the focus change.
  notify_focus(tree.frame);
  drain_events(window->ui_context, &tree);
}

void enable() {
  auto &b = bridge();
  if (b.windows.empty()) return;
  if (!b.root) {
    // Another toolkit embedded in this process can own ATK's global root.
    if (atk_get_root()) return;
    // Uninstalled builds use the catalog beside the running Toolkit library.
    Dl_info location{};
    std::error_code error;
    std::filesystem::path locale_directory;
    if (dladdr(reinterpret_cast<const void *>(enable), &location) && location.dli_fname) {
      const auto directory = std::filesystem::absolute(location.dli_fname, error).parent_path();
      if (!error && std::filesystem::exists(directory / "meson-private/coredata.dat", error))
        locale_directory = directory / "po/accessibility";
    }
    plainroot_i18n_bind_domain_v1("plainroot-toolkit-accessibility",
        locale_directory.empty() ? nullptr : locale_directory.c_str(), nullptr, 0);
    // Keep the adapter and its root for the process lifetime. AT-SPI can
    // continue delivering session-bus callbacks after adaptor cleanup.
    auto *util = ATK_UTIL_CLASS(g_type_class_ref(ATK_TYPE_UTIL));
    b.root = make_node(0, ATK_ROLE_APPLICATION);
    data(b.root).published = true;
    const auto *window = b.windows.begin()->first;
    const auto &name = window->app_id.empty() ? window->title : window->app_id;
    if (!g_get_prgname()) g_set_prgname(name.c_str());
    atk_object_set_name(b.root, name.c_str());
    util->get_root = [] { return bridge().root; };
    util->get_toolkit_name = [] { return "Plainroot"; };
    util->get_toolkit_version = [] { return PLAINROOT_TOOLKIT_VERSION; };
    atk_bridge_adaptor_init(nullptr, nullptr);
  }
  for (auto &[w, tree] : b.windows) attach(w, tree);
}
void unpublish_windows() {
  auto &b = bridge();
  if (!b.root) return;
  set_children(b.root, {});
  for (auto &[window, tree] : b.windows) {
    for (auto &[id, node] : tree.nodes) detach(node);
    if (tree.frame) detach(tree.frame);
    tree = {};
  }
}
void check_status(GDBusProxy *proxy) {
  bool enabled = false;
  for (const char *key : {"IsEnabled", "ScreenReaderEnabled"}) {
    auto *value = g_dbus_proxy_get_cached_property(proxy, key);
    if (!value) continue;
    enabled = g_variant_get_boolean(value);
    g_variant_unref(value);
    if (enabled) break;
  }
  auto &b = bridge();
  // Status can change before the next layout has drained disabled events.
  if (!enabled || b.enabled == false)
    for (const auto &entry : b.windows) drain_events(entry.first->ui_context, nullptr);
  b.enabled = enabled;
  if (enabled) enable();
  else unpublish_windows();
}
} // namespace

void plainroot::toolkit::sync_accessible_window(plainroot_toolkit_window *window) {
  auto &b = bridge();
  auto &tree = b.windows[window];
  if (b.status) {
    // Keep the queue available while status is being discovered. Once
    // disabled, drop live events and publish a fresh snapshot on enable.
    if (b.enabled == false) drain_events(window->ui_context, nullptr);
    else if (b.root) attach(window, tree);
    else enable();
    return;
  }
  if (b.watching) return;
  b.watching = true;
  g_dbus_proxy_new_for_bus(G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_NONE, nullptr, "org.a11y.Bus",
      "/org/a11y/bus", "org.a11y.Status", nullptr, [](GObject *, GAsyncResult *result, gpointer) {
    auto *proxy = g_dbus_proxy_new_for_bus_finish(result, nullptr);
    if (!proxy) { bridge().watching = false; return; }
    bridge().status = proxy;
    g_signal_connect(proxy, "g-properties-changed", G_CALLBACK(+[](GDBusProxy *p, GVariant *, gchar **, gpointer) {
      check_status(p);
    }), nullptr);
    check_status(proxy);
  }, nullptr);
}
void plainroot::toolkit::forget_accessible_window(plainroot_toolkit_window *window) {
  auto &b = bridge();
  auto it = b.windows.find(window);
  if (it == b.windows.end()) return;
  auto &tree = it->second;
  if (tree.frame) {
    auto children = data(b.root).children;
    std::erase(children, tree.frame);
    set_children(b.root, std::move(children));
    for (auto &[id, node] : tree.nodes) detach(node);
    detach(tree.frame);
  }
  b.windows.erase(it);
}

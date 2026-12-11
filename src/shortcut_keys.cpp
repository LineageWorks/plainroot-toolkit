#include "internal.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string_view>

#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace {

constexpr uint32_t kModifierMask = PLAINROOT_TOOLKIT_SHORTCUT_SHIFT |
    PLAINROOT_TOOLKIT_SHORTCUT_CONTROL | PLAINROOT_TOOLKIT_SHORTCUT_ALT |
    PLAINROOT_TOOLKIT_SHORTCUT_SUPER;

bool valid_scalar(uint32_t codepoint) {
  return codepoint >= 0x20 && codepoint <= 0x10ffff &&
         !(codepoint >= 0x7f && codepoint <= 0x9f) &&
         !(codepoint >= 0xd800 && codepoint <= 0xdfff);
}

bool valid_key(uint32_t key) {
  if (key == ' ') return false;  // Space has a named toolkit key identifier.
  if (valid_scalar(key)) return true;
  return (key >= PLAINROOT_TOOLKIT_KEY_ESCAPE &&
          key <= PLAINROOT_TOOLKIT_KEY_PAGE_DOWN) ||
         (key >= PLAINROOT_TOOLKIT_KEY_F1 && key <= PLAINROOT_TOOLKIT_KEY_F12);
}

uint32_t keysym_named_key(xkb_keysym_t sym) {
  switch (sym) {
    case XKB_KEY_Escape: return PLAINROOT_TOOLKIT_KEY_ESCAPE;
    case XKB_KEY_Tab: case XKB_KEY_ISO_Left_Tab: return PLAINROOT_TOOLKIT_KEY_TAB;
    case XKB_KEY_Return: case XKB_KEY_KP_Enter: return PLAINROOT_TOOLKIT_KEY_ENTER;
    case XKB_KEY_space: return PLAINROOT_TOOLKIT_KEY_SPACE;
    case XKB_KEY_BackSpace: return PLAINROOT_TOOLKIT_KEY_BACKSPACE;
    case XKB_KEY_Delete: return PLAINROOT_TOOLKIT_KEY_DELETE;
    case XKB_KEY_Left: return PLAINROOT_TOOLKIT_KEY_LEFT;
    case XKB_KEY_Right: return PLAINROOT_TOOLKIT_KEY_RIGHT;
    case XKB_KEY_Up: return PLAINROOT_TOOLKIT_KEY_UP;
    case XKB_KEY_Down: return PLAINROOT_TOOLKIT_KEY_DOWN;
    case XKB_KEY_Home: return PLAINROOT_TOOLKIT_KEY_HOME;
    case XKB_KEY_End: return PLAINROOT_TOOLKIT_KEY_END;
    case XKB_KEY_Page_Up: return PLAINROOT_TOOLKIT_KEY_PAGE_UP;
    case XKB_KEY_Page_Down: return PLAINROOT_TOOLKIT_KEY_PAGE_DOWN;
    default:
      if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12)
        return PLAINROOT_TOOLKIT_KEY_F1 + (sym - XKB_KEY_F1);
      return 0;
  }
}

uint32_t lowercase_codepoint(xkb_keysym_t sym) {
  return xkb_keysym_to_utf32(xkb_keysym_to_lower(sym));
}

xkb_keysym_t keysym_from_codepoint(uint32_t codepoint) {
  return codepoint <= 0xff ? codepoint : (0x01000000u | codepoint);
}

uint32_t decode_single_utf8(std::string_view text) {
  if (text.empty()) return 0;
  const auto *p = reinterpret_cast<const unsigned char *>(text.data());
  uint32_t cp = 0;
  size_t count = 0;
  if (p[0] < 0x80) { cp = p[0]; count = 1; }
  else if ((p[0] & 0xe0) == 0xc0) { cp = p[0] & 0x1f; count = 2; }
  else if ((p[0] & 0xf0) == 0xe0) { cp = p[0] & 0x0f; count = 3; }
  else if ((p[0] & 0xf8) == 0xf0) { cp = p[0] & 0x07; count = 4; }
  if (count != text.size()) return 0;
  for (size_t i = 1; i < count; ++i) {
    if ((p[i] & 0xc0) != 0x80) return 0;
    cp = (cp << 6) | (p[i] & 0x3f);
  }
  if ((count == 2 && cp < 0x80) || (count == 3 && cp < 0x800) ||
      (count == 4 && cp < 0x10000) || !valid_scalar(cp)) return 0;
  return cp;
}

std::string encode_utf8(uint32_t cp) {
  std::string result;
  if (cp < 0x80) result.push_back(static_cast<char>(cp));
  else if (cp < 0x800) {
    result.push_back(static_cast<char>(0xc0 | (cp >> 6)));
    result.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else if (cp < 0x10000) {
    result.push_back(static_cast<char>(0xe0 | (cp >> 12)));
    result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    result.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else {
    result.push_back(static_cast<char>(0xf0 | (cp >> 18)));
    result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
    result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    result.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  }
  return result;
}

std::string lower_ascii(std::string_view value) {
  std::string result(value);
  std::transform(result.begin(), result.end(), result.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return result;
}

uint32_t named_key(std::string_view text) {
  const std::string value = lower_ascii(text);
  if (value == "escape" || value == "esc") return PLAINROOT_TOOLKIT_KEY_ESCAPE;
  if (value == "tab") return PLAINROOT_TOOLKIT_KEY_TAB;
  if (value == "enter" || value == "return") return PLAINROOT_TOOLKIT_KEY_ENTER;
  if (value == "space") return PLAINROOT_TOOLKIT_KEY_SPACE;
  if (value == "plus") return '+';
  if (value == "backspace") return PLAINROOT_TOOLKIT_KEY_BACKSPACE;
  if (value == "delete" || value == "del") return PLAINROOT_TOOLKIT_KEY_DELETE;
  if (value == "left") return PLAINROOT_TOOLKIT_KEY_LEFT;
  if (value == "right") return PLAINROOT_TOOLKIT_KEY_RIGHT;
  if (value == "up") return PLAINROOT_TOOLKIT_KEY_UP;
  if (value == "down") return PLAINROOT_TOOLKIT_KEY_DOWN;
  if (value == "home") return PLAINROOT_TOOLKIT_KEY_HOME;
  if (value == "end") return PLAINROOT_TOOLKIT_KEY_END;
  if (value == "pageup" || value == "page-up") return PLAINROOT_TOOLKIT_KEY_PAGE_UP;
  if (value == "pagedown" || value == "page-down") return PLAINROOT_TOOLKIT_KEY_PAGE_DOWN;
  if (value.size() >= 2 && value[0] == 'f') {
    unsigned number = 0;
    for (size_t i = 1; i < value.size(); ++i) {
      if (value[i] < '0' || value[i] > '9') return 0;
      number = number * 10 + static_cast<unsigned>(value[i] - '0');
    }
    if (number >= 1 && number <= 12) return PLAINROOT_TOOLKIT_KEY_F1 + number - 1;
  }
  return 0;
}

std::string key_name(uint32_t key, uint32_t modifiers) {
  if (key >= PLAINROOT_TOOLKIT_KEY_ESCAPE && key <= PLAINROOT_TOOLKIT_KEY_PAGE_DOWN) {
    switch (key) {
      case PLAINROOT_TOOLKIT_KEY_ESCAPE: return "Escape";
      case PLAINROOT_TOOLKIT_KEY_TAB: return "Tab";
      case PLAINROOT_TOOLKIT_KEY_ENTER: return "Enter";
      case PLAINROOT_TOOLKIT_KEY_SPACE: return "Space";
      case PLAINROOT_TOOLKIT_KEY_BACKSPACE: return "Backspace";
      case PLAINROOT_TOOLKIT_KEY_DELETE: return "Delete";
      case PLAINROOT_TOOLKIT_KEY_LEFT: return "Left";
      case PLAINROOT_TOOLKIT_KEY_RIGHT: return "Right";
      case PLAINROOT_TOOLKIT_KEY_UP: return "Up";
      case PLAINROOT_TOOLKIT_KEY_DOWN: return "Down";
      case PLAINROOT_TOOLKIT_KEY_HOME: return "Home";
      case PLAINROOT_TOOLKIT_KEY_END: return "End";
      case PLAINROOT_TOOLKIT_KEY_PAGE_UP: return "PageUp";
      case PLAINROOT_TOOLKIT_KEY_PAGE_DOWN: return "PageDown";
    }
  }
  if (key >= PLAINROOT_TOOLKIT_KEY_F1 && key <= PLAINROOT_TOOLKIT_KEY_F12)
    return "F" + std::to_string(key - PLAINROOT_TOOLKIT_KEY_F1 + 1);
  if (!valid_scalar(key)) return {};
  if (key == '+' ) return "Plus";
  if (key == ' ') return "Space";
  auto cp = key;
  if (modifiers != 0) {
    const auto sym = keysym_from_codepoint(cp);
    const auto upper = xkb_keysym_to_utf32(xkb_keysym_to_upper(sym));
    if (upper != 0) cp = upper;
  }
  return encode_utf8(cp);
}

bool parse_chord(const char *chord, uint32_t *key, uint32_t *modifiers) {
  if (chord == nullptr || key == nullptr || modifiers == nullptr) return false;
  std::string_view input(chord);
  if (input.empty() || input.size() > 128) return false;
  uint32_t mods = 0;
  size_t start = 0;
  std::string_view key_part;
  while (start < input.size()) {
    const size_t plus = input.find('+', start);
    if (plus == std::string_view::npos) { key_part = input.substr(start); break; }
    const auto token = input.substr(start, plus - start);
    const auto mod = lower_ascii(token);
    uint32_t bit = mod == "ctrl" || mod == "control" ? PLAINROOT_TOOLKIT_SHORTCUT_CONTROL
        : mod == "alt" ? PLAINROOT_TOOLKIT_SHORTCUT_ALT
        : mod == "shift" ? PLAINROOT_TOOLKIT_SHORTCUT_SHIFT
        : mod == "super" || mod == "meta" ? PLAINROOT_TOOLKIT_SHORTCUT_SUPER : 0;
    if (bit == 0 || (mods & bit) != 0) return false;
    mods |= bit;
    start = plus + 1;
  }
  if (key_part.empty()) return false;
  uint32_t parsed = named_key(key_part);
  if (parsed == 0) parsed = decode_single_utf8(key_part);
  if (parsed == 0) return false;
  if (valid_scalar(parsed)) {
    parsed = xkb_keysym_to_utf32(
        xkb_keysym_to_lower(keysym_from_codepoint(parsed)));
    if (!valid_scalar(parsed) || mods == 0) return false;
  }
  if (!valid_key(parsed)) return false;
  *key = parsed;
  *modifiers = mods;
  return true;
}

}  // namespace

namespace plainroot::toolkit {

uint32_t ui_key_from_wayland(const plainroot_wayland_event_v1 &event) {
  const auto sym = static_cast<xkb_keysym_t>(event.keysym);
  struct KeyMapping {
    xkb_keysym_t symbol;
    uint32_t physical;
    plainroot_ui_key_v1 ui;
  };
  static constexpr KeyMapping keys[] = {
      {XKB_KEY_Escape, KEY_ESC, PLAINROOT_UI_KEY_ESCAPE},
      {XKB_KEY_Tab, KEY_TAB, PLAINROOT_UI_KEY_TAB},
      {XKB_KEY_ISO_Left_Tab, KEY_TAB, PLAINROOT_UI_KEY_TAB},
      {XKB_KEY_Return, KEY_ENTER, PLAINROOT_UI_KEY_ENTER},
      {XKB_KEY_KP_Enter, KEY_KPENTER, PLAINROOT_UI_KEY_ENTER},
      {XKB_KEY_space, KEY_SPACE, PLAINROOT_UI_KEY_SPACE},
      {XKB_KEY_BackSpace, KEY_BACKSPACE, PLAINROOT_UI_KEY_BACKSPACE},
      {XKB_KEY_Delete, KEY_DELETE, PLAINROOT_UI_KEY_DELETE},
      {XKB_KEY_Left, KEY_LEFT, PLAINROOT_UI_KEY_LEFT},
      {XKB_KEY_Right, KEY_RIGHT, PLAINROOT_UI_KEY_RIGHT},
      {XKB_KEY_Home, KEY_HOME, PLAINROOT_UI_KEY_HOME},
      {XKB_KEY_End, KEY_END, PLAINROOT_UI_KEY_END},
      {XKB_KEY_Page_Up, KEY_PAGEUP, PLAINROOT_UI_KEY_PAGE_UP},
      {XKB_KEY_Page_Down, KEY_PAGEDOWN, PLAINROOT_UI_KEY_PAGE_DOWN},
      {XKB_KEY_Up, KEY_UP, PLAINROOT_UI_KEY_UP},
      {XKB_KEY_Down, KEY_DOWN, PLAINROOT_UI_KEY_DOWN},
      {XKB_KEY_Insert, KEY_INSERT, PLAINROOT_UI_KEY_INSERT},
      {XKB_KEY_KP_Insert, KEY_INSERT, PLAINROOT_UI_KEY_INSERT},
      {XKB_KEY_F1, KEY_F1, PLAINROOT_UI_KEY_F1},
      {XKB_KEY_F2, KEY_F2, PLAINROOT_UI_KEY_F2},
      {XKB_KEY_F3, KEY_F3, PLAINROOT_UI_KEY_F3},
      {XKB_KEY_F4, KEY_F4, PLAINROOT_UI_KEY_F4},
      {XKB_KEY_F5, KEY_F5, PLAINROOT_UI_KEY_F5},
      {XKB_KEY_F6, KEY_F6, PLAINROOT_UI_KEY_F6},
      {XKB_KEY_F7, KEY_F7, PLAINROOT_UI_KEY_F7},
      {XKB_KEY_F8, KEY_F8, PLAINROOT_UI_KEY_F8},
      {XKB_KEY_F9, KEY_F9, PLAINROOT_UI_KEY_F9},
      {XKB_KEY_F10, KEY_F10, PLAINROOT_UI_KEY_F10},
      {XKB_KEY_F11, KEY_F11, PLAINROOT_UI_KEY_F11},
      {XKB_KEY_F12, KEY_F12, PLAINROOT_UI_KEY_F12},
  };
  // The compositor's keymap also covers remapped and virtual keyboards.
  for (const auto &key : keys) {
    if (sym == key.symbol || (sym == XKB_KEY_NoSymbol && event.code == key.physical))
      return key.ui;
  }
  const uint32_t printable = lowercase_codepoint(sym);
  if ((event.modifiers & PLAINROOT_WAYLAND_MODIFIER_CONTROL) != 0 &&
      (event.modifiers & (PLAINROOT_WAYLAND_MODIFIER_ALT |
                          PLAINROOT_WAYLAND_MODIFIER_SUPER)) == 0) {
    if (printable == 'a') return PLAINROOT_UI_KEY_SELECT_ALL;
    if (printable == 'c') return PLAINROOT_UI_KEY_COPY;
    if (printable == 'x') return PLAINROOT_UI_KEY_CUT;
    if (printable == 'v') return PLAINROOT_UI_KEY_PASTE;
  }
  if (valid_scalar(printable)) return PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + printable;
  return keysym_named_key(sym);
}

uint32_t shortcut_key_from_wayland(const plainroot_wayland_event_v1 &event) {
  if (const auto named = keysym_named_key(static_cast<xkb_keysym_t>(event.keysym));
      named != 0) return named;
  return lowercase_codepoint(static_cast<xkb_keysym_t>(event.keysym));
}

uint32_t shortcut_modifiers_from_wayland(uint32_t modifiers) {
  uint32_t result = 0;
  if (modifiers & PLAINROOT_WAYLAND_MODIFIER_SHIFT) result |= PLAINROOT_TOOLKIT_SHORTCUT_SHIFT;
  if (modifiers & PLAINROOT_WAYLAND_MODIFIER_CONTROL) result |= PLAINROOT_TOOLKIT_SHORTCUT_CONTROL;
  if (modifiers & PLAINROOT_WAYLAND_MODIFIER_ALT) result |= PLAINROOT_TOOLKIT_SHORTCUT_ALT;
  if (modifiers & PLAINROOT_WAYLAND_MODIFIER_SUPER) result |= PLAINROOT_TOOLKIT_SHORTCUT_SUPER;
  return result;
}

}  // namespace plainroot::toolkit


namespace plainroot::toolkit {
bool valid_shortcut_key(uint32_t key) {
  if (!valid_key(key)) return false;
  return !valid_scalar(key) ||
      lowercase_codepoint(keysym_from_codepoint(key)) == key;
}
}  // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_shortcut_parse_v1(
    const char *chord, uint32_t *key, uint32_t *modifiers) {
  return parse_chord(chord, key, modifiers) ? PLAINROOT_TOOLKIT_RESULT_OK
      : PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_shortcut_format_v1(
    uint32_t key, uint32_t modifiers, char *buffer, size_t buffer_size,
    size_t *written) {
  if (!plainroot::toolkit::valid_shortcut_key(key) ||
      (modifiers & ~kModifierMask) != 0 || written == nullptr ||
      (valid_scalar(key) && modifiers == 0))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::string output;
    if (modifiers & PLAINROOT_TOOLKIT_SHORTCUT_CONTROL) output += "Ctrl+";
    if (modifiers & PLAINROOT_TOOLKIT_SHORTCUT_ALT) output += "Alt+";
    if (modifiers & PLAINROOT_TOOLKIT_SHORTCUT_SHIFT) output += "Shift+";
    if (modifiers & PLAINROOT_TOOLKIT_SHORTCUT_SUPER) output += "Super+";
    output += key_name(key, modifiers);
    *written = output.size();
    if (buffer == nullptr || buffer_size <= output.size())
      return PLAINROOT_TOOLKIT_RESULT_BUFFER_TOO_SMALL;
    std::memcpy(buffer, output.c_str(), output.size() + 1);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

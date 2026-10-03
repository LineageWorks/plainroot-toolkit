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

constexpr uint32_t kModifierMask = LATTICE_TOOLKIT_SHORTCUT_SHIFT |
    LATTICE_TOOLKIT_SHORTCUT_CONTROL | LATTICE_TOOLKIT_SHORTCUT_ALT |
    LATTICE_TOOLKIT_SHORTCUT_SUPER;

bool valid_scalar(uint32_t codepoint) {
  return codepoint >= 0x20 && codepoint <= 0x10ffff &&
         !(codepoint >= 0x7f && codepoint <= 0x9f) &&
         !(codepoint >= 0xd800 && codepoint <= 0xdfff);
}

bool valid_key(uint32_t key) {
  if (key == ' ') return false;  // Space has a named toolkit key identifier.
  if (valid_scalar(key)) return true;
  return (key >= LATTICE_TOOLKIT_KEY_ESCAPE &&
          key <= LATTICE_TOOLKIT_KEY_PAGE_DOWN) ||
         (key >= LATTICE_TOOLKIT_KEY_F1 && key <= LATTICE_TOOLKIT_KEY_F12);
}

uint32_t keysym_named_key(xkb_keysym_t sym) {
  switch (sym) {
    case XKB_KEY_Escape: return LATTICE_TOOLKIT_KEY_ESCAPE;
    case XKB_KEY_Tab: case XKB_KEY_ISO_Left_Tab: return LATTICE_TOOLKIT_KEY_TAB;
    case XKB_KEY_Return: case XKB_KEY_KP_Enter: return LATTICE_TOOLKIT_KEY_ENTER;
    case XKB_KEY_space: return LATTICE_TOOLKIT_KEY_SPACE;
    case XKB_KEY_BackSpace: return LATTICE_TOOLKIT_KEY_BACKSPACE;
    case XKB_KEY_Delete: return LATTICE_TOOLKIT_KEY_DELETE;
    case XKB_KEY_Left: return LATTICE_TOOLKIT_KEY_LEFT;
    case XKB_KEY_Right: return LATTICE_TOOLKIT_KEY_RIGHT;
    case XKB_KEY_Up: return LATTICE_TOOLKIT_KEY_UP;
    case XKB_KEY_Down: return LATTICE_TOOLKIT_KEY_DOWN;
    case XKB_KEY_Home: return LATTICE_TOOLKIT_KEY_HOME;
    case XKB_KEY_End: return LATTICE_TOOLKIT_KEY_END;
    case XKB_KEY_Page_Up: return LATTICE_TOOLKIT_KEY_PAGE_UP;
    case XKB_KEY_Page_Down: return LATTICE_TOOLKIT_KEY_PAGE_DOWN;
    default:
      if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12)
        return LATTICE_TOOLKIT_KEY_F1 + (sym - XKB_KEY_F1);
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
  if (value == "escape" || value == "esc") return LATTICE_TOOLKIT_KEY_ESCAPE;
  if (value == "tab") return LATTICE_TOOLKIT_KEY_TAB;
  if (value == "enter" || value == "return") return LATTICE_TOOLKIT_KEY_ENTER;
  if (value == "space") return LATTICE_TOOLKIT_KEY_SPACE;
  if (value == "plus") return '+';
  if (value == "backspace") return LATTICE_TOOLKIT_KEY_BACKSPACE;
  if (value == "delete" || value == "del") return LATTICE_TOOLKIT_KEY_DELETE;
  if (value == "left") return LATTICE_TOOLKIT_KEY_LEFT;
  if (value == "right") return LATTICE_TOOLKIT_KEY_RIGHT;
  if (value == "up") return LATTICE_TOOLKIT_KEY_UP;
  if (value == "down") return LATTICE_TOOLKIT_KEY_DOWN;
  if (value == "home") return LATTICE_TOOLKIT_KEY_HOME;
  if (value == "end") return LATTICE_TOOLKIT_KEY_END;
  if (value == "pageup" || value == "page-up") return LATTICE_TOOLKIT_KEY_PAGE_UP;
  if (value == "pagedown" || value == "page-down") return LATTICE_TOOLKIT_KEY_PAGE_DOWN;
  if (value.size() >= 2 && value[0] == 'f') {
    unsigned number = 0;
    for (size_t i = 1; i < value.size(); ++i) {
      if (value[i] < '0' || value[i] > '9') return 0;
      number = number * 10 + static_cast<unsigned>(value[i] - '0');
    }
    if (number >= 1 && number <= 12) return LATTICE_TOOLKIT_KEY_F1 + number - 1;
  }
  return 0;
}

std::string key_name(uint32_t key, uint32_t modifiers) {
  if (key >= LATTICE_TOOLKIT_KEY_ESCAPE && key <= LATTICE_TOOLKIT_KEY_PAGE_DOWN) {
    switch (key) {
      case LATTICE_TOOLKIT_KEY_ESCAPE: return "Escape";
      case LATTICE_TOOLKIT_KEY_TAB: return "Tab";
      case LATTICE_TOOLKIT_KEY_ENTER: return "Enter";
      case LATTICE_TOOLKIT_KEY_SPACE: return "Space";
      case LATTICE_TOOLKIT_KEY_BACKSPACE: return "Backspace";
      case LATTICE_TOOLKIT_KEY_DELETE: return "Delete";
      case LATTICE_TOOLKIT_KEY_LEFT: return "Left";
      case LATTICE_TOOLKIT_KEY_RIGHT: return "Right";
      case LATTICE_TOOLKIT_KEY_UP: return "Up";
      case LATTICE_TOOLKIT_KEY_DOWN: return "Down";
      case LATTICE_TOOLKIT_KEY_HOME: return "Home";
      case LATTICE_TOOLKIT_KEY_END: return "End";
      case LATTICE_TOOLKIT_KEY_PAGE_UP: return "PageUp";
      case LATTICE_TOOLKIT_KEY_PAGE_DOWN: return "PageDown";
    }
  }
  if (key >= LATTICE_TOOLKIT_KEY_F1 && key <= LATTICE_TOOLKIT_KEY_F12)
    return "F" + std::to_string(key - LATTICE_TOOLKIT_KEY_F1 + 1);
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
    uint32_t bit = mod == "ctrl" || mod == "control" ? LATTICE_TOOLKIT_SHORTCUT_CONTROL
        : mod == "alt" ? LATTICE_TOOLKIT_SHORTCUT_ALT
        : mod == "shift" ? LATTICE_TOOLKIT_SHORTCUT_SHIFT
        : mod == "super" || mod == "meta" ? LATTICE_TOOLKIT_SHORTCUT_SUPER : 0;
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

namespace lattice::toolkit {

uint32_t ui_key_from_wayland(const lattice_wayland_event_v1 &event) {
  const auto sym = static_cast<xkb_keysym_t>(event.keysym);
  switch (event.code) {
    case KEY_ESC: return LATTICE_UI_KEY_ESCAPE;
    case KEY_TAB: return LATTICE_UI_KEY_TAB;
    case KEY_ENTER: case KEY_KPENTER: return LATTICE_UI_KEY_ENTER;
    case KEY_SPACE: return LATTICE_UI_KEY_SPACE;
    case KEY_BACKSPACE: return LATTICE_UI_KEY_BACKSPACE;
    case KEY_DELETE: return LATTICE_UI_KEY_DELETE;
    case KEY_LEFT: return LATTICE_UI_KEY_LEFT;
    case KEY_RIGHT: return LATTICE_UI_KEY_RIGHT;
    case KEY_HOME: return LATTICE_UI_KEY_HOME;
    case KEY_END: return LATTICE_UI_KEY_END;
    case KEY_PAGEUP: return LATTICE_UI_KEY_PAGE_UP;
    case KEY_PAGEDOWN: return LATTICE_UI_KEY_PAGE_DOWN;
    case KEY_UP: return LATTICE_UI_KEY_UP;
    case KEY_DOWN: return LATTICE_UI_KEY_DOWN;
    default: break;
  }
  const uint32_t printable = lowercase_codepoint(sym);
  if ((event.modifiers & LATTICE_WAYLAND_MODIFIER_CONTROL) != 0 &&
      (event.modifiers & (LATTICE_WAYLAND_MODIFIER_ALT |
                          LATTICE_WAYLAND_MODIFIER_SUPER)) == 0) {
    if (printable == 'a') return LATTICE_UI_KEY_SELECT_ALL;
    if (printable == 'v') return LATTICE_UI_KEY_PASTE;
  }
  if (valid_scalar(printable)) return LATTICE_UI_KEY_CHARACTER_BASE_V1 + printable;
  return keysym_named_key(sym);
}

uint32_t shortcut_key_from_wayland(const lattice_wayland_event_v1 &event) {
  if (const auto named = keysym_named_key(static_cast<xkb_keysym_t>(event.keysym));
      named != 0) return named;
  return lowercase_codepoint(static_cast<xkb_keysym_t>(event.keysym));
}

uint32_t shortcut_modifiers_from_wayland(uint32_t modifiers) {
  uint32_t result = 0;
  if (modifiers & LATTICE_WAYLAND_MODIFIER_SHIFT) result |= LATTICE_TOOLKIT_SHORTCUT_SHIFT;
  if (modifiers & LATTICE_WAYLAND_MODIFIER_CONTROL) result |= LATTICE_TOOLKIT_SHORTCUT_CONTROL;
  if (modifiers & LATTICE_WAYLAND_MODIFIER_ALT) result |= LATTICE_TOOLKIT_SHORTCUT_ALT;
  if (modifiers & LATTICE_WAYLAND_MODIFIER_SUPER) result |= LATTICE_TOOLKIT_SHORTCUT_SUPER;
  return result;
}

}  // namespace lattice::toolkit


namespace lattice::toolkit {
bool valid_shortcut_key(uint32_t key) {
  if (!valid_key(key)) return false;
  return !valid_scalar(key) ||
      lowercase_codepoint(keysym_from_codepoint(key)) == key;
}
}  // namespace lattice::toolkit

extern "C" lattice_toolkit_result_v1 lattice_toolkit_shortcut_parse_v1(
    const char *chord, uint32_t *key, uint32_t *modifiers) {
  return parse_chord(chord, key, modifiers) ? LATTICE_TOOLKIT_RESULT_OK
      : LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" lattice_toolkit_result_v1 lattice_toolkit_shortcut_format_v1(
    uint32_t key, uint32_t modifiers, char *buffer, size_t buffer_size,
    size_t *written) {
  if (!lattice::toolkit::valid_shortcut_key(key) ||
      (modifiers & ~kModifierMask) != 0 || written == nullptr ||
      (valid_scalar(key) && modifiers == 0))
    return LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::string output;
    if (modifiers & LATTICE_TOOLKIT_SHORTCUT_CONTROL) output += "Ctrl+";
    if (modifiers & LATTICE_TOOLKIT_SHORTCUT_ALT) output += "Alt+";
    if (modifiers & LATTICE_TOOLKIT_SHORTCUT_SHIFT) output += "Shift+";
    if (modifiers & LATTICE_TOOLKIT_SHORTCUT_SUPER) output += "Super+";
    output += key_name(key, modifiers);
    *written = output.size();
    if (buffer == nullptr || buffer_size <= output.size())
      return LATTICE_TOOLKIT_RESULT_BUFFER_TOO_SMALL;
    std::memcpy(buffer, output.c_str(), output.size() + 1);
    return LATTICE_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) { return LATTICE_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return LATTICE_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

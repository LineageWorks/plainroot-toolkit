#include "internal.hpp"

#include <array>
#include <cstring>
#include <iostream>
#include <new>
#include <thread>

/* The test uses placement-created internal fixtures and intentionally leaves
 * them alive until process exit; the production destructor is hidden. */
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace plainroot::toolkit {
bool on_owner_thread(const plainroot_toolkit_application* application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}
}  // namespace plainroot::toolkit

namespace {

bool require(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

void action(void* user_data, plainroot_toolkit_application*,
            plainroot_toolkit_window*, const char*) {
  ++*static_cast<int*>(user_data);
}

plainroot_toolkit_shortcut_v1 binding(const char* id, uint32_t key,
                                    uint32_t modifiers) {
  plainroot_toolkit_shortcut_v1 result{};
  result.struct_size = sizeof(result);
  result.action_id = id;
  result.key = key;
  result.modifiers = modifiers;
  result.callback = action;
  return result;
}

}  // namespace

int main() {
  uint32_t key = 0;
  uint32_t modifiers = 0;
  if (!require(plainroot_toolkit_shortcut_parse_v1(
                   "Ctrl+Shift+H", &key, &modifiers) ==
                   PLAINROOT_TOOLKIT_RESULT_OK && key == 'h' &&
                   modifiers == (PLAINROOT_TOOLKIT_SHORTCUT_CONTROL |
                                 PLAINROOT_TOOLKIT_SHORTCUT_SHIFT),
               "parses a modified printable chord")) return 1;

  std::array<char, 32> formatted{};
  size_t written = 0;
  if (!require(plainroot_toolkit_shortcut_format_v1(
                   key, modifiers, formatted.data(), formatted.size(),
                   &written) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   std::strcmp(formatted.data(), "Ctrl+Shift+H") == 0 &&
                   written == std::strlen("Ctrl+Shift+H"),
               "formats a chord and reports its byte count") ||
      !require(plainroot_toolkit_shortcut_format_v1(
                   key, modifiers, nullptr, 0, &written) ==
                   PLAINROOT_TOOLKIT_RESULT_BUFFER_TOO_SMALL &&
                   written == std::strlen("Ctrl+Shift+H"),
               "reports required size for a short output buffer") ||
      !require(plainroot_toolkit_shortcut_parse_v1(
                   "Ctrl+NotAKey", &key, &modifiers) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects malformed chord strings")) return 1;

  alignas(plainroot_toolkit_application)
      std::byte application_storage[sizeof(plainroot_toolkit_application)];
  auto* application = ::new (application_storage) plainroot_toolkit_application;
  application->owner_thread = std::this_thread::get_id();

  auto help = binding("help", 'h', PLAINROOT_TOOLKIT_SHORTCUT_CONTROL);
  int application_calls = 0;
  help.user_data = &application_calls;
  if (!require(plainroot_toolkit_application_set_shortcuts_v1(
                   application, &help, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   application->shortcuts.size() == 1 &&
                   application->shortcuts[0].action_id == "help",
               "registers and copies application bindings")) return 1;

  auto colliding = binding("also-help", 'h',
                           PLAINROOT_TOOLKIT_SHORTCUT_CONTROL);
  colliding.user_data = &application_calls;
  std::array<plainroot_toolkit_shortcut_v1, 2> conflict{help, colliding};
  if (!require(plainroot_toolkit_application_set_shortcuts_v1(
                   application, conflict.data(), conflict.size()) ==
                   PLAINROOT_TOOLKIT_RESULT_SHORTCUT_CONFLICT &&
                   application->shortcuts.size() == 1 &&
                   application->shortcuts[0].action_id == "help",
               "rejects conflicts without replacing the existing set")) return 1;

  auto unmodified = binding("plain", 'x', 0);
  unmodified.user_data = &application_calls;
  if (!require(plainroot_toolkit_application_set_shortcuts_v1(
                   application, &unmodified, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   application->shortcuts[0].action_id == "help",
               "rejects unmodified printable shortcuts atomically")) return 1;

  alignas(plainroot_toolkit_window)
      std::byte window_storage[sizeof(plainroot_toolkit_window)];
  auto* window = ::new (window_storage) plainroot_toolkit_window;
  window->application = application;
  auto close = binding("close", PLAINROOT_TOOLKIT_KEY_ESCAPE, 0);
  int window_calls = 0;
  close.user_data = &window_calls;
  auto modal_close = binding("modal-close", PLAINROOT_TOOLKIT_KEY_ESCAPE, 0);
  int modal_calls = 0;
  modal_close.user_data = &modal_calls;
  if (!require(plainroot_toolkit_window_set_shortcuts_v1(window, &close, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_OK && window->shortcuts.size() == 1,
               "registers a window-scope binding") ||
      !require(plainroot_toolkit_window_set_modal_shortcuts_v1(
                   window, &modal_close, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   window->modal_shortcuts.size() == 1,
               "allows a modal binding to reuse a window chord") ||
      !require(plainroot::toolkit::invoke_shortcut(
                   application, window, PLAINROOT_TOOLKIT_KEY_ESCAPE, 0, false) &&
                   window_calls == 1 && modal_calls == 0,
               "dispatches to the window scope when no modal is active") ||
      !require(plainroot_toolkit_window_remove_shortcut_v1(window, "close") ==
                   PLAINROOT_TOOLKIT_RESULT_OK && window->shortcuts.empty() &&
                   window->modal_shortcuts.size() == 1,
               "removes a binding from only the requested scope") ||
      !require(plainroot::toolkit::invoke_shortcut(
                   application, window, 'h',
                   PLAINROOT_TOOLKIT_SHORTCUT_CONTROL, false) &&
                   application_calls == 1 && modal_calls == 0,
               "falls back to the application scope when the window has no match"))
    return 1;

  if (!require(plainroot_toolkit_application_remove_shortcut_v1(
                   application, "help") == PLAINROOT_TOOLKIT_RESULT_OK &&
                   application->shortcuts.empty(),
               "removes an application binding by action ID")) return 1;

  auto application_close = binding("application-close", PLAINROOT_TOOLKIT_KEY_ESCAPE, 0);
  application_close.user_data = &application_calls;
  application_close.flags = PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT;
  if (!require(plainroot_toolkit_application_set_shortcuts_v1(
                   application, &application_close, 1) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot_toolkit_window_set_shortcuts_v1(window, &close, 1) ==
                       PLAINROOT_TOOLKIT_RESULT_OK,
               "registers overlapping repeatable application and nonrepeatable window chords") ||
      !require(plainroot::toolkit::invoke_shortcut(
                   application, window, PLAINROOT_TOOLKIT_KEY_ESCAPE, 0, true) &&
                   window_calls == 1 && application_calls == 1,
               "a held window shortcut consumes the repeat without invoking the application action"))
    return 1;

  close.flags = PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT;
  if (!require(plainroot_toolkit_window_set_shortcuts_v1(window, &close, 1) ==
                   PLAINROOT_TOOLKIT_RESULT_OK &&
                   plainroot::toolkit::invoke_shortcut(
                       application, window, PLAINROOT_TOOLKIT_KEY_ESCAPE, 0, true) &&
                   window_calls == 2 && application_calls == 1,
               "repeats the winning window action when enabled")) return 1;

  plainroot_toolkit_window parent;
  window->modal_parent_window = &parent;
  if (!require(plainroot::toolkit::invoke_shortcut(
                   application, window, PLAINROOT_TOOLKIT_KEY_ESCAPE, 0, false) &&
                   modal_calls == 1 && window_calls == 2 && application_calls == 1,
               "the active modal chord shadows the window and application chords") ||
      !require(plainroot::toolkit::invoke_shortcut(
                   application, window, PLAINROOT_TOOLKIT_KEY_ESCAPE, 0, true) &&
                   modal_calls == 1 && window_calls == 2 && application_calls == 1,
               "a held modal shortcut consumes the repeat without reaching broader scopes"))
    return 1;
  return 0;
}

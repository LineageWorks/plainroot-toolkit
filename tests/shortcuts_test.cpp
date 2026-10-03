#include "internal.hpp"

#include <array>
#include <cstring>
#include <iostream>
#include <new>
#include <thread>

/* The test uses placement-created internal fixtures and intentionally leaves
 * them alive until process exit; the production destructor is hidden. */
lattice_toolkit_window::~lattice_toolkit_window() = default;

namespace lattice::toolkit {
bool on_owner_thread(const lattice_toolkit_application* application) {
  return application != nullptr &&
         application->owner_thread == std::this_thread::get_id();
}
}  // namespace lattice::toolkit

namespace {

bool require(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

void action(void* user_data, lattice_toolkit_application*,
            lattice_toolkit_window*, const char*) {
  ++*static_cast<int*>(user_data);
}

lattice_toolkit_shortcut_v1 binding(const char* id, uint32_t key,
                                    uint32_t modifiers) {
  lattice_toolkit_shortcut_v1 result{};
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
  if (!require(lattice_toolkit_shortcut_parse_v1(
                   "Ctrl+Shift+H", &key, &modifiers) ==
                   LATTICE_TOOLKIT_RESULT_OK && key == 'h' &&
                   modifiers == (LATTICE_TOOLKIT_SHORTCUT_CONTROL |
                                 LATTICE_TOOLKIT_SHORTCUT_SHIFT),
               "parses a modified printable chord")) return 1;

  std::array<char, 32> formatted{};
  size_t written = 0;
  if (!require(lattice_toolkit_shortcut_format_v1(
                   key, modifiers, formatted.data(), formatted.size(),
                   &written) == LATTICE_TOOLKIT_RESULT_OK &&
                   std::strcmp(formatted.data(), "Ctrl+Shift+H") == 0 &&
                   written == std::strlen("Ctrl+Shift+H"),
               "formats a chord and reports its byte count") ||
      !require(lattice_toolkit_shortcut_format_v1(
                   key, modifiers, nullptr, 0, &written) ==
                   LATTICE_TOOLKIT_RESULT_BUFFER_TOO_SMALL &&
                   written == std::strlen("Ctrl+Shift+H"),
               "reports required size for a short output buffer") ||
      !require(lattice_toolkit_shortcut_parse_v1(
                   "Ctrl+NotAKey", &key, &modifiers) ==
                   LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT,
               "rejects malformed chord strings")) return 1;

  alignas(lattice_toolkit_application)
      std::byte application_storage[sizeof(lattice_toolkit_application)];
  auto* application = ::new (application_storage) lattice_toolkit_application;
  application->owner_thread = std::this_thread::get_id();

  auto help = binding("help", 'h', LATTICE_TOOLKIT_SHORTCUT_CONTROL);
  int application_calls = 0;
  help.user_data = &application_calls;
  if (!require(lattice_toolkit_application_set_shortcuts_v1(
                   application, &help, 1) == LATTICE_TOOLKIT_RESULT_OK &&
                   application->shortcuts.size() == 1 &&
                   application->shortcuts[0].action_id == "help",
               "registers and copies application bindings")) return 1;

  auto colliding = binding("also-help", 'h',
                           LATTICE_TOOLKIT_SHORTCUT_CONTROL);
  colliding.user_data = &application_calls;
  std::array<lattice_toolkit_shortcut_v1, 2> conflict{help, colliding};
  if (!require(lattice_toolkit_application_set_shortcuts_v1(
                   application, conflict.data(), conflict.size()) ==
                   LATTICE_TOOLKIT_RESULT_SHORTCUT_CONFLICT &&
                   application->shortcuts.size() == 1 &&
                   application->shortcuts[0].action_id == "help",
               "rejects conflicts without replacing the existing set")) return 1;

  auto unmodified = binding("plain", 'x', 0);
  unmodified.user_data = &application_calls;
  if (!require(lattice_toolkit_application_set_shortcuts_v1(
                   application, &unmodified, 1) ==
                   LATTICE_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   application->shortcuts[0].action_id == "help",
               "rejects unmodified printable shortcuts atomically")) return 1;

  alignas(lattice_toolkit_window)
      std::byte window_storage[sizeof(lattice_toolkit_window)];
  auto* window = ::new (window_storage) lattice_toolkit_window;
  window->application = application;
  auto close = binding("close", LATTICE_TOOLKIT_KEY_ESCAPE, 0);
  int window_calls = 0;
  close.user_data = &window_calls;
  auto modal_close = binding("modal-close", LATTICE_TOOLKIT_KEY_ESCAPE, 0);
  int modal_calls = 0;
  modal_close.user_data = &modal_calls;
  if (!require(lattice_toolkit_window_set_shortcuts_v1(window, &close, 1) ==
                   LATTICE_TOOLKIT_RESULT_OK && window->shortcuts.size() == 1,
               "registers a window-scope binding") ||
      !require(lattice_toolkit_window_set_modal_shortcuts_v1(
                   window, &modal_close, 1) == LATTICE_TOOLKIT_RESULT_OK &&
                   window->modal_shortcuts.size() == 1,
               "allows a modal binding to reuse a window chord") ||
      !require(lattice::toolkit::invoke_shortcut(
                   application, window, LATTICE_TOOLKIT_KEY_ESCAPE, 0, false) &&
                   window_calls == 1 && modal_calls == 0,
               "dispatches to the window scope when no modal is active") ||
      !require(lattice_toolkit_window_remove_shortcut_v1(window, "close") ==
                   LATTICE_TOOLKIT_RESULT_OK && window->shortcuts.empty() &&
                   window->modal_shortcuts.size() == 1,
               "removes a binding from only the requested scope") ||
      !require(lattice::toolkit::invoke_shortcut(
                   application, window, 'h',
                   LATTICE_TOOLKIT_SHORTCUT_CONTROL, false) &&
                   application_calls == 1 && modal_calls == 0,
               "falls back to the application scope when the window has no match"))
    return 1;

  if (!require(lattice_toolkit_application_remove_shortcut_v1(
                   application, "help") == LATTICE_TOOLKIT_RESULT_OK &&
                   application->shortcuts.empty(),
               "removes an application binding by action ID")) return 1;
  return 0;
}

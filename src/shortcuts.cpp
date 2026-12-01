#include "internal.hpp"

#include <algorithm>
#include <cstring>

namespace {
constexpr uint32_t kModifierMask = PLAINROOT_TOOLKIT_SHORTCUT_SHIFT |
    PLAINROOT_TOOLKIT_SHORTCUT_CONTROL | PLAINROOT_TOOLKIT_SHORTCUT_ALT |
    PLAINROOT_TOOLKIT_SHORTCUT_SUPER;
constexpr uint32_t kFlagMask = PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT |
    PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE;
constexpr size_t kMaxShortcuts = 128;

plainroot_toolkit_result_v1 build_shortcuts(
    const plainroot_toolkit_shortcut_v1 *source, size_t count,
    std::vector<plainroot_toolkit_shortcut_entry> *result) {
  if ((count != 0 && source == nullptr) || count > kMaxShortcuts)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  std::vector<plainroot_toolkit_shortcut_entry> candidate;
  candidate.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const auto &item = source[i];
    const bool printable_key = item.key <= 0x10ffff;
    const bool capture_printable =
        (item.flags & PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE) != 0;
    if (item.struct_size < sizeof(item) || item.action_id == nullptr ||
        item.action_id[0] == '\0' || std::strlen(item.action_id) > 127 ||
        item.callback == nullptr || !plainroot::toolkit::valid_shortcut_key(item.key) ||
        (item.modifiers & ~kModifierMask) != 0 ||
        (item.flags & ~kFlagMask) != 0 ||
        (printable_key && item.modifiers == 0 && !capture_printable) ||
        (capture_printable &&
         (!printable_key ||
          (item.modifiers & (PLAINROOT_TOOLKIT_SHORTCUT_CONTROL |
                             PLAINROOT_TOOLKIT_SHORTCUT_ALT |
                             PLAINROOT_TOOLKIT_SHORTCUT_SUPER)) != 0)))
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    if (item.description != nullptr && std::strlen(item.description) > 512)
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    for (const auto &existing : candidate) {
      if (existing.action_id == item.action_id ||
          (existing.key == item.key && existing.modifiers == item.modifiers))
        return PLAINROOT_TOOLKIT_RESULT_SHORTCUT_CONFLICT;
    }
    candidate.push_back({item.action_id,
        item.description == nullptr ? "" : item.description,
        item.key, item.modifiers, item.flags, item.callback, item.user_data});
  }
  *result = std::move(candidate);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

template <typename Entries>
bool remove_action(Entries *entries, const char *action_id) {
  if (entries == nullptr || action_id == nullptr || action_id[0] == '\0') return false;
  const auto found = std::find_if(entries->begin(), entries->end(),
      [action_id](const auto &entry) { return entry.action_id == action_id; });
  if (found == entries->end()) return false;
  entries->erase(found);
  return true;
}

const plainroot_toolkit_shortcut_entry *find_chord(
    const std::vector<plainroot_toolkit_shortcut_entry> &entries,
    uint32_t key, uint32_t modifiers, bool repeated,
    uint32_t required_flags) {
  const auto found = std::find_if(entries.begin(), entries.end(),
      [=](const auto &entry) {
        return entry.key == key && entry.modifiers == modifiers &&
               (entry.flags & required_flags) == required_flags &&
               (!repeated || (entry.flags & PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT));
      });
  return found == entries.end() ? nullptr : &*found;
}

}  // namespace

namespace plainroot::toolkit {
bool invoke_shortcut(plainroot_toolkit_application *application,
                     plainroot_toolkit_window *window, uint32_t key,
                     uint32_t modifiers, bool repeated,
                     uint32_t required_flags) {
  if (application == nullptr || window == nullptr) return false;
  const bool repeated_for_match = repeated && required_flags == 0;
  uint8_t modal = 0;
  if (window->modal_parent_window ||
      (plainroot_ui_context_has_modal_v1(window->ui_context, &modal) ==
          PLAINROOT_UI_RESULT_OK && modal != 0)) {
    if (const auto *entry = find_chord(window->modal_shortcuts, key,
                                       modifiers, repeated_for_match,
                                       required_flags)) {
      if (repeated && !(entry->flags & PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT))
        return true;
      const auto action = *entry;
      try { action.callback(action.user_data, application, window, action.action_id.c_str()); }
      catch (...) {}
      return true;
    }
  }
  if (const auto *entry = find_chord(window->shortcuts, key, modifiers,
                                     repeated_for_match, required_flags)) {
    if (repeated && !(entry->flags & PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT))
      return true;
    const auto action = *entry;
    try { action.callback(action.user_data, application, window, action.action_id.c_str()); }
    catch (...) {}
    return true;
  }
  if (const auto *entry = find_chord(application->shortcuts, key,
                                     modifiers, repeated_for_match,
                                     required_flags)) {
    if (repeated && !(entry->flags & PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT))
      return true;
    const auto action = *entry;
    try { action.callback(action.user_data, application, window, action.action_id.c_str()); }
    catch (...) {}
    return true;
  }
  return false;
}

}  // namespace plainroot::toolkit

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_shortcuts_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_shortcut_v1 *shortcuts, size_t count) {
  if (!plainroot::toolkit::on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::vector<plainroot_toolkit_shortcut_entry> candidate;
    const auto result = build_shortcuts(shortcuts, count, &candidate);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    application->shortcuts.swap(candidate);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_remove_shortcut_v1(
    plainroot_toolkit_application *application, const char *action_id) {
  if (!plainroot::toolkit::on_owner_thread(application) || action_id == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return remove_action(&application->shortcuts, action_id)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_set_shortcuts_v1(
    plainroot_toolkit_window *window, const plainroot_toolkit_shortcut_v1 *shortcuts,
    size_t count) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::vector<plainroot_toolkit_shortcut_entry> candidate;
    const auto result = build_shortcuts(shortcuts, count, &candidate);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    window->shortcuts.swap(candidate);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_set_modal_shortcuts_v1(
    plainroot_toolkit_window *window, const plainroot_toolkit_shortcut_v1 *shortcuts,
    size_t count) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  try {
    std::vector<plainroot_toolkit_shortcut_entry> candidate;
    const auto result = build_shortcuts(shortcuts, count, &candidate);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return result;
    window->modal_shortcuts.swap(candidate);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) { return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY; }
  catch (...) { return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR; }
}

extern "C" plainroot_toolkit_result_v1 plainroot_toolkit_window_remove_shortcut_v1(
    plainroot_toolkit_window *window, const char *action_id) {
  if (window == nullptr || window->application == nullptr || action_id == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return remove_action(&window->shortcuts, action_id)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_remove_modal_shortcut_v1(
    plainroot_toolkit_window *window, const char *action_id) {
  if (window == nullptr || window->application == nullptr || action_id == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  return remove_action(&window->modal_shortcuts, action_id)
      ? PLAINROOT_TOOLKIT_RESULT_OK : PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
}

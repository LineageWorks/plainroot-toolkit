/**
 * @file
 * @brief Loading and applying optional application shortcut overrides from Lua.
 */

#ifndef PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_H
#define PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_H

#include <plainroot/toolkit/toolkit.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum plainroot_toolkit_shortcut_config_result_v1 {
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK = 0,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_ARGUMENT,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_STAT_FAILED,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_NOT_REGULAR,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_LOAD_FAILED,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_SCHEMA_FAILED,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_CHORD,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_CONFLICT,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_APPLY_FAILED,
  PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INTERNAL_ERROR,
} plainroot_toolkit_shortcut_config_result_v1;

typedef struct plainroot_toolkit_shortcut_config_default_v1 {
  uint32_t struct_size;
  const char *config_key;
  const char *chord;
} plainroot_toolkit_shortcut_config_default_v1;

typedef struct plainroot_toolkit_shortcut_config_binding_v1 {
  uint32_t struct_size;
  const char *chord;
  uint32_t key;
  uint32_t modifiers;
} plainroot_toolkit_shortcut_config_binding_v1;

/** The validated bindings are in the same order as the defaults. The array
 * and chord strings are borrowed until the callback returns. Return nonzero
 * after replacing the live bindings and committing consumer-owned state.
 * On failure, leave that state intact. loaded_file is zero for defaults. */
typedef int (*plainroot_toolkit_shortcut_config_apply_fn_v1)(
    void *user_data, const plainroot_toolkit_shortcut_config_binding_v1 *bindings,
    size_t count, uint32_t loaded_file);

/** Load an optional flat Lua file and validate all chords before applying once.
 * Supply one to 128 unique keys with default chords of one to 64 bytes.
 * Empty and missing paths use defaults. The callback does not run for a
 * rejected candidate. Diagnostic text is optional and always NUL-terminated
 * when its buffer is supplied and nonempty. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_shortcut_config_result_v1
plainroot_toolkit_shortcut_config_reload_v1(
    const char *path, const plainroot_toolkit_shortcut_config_default_v1 *defaults,
    size_t count, plainroot_toolkit_shortcut_config_apply_fn_v1 apply,
    void *user_data, char *diagnostic, size_t diagnostic_size);

/** Resolve `$XDG_CONFIG_HOME/plainroot/<app_directory>/shortcuts.lua` with the
 * standard $HOME/.config fallback. app_directory is one path component.
 * Return the required byte count including NUL, or zero without a usable
 * path. A caller may query the size with a null buffer. A supplied,
 * nonempty buffer receives an empty string when its capacity is insufficient. */
PLAINROOT_TOOLKIT_API size_t plainroot_toolkit_shortcut_config_default_path_v1(
    const char *app_directory, char *buffer, size_t size);

#ifdef __cplusplus
}
#endif
#endif

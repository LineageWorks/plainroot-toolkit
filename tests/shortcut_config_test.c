#define _POSIX_C_SOURCE 200809L

#include <plainroot/toolkit/shortcut_config.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct apply_state {
  unsigned calls;
  const char *expected_help;
  uint32_t expected_key;
  uint32_t loaded;
  int accept;
};

static int apply(void *data,
                 const plainroot_toolkit_shortcut_config_binding_v1 *bindings,
                 size_t count, uint32_t loaded) {
  struct apply_state *state = data;
  ++state->calls;
  return state->accept && loaded == state->loaded && count == 2 &&
         bindings[0].struct_size == sizeof(bindings[0]) &&
         bindings[0].key == state->expected_key && bindings[0].modifiers == 0 &&
         strcmp(bindings[0].chord, state->expected_help) == 0 &&
         strcmp(bindings[1].chord, "Ctrl+Q") == 0;
}

static int check_reload(const char *path, struct apply_state *state,
                        plainroot_toolkit_shortcut_config_result_v1 expected,
                        unsigned expected_calls, const char *diagnostic_part) {
  const plainroot_toolkit_shortcut_config_default_v1 defaults[] = {
      {sizeof(defaults[0]), "help", "F1"},
      {sizeof(defaults[0]), "quit", "Ctrl+Q"},
  };
  char diagnostic[128];
  state->calls = 0;
  const plainroot_toolkit_shortcut_config_result_v1 result =
      plainroot_toolkit_shortcut_config_reload_v1(
      path, defaults, 2, apply, state, diagnostic, sizeof(diagnostic));
  if (result == expected && state->calls == expected_calls &&
      strstr(diagnostic, diagnostic_part))
    return 1;
  fprintf(stderr, "Expected %d and %u calls, got %d and %u (%s)\n",
          expected, expected_calls, result, state->calls, diagnostic);
  return 0;
}

static int write_config(const char *path, const char *lua) {
  FILE *file = fopen(path, "w");
  if (!file) return 0;
  const int written = fputs(lua, file);
  return fclose(file) == 0 && written >= 0;
}

int main(void) {
  char directory[] = "/tmp/plainroot-toolkit-shortcuts-XXXXXX";
  if (!mkdtemp(directory)) return 1;

  char path[sizeof(directory) + sizeof("/shortcuts.lua")];
  snprintf(path, sizeof(path), "%s/shortcuts.lua", directory);
  struct apply_state defaults = {0, "F1", PLAINROOT_TOOLKIT_KEY_F1, 0, 1};
  struct apply_state overridden = {0, "F2", PLAINROOT_TOOLKIT_KEY_F1 + 1, 1, 1};
  int ok =
      check_reload(path, &defaults, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK, 1, "") &&
      check_reload(directory, &defaults, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_NOT_REGULAR, 0, "") &&
      write_config(path, "return { help = 'F2' }") &&
      check_reload(path, &overridden, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_OK, 1, "");
  overridden.accept = 0;
  ok = ok &&
      check_reload(path, &overridden, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_APPLY_FAILED, 1, "") &&
      write_config(path, "return { other = 'F2' }") &&
      check_reload(path, &defaults, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_SCHEMA_FAILED, 0, "other") &&
      write_config(path, "return { help = 'control+q' }") &&
      check_reload(path, &defaults, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_CONFLICT, 0, "Ctrl+Q") &&
      write_config(path, "return { help = 'F2\\000ignored' }") &&
      check_reload(path, &defaults, PLAINROOT_TOOLKIT_SHORTCUT_CONFIG_INVALID_CHORD, 0, "F2");
  unlink(path);
  rmdir(directory);

  char resolved[128];
  if (setenv("XDG_CONFIG_HOME", "relative", 1) || setenv("HOME", "/home/test", 1))
    return 1;
  const char expected[] = "/home/test/.config/plainroot/showcase/shortcuts.lua";
  const size_t size = plainroot_toolkit_shortcut_config_default_path_v1(
      "showcase", resolved, sizeof(resolved));
  const size_t queried = plainroot_toolkit_shortcut_config_default_path_v1(
      "showcase", NULL, 0);
  if (size != sizeof(expected) || queried != size || strcmp(resolved, expected))
    return 1;

  return ok ? 0 : 1;
}

# Declarative Lua view example

`settings.ui.lua` is a data-only UI document for the optional
`plainroot-toolkit-lua` adapter. It demonstrates a padded, responsive column,
typography, stylesheet classes, localized message descriptors, named host
actions, and a string binding shared by a text field and a label.

The host creates a view beneath an existing container in its UI context:

```c
plainroot_toolkit_lua_view_options_v1 options = {0};
options.struct_size = sizeof(options);
options.translate = translate_message;
options.action = dispatch_app_action;
options.user_data = app_state;

plainroot_toolkit_lua_view *view = NULL;
char error[512] = {0};
plainroot_toolkit_lua_result_v1 result = plainroot_toolkit_lua_view_create_v1(
    context, content_container, "settings.ui.lua", &options, &view,
    error, sizeof(error));
```

The translation callback receives the source message and context. The action
callback receives IDs such as `settings.save`; application behavior remains
owned by the native host. Keep `view` alive while its widgets can receive input.
After the event loop stops, destroy the view before clearing or destroying its
UI context.

Register an optional host notification for edits and update the binding from
native code like this:

```c
static void on_string_changed(void *data, const char *binding_id,
                              uint32_t binding_id_length,
                              const char *value, uint32_t value_length) {
  /* Copy the borrowed bytes into application-owned state. */
}

plainroot_toolkit_lua_view_set_string_changed_v1(
    view, on_string_changed, app_state, error, sizeof(error));
const char *current_value = NULL;
uint32_t current_value_length = 0;
plainroot_toolkit_lua_view_get_string_v1(
    view, "display_name", 12, &current_value, &current_value_length,
    error, sizeof(error));
plainroot_toolkit_lua_view_set_string_v1(
    view, "display_name", 12, "Plainroot user", 14,
    error, sizeof(error));
```

The text-changed callback runs synchronously on the UI thread. Binding and
value bytes are borrowed until it returns. Host updates refresh every bound
label and text field but do not call the text-changed callback again.

Switches use boolean bindings. User changes can notify the host, and native
code can read or update the value:

```c
static void on_boolean_changed(void *data, const char *binding_id,
                               uint32_t binding_id_length,
                               uint32_t checked) {
  /* Copy the value into application-owned state. */
}

plainroot_toolkit_lua_view_set_boolean_changed_v1(
    view, on_boolean_changed, app_state, error, sizeof(error));
uint32_t notifications_enabled = 0;
plainroot_toolkit_lua_view_get_boolean_v1(
    view, "notifications_enabled", 21, &notifications_enabled,
    error, sizeof(error));
plainroot_toolkit_lua_view_set_boolean_v1(
    view, "notifications_enabled", 21, 1, error, sizeof(error));
```

Host updates refresh all switches sharing the binding and do not invoke the
boolean-changed callback. Repeated switches must agree on their initial
`checked` value, and a binding ID cannot be used for both string and boolean
state.

The adapter supports `column`, `row`, `padding`, `label`, `paragraph`,
`text_field`, `switch`, and `button`. Use `paragraph` for body copy that should
wrap to the width assigned by its parent; short `label` text remains a single
line.
Labels and text fields can share a string `binding`; the text field's
`value` initializes it, and bound labels display it without requiring a
duplicate `text` value. A label-only binding can instead use `text` as its
initial value. The native view API can update
the binding, and text-field edits can notify the host. Buttons dispatch named
actions. Lua functions are not retained or executed.

The adapter delegates layout, focus, keyboard and pointer interaction, semantic
colors, text shaping, and theme behavior to `plainroot-ui`. A `classes`
property applies CSS classes from the host's existing stylesheet. Bindings
support UTF-8 strings and booleans; numeric state, reusable Lua components,
and development reload are later stages.

# Declarative Lua view example

`settings.ui.lua` is a data-only UI document for the optional
`plainroot-toolkit-lua` adapter. It demonstrates a padded view with
breakpoint-selected layouts, typography, stylesheet classes, localized
message descriptors, named host actions, reusable parameterized components,
and string, boolean, and numeric bindings.

The display-name editor uses `responsive_view`: phone widths use a stacked
layout, tablet widths use its default stacked layout, and expanded widths place
the editor beside its preview. All alternatives share the `display_name`
binding, so edits remain synchronized when the window changes size. Rules use
the current logical window content size, not a detected device type. Rules are
checked in source order and combine all supplied class or explicit range
conditions with AND. Size classes follow the breakpoints documented in the
toolkit Lua API header. A missing default leaves the view empty when no rule
matches.

The `action_button` component near the top of the file declares defaults and a
native button root. Its `{ param = "text" }` references are replaced from each
call's `parameters` object. The Save and Cancel actions use the same component
with different labels, action IDs, and styles. Components are expanded and
validated before widgets are created; they do not execute Lua functions.

The host creates a view beneath an existing container in its UI context:

```c
plainroot_toolkit_lua_view_options_v1 options = {0};
options.struct_size = sizeof(options);
options.translate = translate_message;
options.action = dispatch_app_action;
options.user_data = app_state;
/* Set both fields if this view uses any state_key properties. */
options.application = application;
options.state_store = app_state->state_store;

plainroot_toolkit_lua_view *view = NULL;
char error[512] = {0};
plainroot_toolkit_lua_result_v1 result = plainroot_toolkit_lua_view_create_v1(
    context, content_container, "settings.ui.lua", &options, &view,
    error, sizeof(error));
```

The translation callback receives the source message and context. Returning
`NULL` or an empty translation uses the source message. The action callback
receives IDs such as `settings.save`; application behavior remains owned by the
native host. External bindings require a state store created on the toolkit
application thread with their keys already set. Keep the application and store
alive until every view that references them has been destroyed. Keep `view`
alive while its widgets can receive input.
After the event loop stops, destroy the view before clearing or destroying its
UI context.

## Typed host actions

For app views that need parameters, register the allowed action IDs and their
argument schemas with the host. Lua documents can then provide only scalar
literals that match those schemas. This keeps commands and domain behavior in
the host and prevents a document from choosing arbitrary host operations:

```lua
{
  type = "button",
  text = "Remove example task",
  action = "tasks.remove",
  arguments = { task_id = 17 },
}
```

Set `action_event` and `action_definitions` on the view options instead of the
legacy `action` callback. Every button action must be registered, even when it
has no arguments. Argument names and types must match exactly. Supported value
types are UTF-8 text, boolean, signed 64-bit integer, unsigned 64-bit integer,
and finite 64-bit number. Document integer literals are limited by the config
reader to signed 64-bit range; an unsigned argument must therefore be a
nonnegative literal in that range. Lua action arguments are bounded scalar
values; they cannot contain tables, functions, or executable code. The adapter
copies the definitions and document arguments when creating the view. The
event and its argument text are borrowed only until the callback returns.

For example, a host can register `tasks.remove` with one unsigned `task_id`
argument and handle the event on the UI thread:

```c
static const char remove_id[] = "tasks.remove";
static const char task_id_name[] = "task_id";
static const plainroot_toolkit_lua_action_argument_definition_v1 remove_args[] = {
    {sizeof(plainroot_toolkit_lua_action_argument_definition_v1),
     task_id_name, sizeof(task_id_name) - 1,
     PLAINROOT_TOOLKIT_LUA_ACTION_VALUE_U64},
};
static const plainroot_toolkit_lua_action_definition_v1 action_definitions[] = {
    {sizeof(plainroot_toolkit_lua_action_definition_v1),
     remove_id, sizeof(remove_id) - 1, remove_args, 1},
};

options.action = NULL;
options.action_event = dispatch_typed_action;
options.action_definitions = action_definitions;
options.action_definition_count = 1;
```

Document arguments are validated before the replacement widget tree is
attached. A reload that adds an unregistered command or changes an argument's
shape fails while the existing view stays active. Repeat templates support
host-supplied collection data and typed dynamic task IDs. Unchanged keyed rows
keep their widgets and actions across refresh and reorder; changed rows rebuild
from the current template and model snapshot.

Development tooling can explicitly rebuild the view from its original file:

```c
plainroot_toolkit_lua_view_reload_v1(view, error, sizeof(error));
```

Call reload on the UI thread after the current UI callback has returned. A file
watcher running on a worker thread should post a task to the toolkit application
and perform the reload from that task. A successful reload keeps compatible
dirty local values, external state bindings, and registered change callbacks,
then replaces the widget tree. Clean local bindings use the new document's
initial values. Fetch the root again if the application cached its widget
pointer. A failed reload keeps the old tree and its subscriptions active. File
watching itself remains the host's
responsibility. The showcase watches its root Lua UI document by default when
the source file is available. Pass `--no-watch-lua` to disable it. It debounces
file changes, reloads on the application thread, prints the watched path at
startup, and reports rejected documents to stderr. Included Lua files are not
watched independently.

Hosts can reset a local binding to the initial value in the currently loaded
document with `plainroot_toolkit_lua_view_reset_binding_v1`. This lets a Cancel
action use updated Lua defaults after a source reload. External bindings return
`PLAINROOT_TOOLKIT_LUA_RESULT_EXTERNAL_STATE_BINDING`; reset those by writing
their state key instead.

## App-owned state bindings

Add `state_key` to a widget that already has a local `binding`:

```lua
{
  type = "switch",
  text = "Enable notifications",
  binding = "notifications_enabled",
  state_key = "preferences.notifications",
  checked = false,
}
```

`binding` connects controls and labels inside this Lua document. `state_key`
connects that binding to the application's typed `plainroot-state` store. Text
bindings use text keys, switches use boolean keys, and sliders or number
steppers use finite-double keys whose values fit the declared range and step.
The document's `value` or `checked` remains a fallback default for local-only
bindings; an external binding reads its initial value from the state store.

Native view setters and user edits write external values back to the store.
When a worker thread commits a state transaction, the toolkit posts
notification dispatch to the application thread and refreshes the bound
widgets there. Several views in one toolkit application can share a store; one
store cannot be attached to two application event loops at the same time. A
view subscribes and reads its initial snapshot atomically. External values
survive valid Lua view reloads because the state store remains owned by the
application.

## Form validation

Use `form_field` to pair a label and validation feedback with one local text
field. The field remains a draft. Validate it before the host commits the
value to `plainroot-state` or performs another submit action:

```lua
{
  type = "form_field",
  label = {
    message = "Email address",
    context = "Account form label",
  },
  description = {
    message = "Used for account notices",
    context = "Account form help",
  },
  binding = "account_email",
  rules = {
    {
      type = "required",
      message = {
        message = "Enter an email address",
        context = "Account form error",
      },
    },
    {
      type = "email",
      message = {
        message = "Enter a valid email address",
        context = "Account form error",
      },
    },
    {
      type = "length",
      minimum = 6,
      maximum = 254,
      message = {
        message = "Email address is too long",
        context = "Account form error",
      },
    },
    {
      type = "pattern",
      pattern = "[^ ]+@[^ ]+[.][^ ]+",
      message = {
        message = "Email address has an unsupported format",
        context = "Account form error",
      },
    },
  },
  children = {
    {
      type = "text_field",
      binding = "account_email",
      value = "",
      placeholder = {
        message = "name@example.org",
        context = "Account form hint",
      },
      accessible_name = {
        message = "Email address",
        context = "Account form input",
      },
    },
  },
}
```

The supported rule types are `required`, `nonblank`, `email`, `length`,
`max_bytes`, and `pattern`. `length` counts Unicode scalar values. `pattern`
uses RE2 full-match semantics with a bounded pattern size. Each rule requires a
nonempty localized `message`; malformed rules reject the whole document before
it can replace the live view. The restricted Lua loader treats these rules as
data and never executes document functions.

Call validation from the native host's submit action:

```c
uint32_t valid = 0;
plainroot_toolkit_lua_result_v1 result =
    plainroot_toolkit_lua_view_validate_v1(
        view, &valid, error, sizeof(error));
if (result != PLAINROOT_TOOLKIT_LUA_RESULT_OK) {
  /* Report an operational error using `error`. */
  return;
}
if (!valid)
  return; /* The visible field messages explain the invalid input. */

/* Read the draft and commit it only after validation succeeds. */
```

Invalid user input returns `PLAINROOT_TOOLKIT_LUA_RESULT_OK` with `valid = 0`
and displays the first failing rule message for each field. Once validation
has been attempted, edits revalidate that field and update its invalid
accessibility state. Call `plainroot_toolkit_lua_view_reset_validation_v1` to
clear messages and stop automatic revalidation while preserving draft values.
Form fields cannot use a scalar `state_key`; drafts are stored in a form
controller. Without an app-owned controller, the view creates one locally. A
successful hot reload preserves compatible dirty drafts and revalidates them
if the previous view had been validated. A failed reload leaves the old form
and its feedback active.

### App-owned form state

An application can keep drafts, accepted values, parsed values, touched state,
and diagnostics outside the Lua view by passing its `plainroot-state`
`FormController` in the view options:

```cpp
plainroot_toolkit_lua_view_options_v1 options{};
options.struct_size = sizeof(options);
options.form_controller = app_state.account_form.native_handle();
```

`native_handle()` returns a borrowed handle. The Lua view retains it during
creation and releases its reference when the view is destroyed. Keep the
application's `FormController` alive for as long as the host needs to update
or inspect it. Its field names must exactly match the `binding` IDs of all
`form_field` nodes in that view. Those controller drafts and baselines are the
source of truth; the Lua document's `value` entries are ignored for those
fields. View validation writes its localized diagnostics to the same
controller, and the existing snapshot, accept, and reset APIs operate on it.

If the host changes a controller directly, refresh the visible fields on the
UI thread:

```c
plainroot_toolkit_lua_view_refresh_form_v1(view, error, sizeof(error));
```

Refresh copies current drafts, baselines, and the first diagnostic for each
field into the widgets. It does not run validation. A successful Lua hot
reload reuses the same app-owned controller, so form state survives view
replacement. If several views use one controller, the host must refresh each
view after changing it; form controllers do not publish change notifications.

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
`checked` value.

Sliders and number steppers share numeric bindings. Their initial value, range,
and step must agree when controls use the same binding:

```c
static void on_number_changed(void *data, const char *binding_id,
                              uint32_t binding_id_length, double value) {
  /* Copy the value into application-owned state. */
}

plainroot_toolkit_lua_view_set_number_changed_v1(
    view, on_number_changed, app_state, error, sizeof(error));
double notification_level = 0.0;
plainroot_toolkit_lua_view_get_number_v1(
    view, "notification_level", 18, &notification_level,
    error, sizeof(error));
plainroot_toolkit_lua_view_set_number_v1(
    view, "notification_level", 18, 65.0, error, sizeof(error));
```

The numeric callback runs synchronously on the UI thread. Native updates clamp
and snap the value to the control range and step, update every bound control,
and do not invoke the callback again. String, boolean, and numeric bindings
cannot share an ID.

The adapter supports `column`, `row`, `padding`, `label`, `paragraph`,
`form_field`, `text_field`, `switch`, `slider`, `number_stepper`, and `button`,
plus parameterized component definitions. A definition contains a `parameters`
object with defaults and a `root` node. Use `{ param = "name" }` in the root to
refer to a parameter, then instantiate it with `type = "component"`, a
component `name`, and optional `parameters` overrides. Parameter defaults and
overrides are strings, numbers, booleans, or localized message descriptors.
Unknown parameters, invalid expansions, and recursive components are rejected
within the configured tree depth and node limits. Use `paragraph` for body
copy that should wrap to the width assigned by its parent; short `label` text
remains a single line.
Labels, text fields, and buttons can share a string `binding`; the text field's
`value` initializes it, and bound labels display it without requiring a
duplicate `text` value. A label-only or button-only binding can instead use
`text` as its initial value. The native view API can update the binding, and
text-field edits can notify the host. Updating a bound button changes its label
in place; its `action` remains separate. Buttons dispatch named actions. Lua
functions are not retained or executed.

The adapter delegates layout, focus, keyboard and pointer interaction, semantic
colors, text shaping, and theme behavior to `plainroot-ui`. A `classes`
property applies CSS classes from the host's existing stylesheet. Bindings
support UTF-8 strings, booleans, and numbers. The adapter remains data-only:
Lua functions are not retained or invoked during interaction.

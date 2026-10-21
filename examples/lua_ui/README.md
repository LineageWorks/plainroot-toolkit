# Declarative Lua view example

`settings.ui.lua` is a data-only UI document for the optional
`plainroot-toolkit-lua` adapter. It demonstrates a padded, responsive column,
typography, stylesheet classes, localized message descriptors, and named host
actions.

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

The initial adapter supports `column`, `row`, `padding`, `label`, and `button`.
It delegates layout, focus, keyboard and pointer activation, semantic colors,
text shaping, and theme behavior to `plainroot-ui`. A `classes` property applies
CSS classes from the host's existing stylesheet. Bindings, script callbacks,
reusable Lua components, and hot reload are later stages.

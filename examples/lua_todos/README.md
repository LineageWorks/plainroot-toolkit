# Lua todo example

The list and editor follow the Tasks v1.0 reference layout. See the
[component and contrast audit](../tasks-v1-audit.md).

`tasks.ui.lua` declares the task-list controls, filtering, sorting, empty state,
and keyed row template with the toolkit's data-only Lua format.
`task_editor.ui.lua` declares the shared add/edit dialog form.
The native host owns task records, stable IDs, add/edit/remove commands,
validation, and the collection supplied to the view. Checking a task sends
its typed ID and proposed `done` value to the host. The host queues the change
and publishes the updated snapshot. Each row uses its `has_description`
Boolean to show a description only when it contains text.

The native host also owns the editor's `plainroot-state::FormController` and
passes its handle to the Lua view. The controller outlives the view, so this
example demonstrates app-owned form state and remains the source of truth if
the host rebuilds or reloads the editor view.

The [shared Todo rules](../todo_domain/README.md) also serve the C++ example and
headless fixture. The collection is bounded to 50 in-memory tasks. The title must contain 3–80
Unicode characters and no more than 256 bytes. The Lua form provides localized
validation feedback, and the host repeats the same validation before accepting
values. Descriptions are optional, multiline, and limited to 2,048 bytes.
Priority is selected from Low, Medium, or High, and the host validates its
numeric value before saving. Search filters by title or description and ignores
ASCII letter case. Tasks show their creation time in the active local time zone
and support sorting by priority or creation time, in ascending or descending
order. Add and edit use the same form: Edit loads a task
into the draft and accepts those values as its cancel baseline; Save commits
the task and advances the baseline; Cancel restores the baseline and leaves the
task collection unchanged. The modal keeps dropdown menus inside the editor and
returns keyboard focus to the invoking control when it closes.
Commands are posted to the toolkit application queue before they replace the
model snapshot, so view updates happen after widget callbacks have returned.

Run it from the desktop workspace with:

```sh
just run-lua-todos
```

Select another locale with `just --set locale ar run-lua-todos`. For view
experiments, pass `--ui FILE` to load a different trusted document. This is an
incremental Phase 2 implementation. Persistence remains future work.

## View it in Plainroot Designer

The `designer/` folder contains static, data-only previews of the list and
shared add/edit form. They expose sample task content and the full control
layout in Designer. The running app continues to use `tasks.ui.lua` and
`task_editor.ui.lua`; its keyed repeat rows, localized validation rules, and
host callbacks remain runtime-managed.

Designer's current import format requires visible checkbox text. The static
preview shows one sample row with “Done” beside the checkbox. The running app uses the task title
as its accessible name.

Open either preview from the API workspace:

```sh
just designer-lua-todos tasks
just designer-lua-todos editor
```

For a local Dev Tools build, set `PLAINROOT_DESIGNER` to
`../plainroot-devtools/build/plainroot-designer/plainroot-designer` before
running either command.

The import is saved under
`$XDG_CACHE_HOME/plainroot/toolkit/designer-previews` (or
`~/.cache/plainroot/toolkit/designer-previews`) and opened in Designer. Use
**Save As…** to preserve design edits separately from the generated preview.
Keep these preview files aligned with the runtime Lua views when changing the
app's visible controls. Designer must be available on `PATH`, or set
`PLAINROOT_DESIGNER` to its executable path.

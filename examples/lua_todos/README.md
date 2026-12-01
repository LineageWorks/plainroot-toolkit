# Lua todo example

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

The collection is bounded to 50 in-memory tasks. The title must contain 3–80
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

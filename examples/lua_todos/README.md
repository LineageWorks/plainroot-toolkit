# Lua todo example

`tasks.ui.lua` declares the view with the toolkit's data-only Lua format. It
contains the title form, empty state, and keyed row template. The native host
owns task records, stable IDs, typed add/toggle/remove commands, title
validation, and the collection projection supplied to the view.

The collection is bounded to 50 in-memory tasks. The title must contain 3–80
Unicode characters and no more than 256 bytes. The Lua form provides localized
validation feedback, and the host repeats the same validation before accepting
a title. Add and edit use the same form: Edit loads a task into the draft and
accepts that value as its cancel baseline; Save commits the task and advances
the baseline; Cancel restores the baseline and leaves the task collection
unchanged. Commands are posted to the toolkit application queue before they
replace the model snapshot, so view updates happen after widget callbacks have
returned.

Run it from the desktop workspace with:

```sh
just run-lua-todos
```

Select another locale with `just --set locale ar run-lua-todos`. For view
experiments, pass `--ui FILE` to load a different trusted document. This is an
incremental Phase 2 implementation. Multiline descriptions, priority selection,
search, sorting, persistence, and a dedicated dialog-based editor remain future
work.

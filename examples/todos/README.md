# Native Todo example

This is the C++ Todo app hosted by `plainroot-toolkit`. It demonstrates app-owned
task and form state, validation, filtering, sorting, and add/edit/remove actions.

## View it in Plainroot Designer

The app builds its live widget tree in C++, so Designer's Lua importer cannot
read that runtime construction directly. The `designer/` directory contains a
static, data-only preview of the main task list and task editor. The preview
uses sample tasks to make the outlined cards and their controls visible; the
running app still starts with an empty list and owns all real task state.

Open either preview from the API workspace:

```sh
just designer-todos tasks
just designer-todos editor
```

If Designer is built locally in the sibling Dev Tools workspace, pass its
executable explicitly:

```sh
PLAINROOT_DESIGNER=../plainroot-devtools/build/plainroot-designer/plainroot-designer just designer-todos tasks
```

These commands import the view into
`$XDG_CACHE_HOME/plainroot/toolkit/designer-previews` (or
`~/.cache/plainroot/toolkit/designer-previews`) and open it in Designer. When
the preview source changes, a new import is created. Use **Save As…** in
Designer if you want to keep edits separate from the generated preview.
Designer must be available on `PATH`, or set `PLAINROOT_DESIGNER` to its
executable path.

Keep the preview composition aligned with `todo_list.cpp` when changing the
native app's visible controls. This preview does not implement task behavior.

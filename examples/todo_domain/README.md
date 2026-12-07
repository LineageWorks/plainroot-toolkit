# Shared Todo application rules

The native C++ and Lua examples compile the same private C++ domain source. It
owns the record, title and description limits, priority range, task commands,
and list ordering. Each host supplies time and owns its form, translation,
snapshot publication, and persistence boundary.

Call `save_task` with a caller-owned snapshot and its next task ID. A new task
uses that ID. An edit preserves the task's existing ID, creation time, and
completion. Invalid commands return a `Result` and leave the snapshot and ID
alone. To roll back a host transaction, apply the command to a copy and keep the
current snapshot until the host commit succeeds. Restore the committed records
and next ID together when resuming a saved collection.

The headless fixture uses only the Validation library from the Plainroot SDK.
Build it from a pinned Toolkit checkout with the SDK on the pkg-config path.

```sh
meson setup build-todo-domain examples/todo_domain
meson test -C build-todo-domain --print-errorlogs
```

The future Web adapter can build against this same revision. The examples keep
their existing in-memory storage. The HTTP adapter will own database schema,
migration, request IDs, concurrency, and durable commits.

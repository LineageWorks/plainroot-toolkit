return {
  manifest_version = 1,
  identity = {
    id = "org.plainroot.toolkit-lua-todos",
    name = {
      message = "Tasks",
      context = "Lua tasks window title",
    },
    version = "1.0.0",
  },
  resources = {
    views = {
      home = "tasks.ui.lua",
      editor = "task_editor.ui.lua",
    },
  },
  windows = {
    {
      id = "main",
      title = {
        message = "Tasks",
        context = "Lua tasks window title",
      },
      initial_route = "tasks_home",
    },
  },
  routes = {
    { id = "tasks_home", window = "main", view = "home" },
    { id = "tasks_editor", window = "main", view = "editor" },
  },
  models = {
    {
      id = "tasks",
      key_type = "u64",
      maximum_items = 50,
      fields = {
        { id = "title", type = "text" },
        { id = "done", type = "bool" },
        { id = "has_description", type = "bool" },
        { id = "edit_label", type = "text" },
        { id = "description", type = "text" },
        { id = "priority", type = "text" },
        { id = "created_at", type = "text" },
        { id = "standard_priority", type = "bool" },
        { id = "high_priority", type = "bool" },
      },
    },
  },
  forms = {
    {
      id = "task_editor",
      view = "editor",
      fields = { "task_title", "task_description" },
    },
  },
  required_capabilities = {
    "commands.dispatch",
    "dialogs.present",
    "forms.validate",
    "models.read",
    "models.write",
    "state.read",
    "state.write",
  },
}

return {
  api_version = 1,
  root = {
    type = "column",
    spacing = 12,
    children = {
      {
        type = "app_bar",
        title = "Workspace",
        leading = { id = 41, label = "Back", icon = "arrow_back", action = "route.back" },
        actions = {
          { id = 73, label = "Save", icon = "check", action = "project.save" },
          { id = 9, label = "More actions", icon = "more", menu = {
            { type = "item", label = "Disabled", action = "unused", enabled = false },
            { type = "separator" },
            { type = "submenu", label = "Export", items = {
              { type = "item", label = "C++", action = "export.cpp" },
              { type = "item", label = "Lua", action = "export.lua" },
            } },
          } },
        },
      },
      {
        type = "menu_button", text = "File", items = {
          { type = "item", label = "Open", action = "project.open" },
        },
      },
    },
  },
}

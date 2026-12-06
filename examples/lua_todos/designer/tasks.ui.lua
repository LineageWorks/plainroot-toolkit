-- Static Tasks v1.0 preview. The application supplies its live data and theme.
return {
  api_version = 1,
  root = {
    type = "scroll",
    classes = "tasks-page",
    flex = 1,
    children = {
      {
        type = "padding",
        padding = 16,
        children = {
          {
            type = "column",
            spacing = 20,
            children = {
              {
                type = "adaptive_box",
                spacing = 12,
                breakpoint = 360,
                children = {
                  {
                    type = "column",
                    flex = 1,
                    spacing = 4,
                    children = {
                      { type = "label", text = "Tasks", typography = "headline_small" },
                      {
                        type = "label",
                        text = "1 pending · 0 completed",
                        typography = "body_small",
                        classes = "task-metadata",
                      },
                    },
                  },
                  {
                    type = "alignment",
                    horizontal = "end",
                    vertical = "center",
                    children = {
                      { type = "button", text = "Add task", style = "filled", action = "tasks.add" },
                    },
                  },
                },
              },
              {
                type = "search_field",
                placeholder = "Search tasks",
                accessible_name = "Search tasks",
                binding = "task_search",
                value = "",
                max_bytes = 256,
              },
              {
                type = "adaptive_box",
                spacing = 12,
                breakpoint = 600,
                children = {
                  {
                    type = "dropdown",
                    placeholder = "Sort by",
                    accessible_name = "Sort tasks by",
                    binding = "task_sort_by",
                    value = 0,
                    flex = 1,
                    options = {
                      { label = "Priority", value = 0 },
                      { label = "Creation time", value = 1 },
                    },
                  },
                  {
                    type = "dropdown",
                    placeholder = "Order",
                    accessible_name = "Sort order",
                    binding = "task_sort_order",
                    value = 0,
                    flex = 1,
                    options = {
                      { label = "Ascending", value = 0 },
                      { label = "Descending", value = 1 },
                    },
                  },
                },
              },
              {
                type = "card",
                variant = "filled",
                classes = "task-row",
                children = {
                  {
                    type = "row",
                    spacing = 8,
                    children = {
                      {
                        type = "alignment",
                        horizontal = "start",
                        vertical = "start",
                        children = {
                          {
                            type = "checkbox",
                            text = "Done",
                            accessible_name = "Review the design draft",
                            binding = "example_pending",
                            checked = false,
                          },
                        },
                      },
                      {
                        type = "adaptive_box",
                        flex = 1,
                        spacing = 8,
                        breakpoint = 480,
                        children = {
                          {
                            type = "column",
                            flex = 1,
                            spacing = 4,
                            children = {
                              {
                                type = "label",
                                text = "Review the design draft",
                                typography = "title_medium",
                              },
                              {
                                type = "paragraph",
                                text = "Collect feedback and prepare the next revision.",
                              },
                              {
                                type = "wrap",
                                spacing = 8,
                                row_spacing = 4,
                                children = {
                                  {
                                    type = "padding",
                                    classes = "task-priority task-priority-high",
                                    padding = 4,
                                    children = {
                                      {
                                        type = "label",
                                        text = "High priority",
                                        classes = "task-priority task-priority-high",
                                      },
                                    },
                                  },
                                  { type = "label", text = "Dec 6, 2026", classes = "task-metadata" },
                                },
                              },
                            },
                          },
                          {
                            type = "alignment",
                            horizontal = "end",
                            vertical = "start",
                            children = {
                              {
                                type = "row",
                                spacing = 4,
                                children = {
                                  {
                                    type = "icon_button",
                                    text = "Edit",
                                    accessible_name = "Edit",
                                    icon = "edit",
                                    action = "tasks.edit",
                                    tooltip = {
                                      text = { context = "Lua tasks edit action", message = "Edit" },
                                    },
                                  },
                                  {
                                    type = "icon_button",
                                    text = "Remove",
                                    icon = "delete",
                                    action = "tasks.remove",
                                    tooltip = {
                                      text = { context = "Lua tasks remove action", message = "Remove" },
                                    },
                                  },
                                },
                              },
                            },
                          },
                        },
                      },
                    },
                  },
                },
              },
            },
          },
        },
      },
    },
  },
}

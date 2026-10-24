return {
  api_version = 1,
  root = {
    type = "scroll",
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
                type = "column",
                spacing = 8,
                children = {
                  {
                    type = "label",
                    text = {
                      message = "Tasks",
                      context = "Lua tasks window heading",
                    },
                    typography = "headline_small",
                  },
                  {
                    type = "paragraph",
                    text = {
                      message = "Keep track of a few tasks.",
                      context = "Lua tasks introductory text",
                    },
                  },
                },
              },
              {
                type = "row",
                spacing = 8,
                children = {
                  {
                    type = "label",
                    text = {
                      message = "Task list",
                      context = "Lua tasks list heading",
                    },
                    typography = "title_medium",
                    flex = 1,
                  },
                  {
                    type = "button",
                    text = {
                      message = "Add task",
                      context = "Lua tasks add action",
                    },
                    action = "tasks.add",
                    style = "filled",
                  },
                },
              },
              {
                type = "row",
                spacing = 12,
                children = {
                  {
                    type = "label",
                    text = {
                      message = "Priority",
                      context = "Lua tasks priority field label",
                    },
                    typography = "title_small",
                    flex = 1,
                  },
                  {
                    type = "dropdown",
                    placeholder = {
                      message = "Choose a priority",
                      context = "Lua tasks priority placeholder",
                    },
                    value = 1,
                    binding = "task_priority",
                    accessible_name = {
                      message = "Task priority",
                      context = "Lua tasks priority accessible name",
                    },
                    flex = 1,
                    options = {
                      {
                        label = {
                          message = "Low",
                          context = "Lua tasks priority option",
                        },
                        value = 0,
                      },
                      {
                        label = {
                          message = "Medium",
                          context = "Lua tasks priority option",
                        },
                        value = 1,
                      },
                      {
                        label = {
                          message = "High",
                          context = "Lua tasks priority option",
                        },
                        value = 2,
                      },
                    },
                  },
                },
              },
              {
                type = "row",
                spacing = 12,
                children = {
                  {
                    type = "dropdown",
                    placeholder = {
                      message = "Sort by",
                      context = "Lua tasks sort by placeholder",
                    },
                    value = 0,
                    binding = "task_sort_by",
                    accessible_name = {
                      message = "Sort tasks by",
                      context = "Lua tasks sort by accessible name",
                    },
                    flex = 1,
                    options = {
                      {
                        label = {
                          message = "Priority",
                          context = "Lua tasks sort by option",
                        },
                        value = 0,
                      },
                      {
                        label = {
                          message = "Creation time",
                          context = "Lua tasks sort by option",
                        },
                        value = 1,
                      },
                    },
                  },
                  {
                    type = "dropdown",
                    placeholder = {
                      message = "Order",
                      context = "Lua tasks sort order placeholder",
                    },
                    value = 0,
                    binding = "task_sort_order",
                    accessible_name = {
                      message = "Sort order",
                      context = "Lua tasks sort order accessible name",
                    },
                    flex = 1,
                    options = {
                      {
                        label = {
                          message = "Ascending",
                          context = "Lua tasks sort order option",
                        },
                        value = 0,
                      },
                      {
                        label = {
                          message = "Descending",
                          context = "Lua tasks sort order option",
                        },
                        value = 1,
                      },
                    },
                  },
                },
              },
              {
                type = "text_field",
                value = "",
                placeholder = {
                  message = "Search tasks",
                  context = "Lua tasks search field",
                },
                binding = "task_search",
                accessible_name = {
                  message = "Search tasks",
                  context = "Lua tasks search field",
                },
              },
              {
                type = "label",
                text = {
                  message = "No tasks yet. Add one above.",
                  context = "Lua tasks empty state",
                },
                binding = "task_list_status",
                typography = "body_medium",
              },
              {
                type = "repeat",
                collection = "tasks",
                spacing = 12,
                template = {
                  type = "column",
                  spacing = 8,
                  children = {
                    {
                      type = "label",
                      text = { item = "title" },
                      typography = "title_medium",
                    },
                    {
                      type = "paragraph",
                      text = { item = "description" },
                    },
                    {
                      type = "label",
                      text = { item = "priority" },
                      typography = "body_small",
                    },
                    {
                      type = "label",
                      text = { item = "created_at" },
                      typography = "body_small",
                    },
                    {
                      type = "row",
                      spacing = 8,
                      children = {
                        {
                          type = "label",
                          text = { item = "status" },
                          typography = "body_small",
                          flex = 1,
                        },
                        {
                          type = "button",
                          text = { item = "toggle_label" },
                          action = "tasks.toggle",
                          arguments = { task_id = { key = true } },
                          style = "tonal",
                        },
                        {
                          type = "button",
                          text = { item = "edit_label" },
                          action = "tasks.edit",
                          arguments = { task_id = { key = true } },
                          style = "text",
                        },
                        {
                          type = "button",
                          text = {
                            message = "Remove",
                            context = "Lua tasks remove action",
                          },
                          action = "tasks.remove",
                          arguments = { task_id = { key = true } },
                          style = "text",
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

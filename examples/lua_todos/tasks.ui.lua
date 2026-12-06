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
                breakpoint = 360,
                spacing = 12,
                children = {
                  {
                    type = "column",
                    spacing = 4,
                    flex = 1,
                    children = {
                      {
                        type = "label",
                        text = { message = "Tasks", context = "Lua tasks window heading" },
                        typography = "headline_small",
                      },
                      {
                        type = "label",
                        text = "",
                        binding = "task_summary",
                        classes = "task-metadata",
                      },
                    },
                  },
                  {
                    type = "alignment",
                    horizontal = "end",
                    vertical = "center",
                    children = {
                      {
                        type = "button",
                        text = { message = "Add task", context = "Lua tasks add action" },
                        action = "tasks.add",
                        style = "filled",
                      },
                    },
                  },
                },
              },
              {
                type = "search_field",
                max_bytes = 256,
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
                type = "adaptive_box",
                breakpoint = 600,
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
                              text = "",
                              accessible_name = { item = "title" },
                              binding = { item = "done" },
                            },
                          },
                        },
                        {
                          type = "adaptive_box",
                          breakpoint = 480,
                          spacing = 8,
                          flex = 1,
                          children = {
                            {
                              type = "column",
                              spacing = 4,
                              flex = 1,
                              children = {
                                {
                                  type = "label",
                                  text = { item = "title" },
                                  typography = "title_medium",
                                },
                                {
                                  type = "paragraph",
                                  text = { item = "description" },
                                  visible_when = { item = "has_description" },
                                },
                                {
                                  type = "wrap",
                                  spacing = 8,
                                  row_spacing = 4,
                                  children = {
                                    {
                                      type = "padding",
                                      padding = 4,
                                      classes = "task-priority",
                                      visible_when = { item = "standard_priority" },
                                      children = {
                                        {
                                          type = "label",
                                          text = { item = "priority" },
                                          classes = "task-priority",
                                        },
                                      },
                                    },
                                    {
                                      type = "padding",
                                      padding = 4,
                                      classes = "task-priority task-priority-high",
                                      visible_when = { item = "high_priority" },
                                      children = {
                                        {
                                          type = "label",
                                          text = { item = "priority" },
                                          classes = "task-priority task-priority-high",
                                        },
                                      },
                                    },
                                    {
                                      type = "label",
                                      text = { item = "created_at" },
                                      classes = "task-metadata",
                                    },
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
                                      icon = "edit",
                                      text = { item = "edit_label" },
                                      accessible_name = { message = "Edit", context = "Lua tasks edit action" },
                                      tooltip = { text = { message = "Edit", context = "Lua tasks edit action" } },
                                      action = "tasks.edit",
                                      arguments = { task_id = { key = true } },
                                    },
                                    {
                                      type = "icon_button",
                                      icon = "delete",
                                      text = { message = "Remove", context = "Lua tasks remove action" },
                                      tooltip = { text = { message = "Remove", context = "Lua tasks remove action" } },
                                      action = "tasks.remove",
                                      arguments = { task_id = { key = true } },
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

return {
  api_version = 1,
  root = {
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
            type = "form_field",
            label = {
              message = "Task title",
              context = "Lua tasks title field label",
            },
            description = {
              message = "Create a task or edit the selected task.",
              context = "Lua tasks title field help",
            },
            binding = "task_title",
            rules = {
              {
                type = "nonblank",
                message = {
                  message = "Enter a title.",
                  context = "Lua tasks title validation",
                },
              },
              {
                type = "length",
                minimum = 3,
                maximum = 80,
                message = {
                  message = "Title must be between 3 and 80 characters.",
                  context = "Lua tasks title validation",
                },
              },
              {
                type = "max_bytes",
                maximum = 256,
                message = {
                  message = "Task title is too long.",
                  context = "Lua tasks title validation",
                },
              },
            },
            children = {
              {
                type = "text_field",
                value = "",
                placeholder = {
                  message = "Enter a short task title",
                  context = "Lua tasks title field placeholder",
                },
                binding = "task_title",
                accessible_name = {
                  message = "Task title",
                  context = "Lua tasks title field accessible name",
                },
              },
            },
          },
          {
            type = "form_field",
            label = {
              message = "Description",
              context = "Lua tasks description field label",
            },
            description = {
              message = "Optional details for this task.",
              context = "Lua tasks description field help",
            },
            binding = "task_description",
            rules = {
              {
                type = "max_bytes",
                maximum = 2048,
                message = {
                  message = "Task description is too long.",
                  context = "Lua tasks description validation",
                },
              },
            },
            children = {
              {
                type = "text_area",
                value = "",
                visible_lines = 3,
                max_bytes = 2048,
                placeholder = {
                  message = "Add details (optional)",
                  context = "Lua tasks description placeholder",
                },
                binding = "task_description",
                accessible_name = {
                  message = "Task description",
                  context = "Lua tasks description accessible name",
                },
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
                type = "button",
                text = {
                  message = "Save task",
                  context = "Lua tasks save action",
                },
                action = "tasks.save",
                style = "filled",
              },
              {
                type = "button",
                text = {
                  message = "Cancel",
                  context = "Lua tasks cancel action",
                },
                action = "tasks.cancel",
                style = "text",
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
              message = "Task list",
              context = "Lua tasks list heading",
            },
            typography = "title_medium",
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
}

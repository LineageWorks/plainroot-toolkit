-- Static Designer preview of the Lua Todo list. Runtime rows, model state,
-- localization, and actions remain in the parent app's Lua/native host.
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
                    text = "Tasks",
                    typography = "headline_small",
                  },
                  {
                    type = "paragraph",
                    text = "Keep track of a few tasks.",
                  },
                },
              },
              {
                type = "row",
                spacing = 8,
                children = {
                  {
                    type = "label",
                    text = "Task list",
                    typography = "title_medium",
                    flex = 1,
                  },
                  {
                    type = "button",
                    text = "Add task",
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
                    type = "dropdown",
                    accessible_name = "Sort tasks by",
                    value = 0,
                    options = {
                      { label = "Priority", value = 0 },
                      { label = "Creation time", value = 1 },
                    },
                  },
                  {
                    type = "dropdown",
                    accessible_name = "Sort order",
                    value = 0,
                    options = {
                      { label = "Ascending", value = 0 },
                      { label = "Descending", value = 1 },
                    },
                  },
                },
              },
              {
                type = "search_field",
                value = "",
                placeholder = "Search tasks",
                accessible_name = "Search tasks",
                max_bytes = 256,
              },
              {
                type = "column",
                spacing = 8,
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
                    type = "label",
                    text = "High priority",
                    typography = "body_small",
                  },
                  {
                    type = "label",
                    text = "2026-12-04 09:30",
                    typography = "body_small",
                  },
                  {
                    type = "row",
                    spacing = 8,
                    children = {
                      {
                        type = "checkbox",
                        text = "Completed",
                        checked = false,
                      },
                      {
                        type = "button",
                        text = "Edit",
                        action = "tasks.edit",
                        style = "text",
                      },
                      {
                        type = "button",
                        text = "Remove",
                        action = "tasks.remove",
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
}

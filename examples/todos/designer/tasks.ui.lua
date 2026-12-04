-- Designer preview for the native C++ Todo app. This static view mirrors the
-- app's layout and uses sample tasks so cards and actions are visible in the
-- design canvas. Runtime state and behavior remain in todo_list.cpp.
return {
  api_version = 1,
  root = {
    type = "scroll",
    flex = 1,
    children = {
      {
        type = "padding",
        padding = 24,
        children = {
          {
            type = "column",
            spacing = 16,
            children = {
              {
                type = "label",
                text = "Tasks",
                typography = "headline_small",
              },
              {
                type = "paragraph",
                text = "Create and manage tasks with a title, an optional description, and a priority.",
              },
              {
                type = "column",
                spacing = 10,
                children = {
                  {
                    type = "row",
                    spacing = 12,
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
                    type = "label",
                    text = "Showing 2 of 2 tasks",
                    typography = "body_small",
                  },
                  {
                    type = "search_field",
                    value = "",
                    placeholder = "Search title or description",
                    accessible_name = "Search tasks",
                    max_bytes = 256,
                  },
                  {
                    type = "adaptive_box",
                    compact_axis = "vertical",
                    expanded_axis = "horizontal",
                    breakpoint = 600,
                    spacing = 12,
                    children = {
                      {
                        type = "dropdown",
                        accessible_name = "Sort by",
                        value = 0,
                        options = {
                          { label = "Priority", value = 0 },
                          { label = "Creation time", value = 1 },
                        },
                      },
                      {
                        type = "dropdown",
                        accessible_name = "Order",
                        value = 0,
                        options = {
                          { label = "Ascending", value = 0 },
                          { label = "Descending", value = 1 },
                        },
                      },
                    },
                  },
                  {
                    type = "card",
                    variant = "outlined",
                    children = {
                      {
                        type = "column",
                        spacing = 8,
                        children = {
                          {
                            type = "checkbox",
                            text = "Review the design draft",
                            checked = false,
                          },
                          {
                            type = "paragraph",
                            text = "Collect feedback and prepare the next revision.",
                          },
                          {
                            type = "row",
                            spacing = 12,
                            children = {
                              {
                                type = "label",
                                text = "High priority",
                                typography = "body_small",
                              },
                              {
                                type = "label",
                                text = "Created: 2026-12-04 09:30",
                                typography = "body_small",
                              },
                            },
                          },
                          {
                            type = "row",
                            spacing = 8,
                            children = {
                              {
                                type = "button",
                                text = "Edit",
                                action = "tasks.edit",
                                style = "outlined",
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
        },
      },
    },
  },
}

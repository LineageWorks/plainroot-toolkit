-- Static Designer preview of the Lua Todo add/edit form. The runtime view
-- owns localized validation rules and shares app-owned form state.
return {
  api_version = 1,
  root = {
    type = "padding",
    padding = 24,
    children = {
      {
        type = "column",
        spacing = 20,
        children = {
          {
            type = "label",
            text = "New task",
            typography = "headline_small",
          },
          {
            type = "form_field",
            label = "Task title",
            description = "Create a task or edit the selected task.",
            binding = "task_title",
            rules = {
              { type = "required", message = "Enter a title." },
            },
            children = {
              {
                type = "text_field",
                value = "",
                accessible_name = "Task title",
                binding = "task_title",
              },
            },
          },
          {
            type = "form_field",
            label = "Description",
            description = "Optional details for this task.",
            binding = "task_description",
            children = {
              {
                type = "text_area",
                value = "",
                visible_lines = 3,
                max_bytes = 2048,
                placeholder = "Add details (optional)",
                accessible_name = "Task description",
                binding = "task_description",
              },
            },
          },
          {
            type = "column",
            spacing = 8,
            children = {
              {
                type = "label",
                text = "Priority",
                typography = "title_small",
              },
              {
                type = "dropdown",
                accessible_name = "Task priority",
                value = 1,
                options = {
                  { label = "Low", value = 0 },
                  { label = "Medium", value = 1 },
                  { label = "High", value = 2 },
                },
              },
            },
          },
          {
            type = "row",
            spacing = 8,
            children = {
              {
                type = "button",
                text = "Save task",
                action = "tasks.save",
                style = "filled",
              },
              {
                type = "button",
                text = "Cancel",
                action = "tasks.cancel",
                style = "text",
              },
            },
          },
        },
      },
    },
  },
}

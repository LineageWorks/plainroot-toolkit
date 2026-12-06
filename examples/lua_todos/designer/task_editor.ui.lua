-- Static Tasks v1.0 preview. The application supplies its live data and theme.
return {
  api_version = 1,
  root = {
    type = "scroll",
    viewport_height = 432,
    children = {
      {
        type = "column",
        spacing = 20,
        children = {
          {
            type = "column",
            spacing = 4,
            children = {
              { type = "label", text = "Add task", typography = "headline_small" },
            },
          },
          {
            type = "form_field",
            label = "Task title",
            binding = "task_title",
            rules = {
              { type = "required", message = "Enter a title." },
            },
            children = {
              {
                type = "text_field",
                placeholder = "Enter a short task title",
                accessible_name = "Task title",
                binding = "task_title",
                value = "",
              },
            },
          },
          {
            type = "form_field",
            label = "Description",
            binding = "task_description",
            children = {
              {
                type = "text_area",
                placeholder = "Add details (optional)",
                accessible_name = "Task description",
                binding = "task_description",
                value = "",
                max_bytes = 2048,
                visible_lines = 3,
              },
            },
          },
          {
            type = "column",
            spacing = 8,
            children = {
              { type = "label", text = "Priority", typography = "title_small" },
              {
                type = "dropdown",
                placeholder = "Choose a priority",
                accessible_name = "Task priority",
                binding = "task_priority",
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
            type = "alignment",
            horizontal = "end",
            children = {
              {
                type = "wrap",
                spacing = 8,
                row_spacing = 8,
                children = {
                  { type = "button", text = "Cancel", style = "text", action = "tasks.cancel" },
                  { type = "button", text = "Save task", style = "filled", action = "tasks.save" },
                },
              },
            },
          },
        },
      },
    },
  },
}

-- Designer preview for the task form shown by the native C++ app's dialog.
-- The runtime dialog and validation behavior remain in todo_list.cpp.
return {
  api_version = 1,
  root = {
    type = "padding",
    padding = 24,
    children = {
      {
        type = "column",
        spacing = 16,
        children = {
          {
            type = "label",
            text = "New task",
            typography = "headline_small",
          },
          {
            type = "form_field",
            label = "Title",
            binding = "task_title",
            rules = {
              { type = "required", message = "Enter a title." },
            },
            children = {
              {
                type = "text_field",
                value = "",
                accessible_name = "Title",
                binding = "task_title",
              },
            },
          },
          {
            type = "form_field",
            label = "Description",
            binding = "task_description",
            description = "Optional details for this task.",
            children = {
              {
                type = "text_area",
                value = "",
                visible_lines = 3,
                max_bytes = 2048,
                placeholder = "Add a few details",
                accessible_name = "Description",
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
                accessible_name = "Priority",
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
            vertical = "center",
            children = {
              {
                type = "row",
                spacing = 8,
                children = {
                  {
                    type = "button",
                    text = "Add",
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
    },
  },
}

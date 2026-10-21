return {
  api_version = 1,
  root = {
    type = "padding",
    padding = 24,
    children = {
      {
        type = "column",
        spacing = 16,
        classes = "style-stack",
        children = {
          {
            type = "label",
            text = {
              message = "Account settings",
              context = "sample Lua view heading",
            },
            typography = "headline_small",
          },
          {
            type = "label",
            text = {
              message = "This view is described in Lua and uses native toolkit widgets.",
              context = "sample Lua view description",
            },
          },
          {
            type = "row",
            spacing = 12,
            children = {
              {
                type = "button",
                text = {
                  message = "Save",
                  context = "sample Lua view action",
                },
                action = "settings.save",
                style = "filled",
              },
              {
                type = "button",
                text = {
                  message = "Cancel",
                  context = "sample Lua view action",
                },
                action = "settings.cancel",
                style = "text",
              },
            },
          },
        },
      },
    },
  },
}

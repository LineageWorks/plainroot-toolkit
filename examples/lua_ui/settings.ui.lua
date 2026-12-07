return {
  api_version = 1,
  components = {
    action_button = {
      parameters = {
        text = {
          message = "Action",
          context = "Lua reusable action button default",
        },
        action = "settings.action",
        style = "text",
      },
      root = {
        type = "button",
        text = { param = "text" },
        action = { param = "action" },
        style = { param = "style" },
      },
    },
  },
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
            type = "paragraph",
            text = {
              message = "This view is described in Lua and uses native toolkit widgets.",
              context = "sample Lua view description",
            },
          },
          {
            type = "responsive_view",
            default = {
              type = "column",
              spacing = 8,
              children = {
                {
                  type = "text_field",
                  value = "Plainroot user",
                  placeholder = {
                    message = "Type a display name",
                    context = "Lua binding example text field",
                  },
                  binding = "display_name",
                  accessible_name = {
                    message = "Display name",
                    context = "Lua binding example text field",
                  },
                },
                {
                  type = "label",
                  text = {
                    message = "Preview",
                    context = "Lua binding example preview label",
                  },
                  typography = "title_small",
                },
                { type = "paragraph", binding = "display_name" },
              },
            },
            rules = {
              {
                when = { width_class = "compact" },
                view = {
                  type = "column",
                  spacing = 8,
                  children = {
                    {
                      type = "text_field",
                      value = "Plainroot user",
                      placeholder = {
                        message = "Type a display name",
                        context = "Lua binding example text field",
                      },
                      binding = "display_name",
                      accessible_name = {
                        message = "Display name",
                        context = "Lua binding example text field",
                      },
                    },
                    {
                      type = "label",
                      text = {
                        message = "Preview",
                        context = "Lua binding example preview label",
                      },
                      typography = "title_small",
                    },
                    { type = "paragraph", binding = "display_name" },
                  },
                },
              },
              {
                when = { width_class = "expanded" },
                view = {
                  type = "row",
                  spacing = 16,
                  children = {
                    {
                      type = "text_field",
                      value = "Plainroot user",
                      placeholder = {
                        message = "Type a display name",
                        context = "Lua binding example text field",
                      },
                      binding = "display_name",
                      accessible_name = {
                        message = "Display name",
                        context = "Lua binding example text field",
                      },
                      flex = 1,
                    },
                    {
                      type = "column",
                      spacing = 8,
                      flex = 1,
                      children = {
                        {
                          type = "label",
                          text = {
                            message = "Preview",
                            context = "Lua binding example preview label",
                          },
                          typography = "title_small",
                        },
                        { type = "paragraph", binding = "display_name" },
                      },
                    },
                  },
                },
              },
            },
          },
          {
            type = "switch",
            text = {
              message = "Enable notifications",
              context = "Lua boolean binding example switch",
            },
            checked = false,
            binding = "notifications_enabled",
          },
          {
            type = "slider",
            text = {
              message = "Notification level",
              context = "Lua numeric binding slider",
            },
            min = 0,
            max = 100,
            step = 1,
            value = 50,
            binding = "notification_level",
          },
          {
            type = "number_stepper",
            text = {
              message = "Notification level",
              context = "Lua numeric binding number stepper",
            },
            min = 0,
            max = 100,
            step = 1,
            value = 50,
            binding = "notification_level",
          },
          {
            type = "row",
            spacing = 12,
            children = {
              {
                type = "component",
                name = "action_button",
                parameters = {
                  text = {
                    message = "Save",
                    context = "sample Lua view action",
                  },
                  action = "settings.save",
                  style = "filled",
                },
              },
              {
                type = "component",
                name = "action_button",
                parameters = {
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
  },
}

# Changelog

## Unreleased

- Back off rendering retries when a window's swapchain is unavailable. Other
  windows keep rendering, and the compositor's next frame callback or target
  change lets the affected window retry immediately.
- Preserve modal and window shortcut precedence when a held key repeats. The
  winning shortcut controls whether the repeat invokes an action.

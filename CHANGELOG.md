# Changelog

## Unreleased

- Back off rendering retries when a window's swapchain is unavailable. Other
  windows keep rendering, and the compositor's next frame callback or target
  change lets the affected window retry immediately.
- Preserve modal and window shortcut precedence when a held key repeats. The
  winning shortcut controls whether the repeat invokes an action.
- File Preview 0.6.0 exposes a bounded GTK bookmarks reader for file browsers.
  The reader preserves file order, user labels, and the original non-local URIs.
- Add the optional Shortcut Config 0.1.0 companion for loading and validating
  shortcut overrides before applying them in one operation. Showcase uses it
  for its existing Lua configuration.
- Announce the newly focused control to screen readers after the accessible
  tree is updated when a modal opens or closes.

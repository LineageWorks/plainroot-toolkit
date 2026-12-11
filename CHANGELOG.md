# Changelog

## Unreleased

- Preserve visible status when accessibility is re-enabled and discard live
  announcements queued while the accessibility service is disabled.
- Retain an installed emoji-capable fallback after the bounded system font list.

- Expose graph views as charts through AT-SPI.

- Deliver function keys and Insert as focused-widget key events.
- Expose direct AT-SPI editing for standard text fields and text areas.
- Expose explicit Expand and Collapse actions for disclosures and dropdowns
  through AT-SPI while preserving their existing activation action. Provide
  localized display names for all accessible actions.
- Expose custom viewport text bounds and point lookups through AT-SPI so screen
  readers can review visible lines and positions.
- Send an AT-SPI active-descendant event when a sortable table header gains
  virtual keyboard focus.
- Demonstrate focus restoration from tooltip-bearing launch buttons in the
  Showcase sheet examples.
- Map custom terminal viewports to the AT-SPI Terminal role and publish their
  text after the render callback prepares the current viewport.
- Restore keyboard and screen-reader focus to the invoking control when
  returning from a portal file chooser.
- File Preview 0.6.1 displays plain text and Markdown in each paragraph's
  direction. English punctuation stays in place in Arabic and Hebrew sessions.
- Lua paragraphs can share a live string binding and wrap the updated text.
- Toolkit Lua 0.11.0 opens a bundle directory once for its manifest and views.
  It checks each candidate against the manifest and uses the retained directory
  for reloads.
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
- Share Todo validation, task updates, and list ordering between the native
  C++ and Lua examples and a headless fixture.
- Preserve focus and text selection in bound Lua controls when a collection
  refreshes the view. Lua Todo search keeps accepting input as results change.

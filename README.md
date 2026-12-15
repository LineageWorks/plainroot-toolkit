# plainroot-toolkit

`plainroot-toolkit` is the application-facing lifecycle layer for PlainrootDE.
It connects `plainroot-wayland`, `plainroot-ui`, and `plainroot-gfx-vulkan` behind a
versioned C API. Public headers expose no Wayland or Vulkan types.

The initial API provides:

- application creation, a single-threaded event loop, quit, and shutdown;
- thread-safe task posting for worker results, delivered on the application
  thread during event dispatch;
- ordinary Wayland toplevels and optional layer windows with toolkit-managed
  rendering and frame scheduling;
- backend-neutral output snapshots with logical geometry, scale, name, and
  description;
- UI event translation and logical-size layout for a borrowed
  `plainroot-ui` context;
- compositor-reported resize notifications and logical content bounds, with
  optional minimum/maximum window sizes and a centered maximum content width;
- Vulkan-backed rendering with compositor fractional scaling when available,
  logical window coordinates, surface generations, and
  compositor-paced frame callbacks. Dirty interactive updates may submit a
  newer frame while an earlier callback is pending. Feedback is correlated
  separately for each committed frame; a retry that has not committed reuses
  its pending feedback request;
- per-window runtime RGBA images, available from a renderer-ready callback;
- copied application About metadata with UTF-8 text, credits, and optional
  straight-alpha RGBA8 logo pixels;
- a toolkit-composed About modal with localized labels, optional logo, credits,
  keyboard dismissal, and focus restoration;
- reusable in-window modal alert and confirmation dialogs plus bottom and
  logical-end side sheets through the attached context;
- asynchronous file, folder, and save choosers routed through the XDG Desktop
  Portal, with optional exported Wayland parent handles;
- application, window, and modal-scope keyboard actions with runtime
  replacement/removal, conflict detection, and readable chord parsing.

Toolkit windows follow the selected desktop theme by default. The toolkit reads
the generated theme snapshot from the Plainroot appearance data directory,
applies its semantic roles and surface color, and follows later `ActiveTheme` and
`ColorScheme` changes through `plainroot-settingsd`. Applications that own their
theme can set `PLAINROOT_TOOLKIT_APPLICATION_MANUAL_THEME` in application
options. Generated appearance bundles include paired light and dark snapshots
for the same palette;
consumers can switch between them with
`plainroot_toolkit_application_toggle_theme_variant_v1` or select a specific
variant with `plainroot_toolkit_application_set_theme_variant_v1`. Use
`plainroot_toolkit_application_set_theme_selection_v1` to select a saved
Appearance palette and its variant for the application. An empty theme ID
uses the system palette. Automatic tracking ends with the last live window
using the context. An explicit `plainroot_toolkit_application_follow_active_theme_v1`
registration lasts until unfollow or application destruction. In both cases
the caller owns the context.

## File and folder chooser

The chooser requires a session D-Bus and an installed or activatable XDG Desktop
Portal service with a FileChooser implementation. If the service or backend is
unavailable, the completion callback reports `FILE_CHOOSER_FAILED`. The toolkit
does not provide an in-toolkit file browser fallback.

The toolkit uses GIO's GDBus API for XDG portal requests and integrates its
asynchronous callbacks with the application's GLib event context. GIO is part of
the toolkit's private link requirements; consumers do not need to include its
headers in Toolkit-facing code.

Call `plainroot_toolkit_window_show_file_chooser_v1` with one of
`PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES`,
`PLAINROOT_TOOLKIT_FILE_CHOOSER_SELECT_FOLDER`, or
`PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE`. The request is asynchronous; its
completion callback runs on the owning application thread. The consumer
provides localized dialog titles, optional action labels, and named glob
filters. Multiple selection is supported for open-file requests; folder and
single-file save requests each return one selection. Use
`plainroot_toolkit_window_show_save_files_v1` to request a folder for several
named destinations. It preserves native basename bytes and the URI order
returned by the portal.

Use `plainroot_toolkit_window_show_file_chooser_v2` when the request needs typed
glob or MIME filters, an initial filter, or portal choices such as “show hidden
files.” Its callback returns the selected filter, choice values, and the
portal's writable status when supplied. The v1 options structure and callback
remain unchanged. Callback response data is borrowed until the callback
returns.

The toolkit asks the portal to parent the chooser to the window using an
optional `xdg-foreign` handle. If the compositor lacks that protocol, or the
handle has not arrived yet, the request still proceeds without a parent.
Portal backends can pass a `wayland:<xdg-foreign-v2-handle>` when creating a
toolkit window. The Wayland layer imports it for transient parenting and, when
`xdg-dialog-v1` is supported, can send a modal presentation hint. That protocol
does not guarantee parent-event filtering, so this API does not claim hard
input modality across processes. Unsupported parent identifier schemes are
ignored and the child opens unparented. If Wayland reports that an imported
parent handle was destroyed or invalidated, the child receives the ordinary
window-close callback.
Consumers can cancel an active request explicitly. Portal response 1 (user
cancelled) and response 2 (interaction ended another way, such as Escape or
closing the chooser) complete with `FILE_CHOOSER_CANCELLED` when there is no
portal error. Portal errors and other unsupported response codes complete
with `FILE_CHOOSER_FAILED`. Destroying the toolkit window closes its request
without invoking the callback.

Every accepted selection includes its portal URI. `local_path_bytes` is also
provided when that URI maps to a local native path; it is absent for remote or
otherwise non-local URIs. Selection strings, paths, and the optional error
message are borrowed only until the completion callback returns. Consumers
that support non-local locations must handle the URI themselves. The editor
currently accepts local paths only and leaves the active document unchanged
when a selected URI has no local path.

## UI and render profiling

Set `PLAINROOT_PROFILE_RENDER=1` to log toolkit event-loop, layout, command
emission, comparison, submit, and render timings, plus text-shaping and Vulkan
preparation timings. Reports include sample counts, averages, maxima, emitted
command counts, and allocated intermediate-layer memory. These are CPU-side
wall-clock durations; the event-loop measurement includes its Wayland wait.
They do not measure GPU execution time.

Toolkit windows use FIFO presentation by default. For a renderer A/B profile,
set `PLAINROOT_PROFILE_RENDER_STAGES=1` and
`PLAINROOT_PROFILE_RENDER_PRESENT_MODE=mailbox` to request MAILBOX when the
surface allows it. The renderer logs the actual mode and swapchain image count;
otherwise it falls back to FIFO. Compare action-to-presented-frame samples on
the same compositor and workload before changing the default.

Pass `--profile-quiet` to the showcase to disable its Lua file watcher, system
information poller, and sample task while profiling. The determinate
progress example reports completed, verified data-copy batches. For example:

```sh
PLAINROOT_PROFILE_RENDER=1 just run-showcase --profile-quiet --page markdown
```

`--page markdown` opens the large Markdown document directly so its layout and
render costs can be profiled without navigating the showcase. The options are
for profiling reproducible idle and page-render costs; they do not change the
default showcase behavior.

Use `--page feedback` to open the Showcase's Progress & feedback page directly
when inspecting inline status, snackbars, or task progress.
Use `--page app-bar` to open the app-bar action and menu examples directly.

## Same-application modal windows

Use `plainroot_toolkit_window_create_modal_dialog_v1` to open a separate
toplevel above its parent. Pass a live ordinary window or dialog and a distinct
UI context for each window in the chain. A parent can have one modal child.
Only the deepest dialog receives input in its chain. Other application windows
continue receiving input. The toolkit sets the standard Wayland transient
parent before the first surface commit and adds the compositor's modal hint
when supported.

When the dialog receives keyboard focus, its first focusable control receives
focus unless the application already selected a control. Unhandled Escape
calls its normal close callback, which can veto dismissal. Closing the dialog
restores focus to the invoking control if it still exists. Closing or destroying
a parent closes its descendants. As with ordinary closed windows, their
handles remain application-owned until explicitly destroyed or application
shutdown. For alerts and sheets rendered in the existing window, use the
in-window modal APIs.

## Application About dialog

Register application name and version once with
`plainroot_toolkit_application_set_about_info_v1`. Optional summary, copyright,
credit entries, and straight-alpha RGBA8 logo pixels are copied into the
application. Text is validated as UTF-8 and bounded by the public `ABOUT_MAX_*`
constants; logo rows are normalized to packed pixels and limited to 2048 by
2048. A failed registration leaves the previous metadata intact.

Call `plainroot_toolkit_window_show_about_dialog_v1` with localized dialog
labels and the resolved text direction. The toolkit composes the app name,
version, summary, copyright, credits, and optional logo in a responsive modal.
The body scrolls when it exceeds the available height. The logo uploads on the
first About open for each window, then remains cached with that window's
renderer. Escape, backdrop dismissal, the localized Close action, and focus
restoration are handled by the modal lifecycle.

The metadata registration strings and dialog labels are copied synchronously;
consumers may release their temporary buffers after each call. The application
and window APIs must be called on the toolkit's owner thread. Each consumer
provides localized `title_utf8`, `version_label_utf8`, `credits_heading_utf8`,
and `close_action_utf8` values so the toolkit does not impose a UI language.

The toolkit resolves an ordered system font set through Fontconfig using an
optional family and active language tag. An optional font file can be placed
first in the set while retaining system faces for fallback.
`plainroot_toolkit_font_set_*` exposes copied font faces without exposing
Fontconfig types. Pass that set to
`plainroot_toolkit_ui_context_create_with_fonts_v1`; the UI context copies the
faces, and `plainroot-render` chooses fallback faces by script and glyph
coverage. Only TrueType and OpenType files (`.ttf`, `.ttc`, `.otf`, `.otc`)
supported by HarfBuzz are passed through; other Fontconfig results are skipped.
The font set can then be destroyed.

Toolkit 0.22.16 can resolve one bold, italic, or bold-italic font set on
demand with `plainroot_toolkit_ui_context_load_emphasis_v1`. An existing
context can initialize an unused emphasis style. The UI reshapes spans
using that style at the next layout.

## Optional declarative Lua views

The optional `plainroot-toolkit-lua` library loads data-only Lua view documents
through `plainroot-config` and creates ordinary `plainroot-ui` widgets. It is a
separate Meson/pkg-config target; native applications do not gain a Lua
dependency unless they use this adapter. Enable it with `-Dtoolkit_lua=enabled`
or leave the default `auto` setting to build it when `plainroot-config` and
`plainroot-validation` are available.

The view format supports `column`, `row`, `slot`, `adaptive_grid`, `responsive_view`,
`padding`, `scroll`, `horizontal_scroll`, `scroll_area`, `card`, `callout`,
`divider`, `label`, `paragraph`, `form_field`,
`text_field`, `switch`, `checkbox`, `slider`,
`number_stepper`, `button`, model-backed `table`, and `repeat` nodes. A view
can define named, parameterized components under `components` and use them as
`{ type = "component", name = "...", parameters = { ... } }` nodes. Each
definition is local to the document and has a `root` node and a `parameters`
object containing default values; `{ param = "name" }` in the
component root reads a parameter. Calls override defaults by name. Parameters
are literal strings, numbers, booleans, or localized text records. Components
expand to native widgets during validation; unknown parameters, invalid
expansions, and recursive components are rejected under the same depth and
node limits as the main view.

Toolkit Lua 0.9.1 adds `card` and `checkbox`. A card takes ordered children
and a `variant` of `filled`, `outlined`, or `elevated`. The default is
`filled`. A checkbox takes localized `text`, a boolean `checked` default,
and a `binding` ID. A checkbox and a switch may share the same boolean
binding when their defaults agree.

Toolkit Lua 0.9.2 adds `callout` and `divider`. A callout takes ordered
children and a semantic `tone` of `info`, `success`, `warning`, or `error`.
The default is `info`. A divider takes a horizontal or vertical
`orientation`, with horizontal as the default.

Toolkit Lua 0.9.3 adds `horizontal_scroll` and the two-axis `scroll_area`.
Each scroll area takes a single child. The scroll types accept a preferred
`viewport_width`, and `scroll` and `scroll_area` also accept
`viewport_height`. Set both `content_width` and `content_height` to give
a two-axis area an exact child size. Dimensions are whole logical units in
the range 0–4096. Zero uses automatic sizing. Horizontal and two-axis
areas accept a localized `accessible_name` and expose keyboard navigation
when content overflows.

Toolkit Lua 0.9.4 adds `grid`, `wrap`, and `adaptive_box`. All three take
ordered children. A grid has 1–12 equal-width `columns` and places children
in row order. A wrap starts a new row when the next child would exceed its
width. Set horizontal `spacing` and vertical `row_spacing` independently
in a grid or wrap. An adaptive box arranges the same children vertically
below its `breakpoint` and horizontally at or above it. The breakpoint
accepts 240–3840 logical units and defaults to 600. Spacing accepts 0–256
logical units and defaults to 12. A grid defaults to three columns.

Toolkit Lua 0.9.5 lets an `adaptive_box` choose `compact_axis` and
`expanded_axis` independently. Each accepts `horizontal` or `vertical`.
An `alignment` takes one child and accepts `horizontal` and `vertical`
values of `stretch`, `start`, `center`, or `end`. Both default to
`stretch`. A `centered_row` takes up to three children in logical start,
center, and end order. Use an empty column for an unused position before a
populated one. An `overlay` shares the same bounds among its children and
paints them in order, with the last child in front.

Toolkit Lua 0.9.6 adds `toolbar` and `split_pane`. The toolbar takes a
localized `accessible_name` and ordered children. Its `last_item` is
`flow` by default. Choose `end` to align the last child to the logical
end. A split pane takes two children in order. Its optional `axis` is
`horizontal` by default. The `first_percent` accepts 0–100 and defaults
to 50. The two minimums, `first_minimum` and `second_minimum`, default
to zero and accept up to 4096 logical units. The `divider_size` accepts
1–64 logical units and defaults to 8.

Toolkit Lua 0.9.7 adds `tabs` and `tab`. A tab group takes ordered tab
children, an optional localized `accessible_name`, and a zero-based
`initial_index` that defaults to the first page. Each tab takes a localized
`label` and one content child. Inactive pages retain their widget state.

Toolkit Lua 0.9.8 adds a `view_switcher` with ordered pages, a unique
`page_binding`, an optional `accessible_name`, and a zero-based
`initial_index`. Native hosts read or select its index through
`plainroot_toolkit_lua_view_get_active_page_v1` and
`plainroot_toolkit_lua_view_select_page_v1`. The `transition` field is
`instant` by default. Choose `crossfade` for a 200 ms transition that
honors the theme's reduced-motion setting.

Toolkit Lua 0.9.9 adds a `disclosure` with a localized `label`, ordered
`children`, a `flex` weight, and a boolean `expanded` that defaults to
false. The optional zero-based `header_action_index` selects one button
child. The button stays visible at the trailing end of the header when
the body is collapsed.

Toolkit Lua 0.9.10 adds `radio_group`, `list_box`, and `button_group`.
Each takes a localized `accessible_name`, a numeric `binding`, an
initial `value`, and 1–64 ordered `options` with localized labels and
unique signed 32-bit values. Radio groups and list boxes also accept
`spacing`. The numeric binding API selects options by value, and native
keyboard changes notify the host through the existing numeric callback.

Toolkit Lua 0.9.11 adds `search_field` and `password_field`. Both take a
localized `accessible_name`, optional `placeholder`, a string `binding`,
an optional `max_bytes`, and a named `submit_action` for Enter. The submit
callback receives the command ID. The host can read the current text via the
binding. Search takes an authored `value`. Passwords start empty and use an
exclusive local binding. The view rejects password defaults, external state
keys, and aliasing a password binding to a visible text widget.

Toolkit Lua 0.9.12 adds `code_block` for selectable, unwrapped source. Set
`text` to a UTF-8 string and `accessible_name` to a localized caption. The
optional `visible_lines` accepts 1–100, `viewport_width` accepts 0–4096
logical units (zero uses the native default), and `flex` participates in parent
layout. The view copies the source text literally and exposes no binding.

Toolkit Lua 0.9.13 adds `progress_indicator`. Set `binding` to a unique
identifier, `accessible_name` to a localized caption, and `value` to a finite
fraction from 0 through 1. Optional `shape` is `linear` (the default) or
`circular`, and `indeterminate` starts the indicator in a busy state. The
host retrieves the native widget with
`plainroot_toolkit_lua_view_get_progress_indicator_v1` and publishes progress
through the UI API. Reacquire the widget after reload, which restores the
authored defaults.

Toolkit Lua 0.9.14 accepts an optional `tooltip` on buttons, switches, and
checkboxes. Its `text` can stand alone or serve as a title when
`supporting_text` is supplied. Buttons also accept a `badge` with a required
`description` and an optional short `label`. A description alone creates a
dot. All four text fields can use localized message records. The native UI
presents tooltips and uses the badge description for accessibility when both
properties are present.

Toolkit Lua 0.9.15 adds `icon_button`, `toggle_icon_button`, `fab`, and
`extended_fab`. Use localized `text` for the accessible caption. On an
extended FAB the caption is also the visible label. `icon` uses a stable
bundled UI icon name and is optional on an extended FAB. `fab` accepts
`size = "standard"` or `size = "large"`. Action buttons dispatch the usual
named command or route. A toggle icon button uses a boolean `binding` and
an initial `checked` state. All four accept tooltips and badges.

Toolkit Lua 0.9.16 accepts an optional bundled `icon` on each
`button_group` option. The icon appears before the localized label in
reading order. Selection still uses the signed integer option value.

Toolkit Lua 0.9.17 adds `split_button`. Supply localized `text` with
distinct `action` and `secondary_action` IDs. If the host registers typed
actions, register both IDs with zero arguments. The primary command uses
Enter or Space. Down and the trailing segment invoke the secondary command.
The host can use that command to open an options menu. The control accepts
the button styles, tooltips and badges.

Toolkit Lua 0.9.18 accepts `max_bytes` on a single-line `text_field`.
This uses the same native input limit as `text_area`, including when the
control is the local string input in a `form_field`.

Toolkit Lua 0.9.19 adds `pagination` and `carousel`. Supply a unique
`page_binding`, localized `accessible_name`, `previous_label`, and
`next_label`. Pagination accepts `page_count` and an optional zero-based
`page_index`. Carousel uses the ordered `children` as slides and accepts
an optional `initial_index`. Retrieve a borrowed native widget with
`plainroot_toolkit_lua_view_get_paged_widget_v1` and register an observer
with `plainroot_ui_paged_widget_set_changed_v1`. Reacquire the widget and
register again after reload.

Toolkit Lua 0.9.20 adds `assist_chip`, `filter_chip`, `suggestion_chip`,
and `input_chip`. All four accept localized `text`, optional
`accessible_name`, `tooltip`, `badge`, and `flex`. Filters use `binding`
and an initial boolean `checked`. Set `show_selection_indicator = false`
to hide their checkmark. The other chips use a named `action` or registered
`destination`. Input-chip activation requests removal through that command.
The host owns the model update.

Toolkit Lua 0.9.21 adds `date_picker` and `time_picker`. Both require a
unique `binding`, a localized `accessible_name`, and an initial `value`
within optional inclusive `minimum` and `maximum` limits. A date picker
uses Gregorian civil dates in `YYYY-MM-DD` form. It accepts an optional
`today` marker, `calendar` (`gregorian`, `islamic_civil`, or `hebrew`),
and `first_weekday` (Sunday 0 through Saturday 6). The UI locale supplies
calendar labels and the default first weekday.

A time picker uses `HH:MM` wall-clock values at minute precision.
`hour_cycle` defaults to 24 and accepts 12 or 24. `mode` defaults to
`dial` and also accepts `input`. Supply localized `dial_label` and
`input_label`. A 12-hour clock also requires `am_label` and `pm_label`.
The host owns timezone policy. Borrow either native control with
`plainroot_toolkit_lua_view_get_date_time_picker_v1`, and attach an observer
with `plainroot_ui_date_time_picker_set_changed_v1`. A successful reload
creates fresh controls with their authored initial values.

Toolkit Lua 0.9.22 adds standalone `link` and wrapped `rich_text` nodes.
A link takes localized `text` and an `action`. Rich text takes an ordered
`spans` array and may have a localized `accessible_name`. Each span has a
unique identifier `id`, localized `text`, and optional `style` and
`action`. Styles include `plain`, `bold`, `italic`, `bold_italic`,
`underline`, `strikethrough`, and `code`. A rich text control accepts up
to 32 spans and 4096 bytes of resolved text.

Each linked span is a keyboard stop. Enter dispatches its named host action
without arguments. The host owns destinations and link policy. Configure
emphasis fonts when the host uses bold or italic spans.

Toolkit Lua 0.9.23 adds `image` and standalone `icon` nodes. An image takes a
`resource` identifier, logical `width` and `height`, and an optional `fit`
of `contain` (default), `cover`, or `stretch`. An icon takes a bundled
`icon` name, optional logical `size` (default 24), and semantic `color`
(`on_surface`, `primary`, `secondary`, or `error`). Both take
`accessible_name` for informative artwork or `decorative = true` for
artwork that should be omitted from the accessibility tree.

Once the view is mounted, `plainroot_toolkit_lua_view_set_image_resource_v1`
updates all images with a given resource ID. Pass a renderer image handle
and positive source pixel dimensions. Pass handle zero to clear the artwork
while preserving its geometry. Keep borrowed handles available for every
frame that references them. Reapply values after reloading the view or
refreshing its collection rows so newly mounted images receive the artwork.

Toolkit Lua 0.9.24 adds native `list` and `list_item` nodes. A list accepts
only list items as direct children. An item accepts ordered content,
such as a label, an embedded column, and a trailing checkbox or button.
Set its `variant` to `one_line` (default), `two_line`, or `three_line` for
a minimum height of 56, 72, or 88 logical units. Both nodes accept a
localized `accessible_name`, `flex`, and style `classes`.
Embedded controls keep their regular keyboard and binding behavior.

Labels, text fields, and buttons can share a UTF-8 string binding. The native
host can update it, and user edits can notify the host through a callback.
Button `binding` updates its visible label in place while keeping its `action`
separate. Switches can share a boolean binding; the native host can read or
update it and receive user changes through a callback. Sliders and number
steppers can share a numeric binding when their initial value, range, and step
agree; host code can read and update the value or receive change notifications.
A bound label can omit its initial `text` when a text field owns the value.
Buttons dispatch named actions.

Lua documents may declare empty `slot` containers for native integrations:
`{ type = "slot", id = "graph_panel" }`. The host retrieves a borrowed
container by ID with `plainroot_toolkit_lua_view_get_slot_v1()` and attaches
native widgets through the regular UI child API. IDs must be unique across the
view and its dialog fragments; slots are not allowed inside repeated templates.
The view owns the resulting widget subtree, so handles that independently own
injected widgets must be destroyed before a successful reload or view
destruction. Slot pointers are invalidated by a successful reload.

`responsive_view` switches between complete alternative trees using the
available logical window size, recalculated during layout. Rules are checked
in source order; their width class, height class, and optional explicit bounds
are combined with AND. Width classes use compact `<600`, medium `600–<840`,
expanded `840–<1200`, large `1200–<1600`, and extra-large `>=1600`; height
classes use compact `<480`, medium `480–<900`, and expanded `>=900`. All values
are logical units. The first matching branch is active; otherwise the optional
`default` branch is used. Without a default, no branch is visible when no rule
matches. Inactive branch trees remain allocated, preserving their control
state. Reuse binding IDs and matching initial values across alternative copies
of the same field so changes stay synchronized.

The toolkit showcase stylesheet may also use the bounded width and height
`@media` subset documented by `plainroot-ui`. These rules use the same logical
window-size matcher as `responsive_view`; choose a responsive view for alternate
structure and media rules for visual changes. They respond to available window
content size, including resize, tiling, and orientation changes.
The stylesheet subset also accepts semantic Material 3 label `font-role`
tokens and opacity transitions. Opacity uses the shared UI transition system,
so theme motion scale and reduced-motion settings apply consistently. The
Showcase Styling page demonstrates responsive spacing, semantic type roles,
and hover opacity feedback.

```lua
{
  type = "responsive_view",
  default = { type = "column", children = { ... } }, -- medium fallback
  rules = {
    { when = { width_class = "compact" }, view = { type = "column", children = { ... } } },
    { when = { width_class = "expanded" }, view = { type = "row", children = { ... } } },
  },
}
```

Host action definitions can declare typed scalar arguments. A repeat template
reads an immutable host collection and can pass its declared fields to row
actions, for example:

```lua
{
  type = "repeat",
  collection = "tasks",
  spacing = 8,
  template = {
    type = "row",
    children = {
      { type = "label", text = { item = "title" } },
      {
        type = "button",
        text = "Remove",
        action = "tasks.remove",
        arguments = { task_id = { key = true } },
      },
    },
  },
}
```

Each collection declares a key type of text, signed integer, or unsigned integer;
every host item has a unique key of that type and fields matching the declared
collection schema. The toolkit copies and checks
collection snapshots before creating or replacing widgets. Limits are 16
collections, 32 fields and 256 items per collection, 128 bytes per text key,
4096 bytes per text field, 1 MiB aggregate snapshot data, 4 MiB of expanded
repeat data, and the view's expanded-node limit.
`plainroot_toolkit_lua_view_set_collection_v1` updates an already registered
collection without changing its schema. Updates preserve a row's widget
subtree and action bindings when its repeat location, stable key, template, and
all model fields are unchanged. Reordering keeps those row instances attached
to their keys. Changed items or templates replace the affected row, and a
failed update preserves the current tree. Focus stays on an unchanged row; for
a changed row it follows the same key when possible. Removing a focused row
moves focus to the next surviving row in the old order, then the previous row.
If no row survives, focus moves to the next focusable sibling after the repeat,
then the previous sibling; if neither exists, focus is cleared.

Toolkit Lua 0.10.0 supports editing fields in repeat templates. A row control
gets its initial value from its field. For example, a host model can declare
`done` as Boolean and `title` as text.

```lua
{
  type = "repeat", collection = "tasks",
  template = {
    type = "column", children = {
      { type = "checkbox", text = "Completed", binding = { item = "done" } },
      { type = "text_field", accessible_name = "Task title", binding = { item = "title" } },
      { type = "label", text = "Ready to archive", visible_when = { item = "done" } },
    },
  },
}
```

Set `row_edit` in the view options to receive the collection name, original
typed key, field name, and proposed scalar value. The callback receives
`user_data` and all strings are borrowed for that call. Copy the edit and
post the domain update to the toolkit application queue. Publishing a
collection snapshot accepts, adjusts, or reverses the local edit. Publication
and reload are silent. Pending edits are restored from the published model
when their row is rebuilt. Focus follows the same field and text selection
when its row survives replacement.

Text fields, search fields, and text areas edit text. Switches, checkboxes,
filter chips, and toggle icon buttons edit Booleans. Checkboxes can use
an empty visible label with a nonempty accessible name, including a name
bound to the row model. Sliders, number steppers,
and selection controls edit numeric fields and return the declared `f64`,
`i64`, or `u64` type. Integer range controls need integral limits and a
positive integer step within the exactly representable range of a double
(±9,007,199,254,740,991). Selection values must match a declared option. The
existing password field's exclusive local binding and dedicated form and
date/time picker APIs keep their view scope.

Use `visible_when = { item = "shown" }` and `enabled_when = { item = "editable" }`
to follow Boolean fields in the published row snapshot. The existing
`visible_state_key` and `enabled_state_key` also work inside a repeat for
application-wide preferences. Choose one source for each property.
The Todo example binds a completion checkbox directly to its task and hides
empty descriptions. [Todo example](examples/lua_todos/README.md)

A `table` renders selected text fields from one registered model collection
with localized headers and an accessible name. It updates along with that
collection and uses a horizontal scroll viewport when the columns exceed the
available window width. Toolkit Lua 0.9.25 accepts an optional `key_type` on
a table to require the collection's `text`, `i64`, or `u64` key type.

Toolkit 0.22.17 publishes the shared collection descriptors in
`plainroot/toolkit/model.h` for native views. Create a viewport with
`plainroot_toolkit_model_table_create_v1` and keep its borrowed table
pointer. Pass an ordered projection of text fields and a snapshot to
`plainroot_toolkit_model_table_set_collection_v1`. Both adapters use the
same snapshot and projection validation. Rejected snapshots preserve the
previous rows. Model values remain owned by the caller. Keyboard users can
focus an overflowing table's viewport and scroll across its columns with
Shift+Page Up or Shift+Page Down.

Toolkit 0.22.18 also exposes a native repeat controller in
`plainroot/toolkit/model.h`. Create it with a collection name, key type,
required fields, and row builder. Attach its detached box to the intended
parent. Publish a snapshot with
`plainroot_toolkit_model_repeat_set_collection_v1` after event dispatch
returns. The first successful snapshot establishes the full schema.

The row builder receives a decoded item and a detached box for the template
content. It can hand Toolkit an event-data lease that the controller releases
after destroying the row. Unchanged keys and fields retain their row widgets
across reorder. Focus follows the same row key after a content update. On
removal, focus moves to the next surviving row in the old order, then the
previous row, then a focusable sibling of the repeat. A rejected snapshot or
builder failure preserves the current tree and focus.

The UI context owns the repeat's widget subtree. Destroy the subtree or
its context before releasing the repeat controller. Keep the host callback
data live throughout that sequence. The native model fixture checks
reorder, checked state, keyed actions, rollback, focus fallback, and
row lease cleanup. [Native repeat test](tests/model_repeat_test.cpp)

Toolkit 0.22.19 accepts model collections with zero fields, so a repeat can
use the stable key as its only item data. Toolkit Lua 0.9.26 allows
`key_type` on `repeat` to match the declared collection key. It also adds
`row_selection` inside repeat templates. This node accepts localized
`text`, a Boolean `checked` value or `checked = { item = "selected" }`,
and a named action with typed arguments. Activate its checkbox to dispatch
the row action. A key argument uses `{ key = true }`. Selection changes
from the host arrive through the next collection snapshot.

Toolkit Lua 0.9.27 supports native `navigation_drawer` nodes. Set an
`accessible_name`, an initial integer `value`, and ordered `options`
with a localized `label`, a unique integer `value`, a named `action`
with no arguments, and an optional bundled `icon`. Set `compact = true`
for the labeled rail presentation. Arrow keys, Home, and End move focus.
Enter or Space selects the focused destination and dispatches its action.
Setting the initial selection during creation does not dispatch an action.

Toolkit Lua 0.9.28 adds native `app_bar` and `menu_button` nodes.
An `app_bar` takes a localized `title`, an optional `leading` action,
and up to two trailing `actions`. Each action has a unique positive
integer `id`, a localized `label`, a bundled `icon`, an optional
`enabled` Boolean, and either a named `action` or a `menu` list.
A standalone `menu_button` takes localized `text`, an optional bundled
`icon`, and its `items` list.

Menu lists accept a command `{ type = "item", label = ..., action = ... }`,
a `{ type = "separator" }`, or a `{ type = "submenu", label = ..., items = ... }`.
Commands and submenus accept an optional `enabled` Boolean. Lists have
up to 32 entries and up to three levels. Named command definitions take
no arguments. Empty menus yield disabled triggers. The native popup
handles focus and placement, and its trigger owns its lifetime. The
fixture checks keyboard activation, submenu dismissal, RTL, and reload
with an open popup. [Lua app bar and menus fixture](tests/lua_chrome.ui.lua)

Text can be a literal string or a `{ message = "...", context = "..." }`
record localized by a host callback. `classes` attaches CSS classes to the
native widget. Layout, theme, focus, accessibility roles, RTL behavior, and
input remain the responsibility of the shared UI widgets.

Bind a widget to app-owned `plainroot-state` with `state_key`, for example
`{ type = "switch", text = "Notifications", binding = "notifications",
state_key = "preferences.notifications", checked = false }`. `binding` links
widgets inside the document; `state_key` names the external source of truth.
Create the state schema and set each key before creating the view. Text fields
and labels require text keys, switches and checkboxes require boolean keys, and sliders or
number steppers require finite-double keys. Numeric values must fit the control
range and step. Pass the current toolkit application and state store in the
view options. The toolkit subscribes before reading the initial snapshot, so
updates are not lost between initial value loading and subscription. User
edits and native view setters commit to the store. Commits from worker threads
are applied to the view on the application thread. A store can be attached to
several views in one application, and only one application can own its wakeup
slot at a time. The application and state store must outlive each view.

External state is authoritative across view reloads. Local bindings retain the
existing behavior: clean values take new document defaults and compatible
dirty values carry over. `reset_binding` resets local values only; reset an
external binding by updating its state key.

The loader validates the complete document before creating widgets, applies
bounded tree depth and node counts, and uses the existing restricted Lua
configuration loader. The files are application UI code and should be treated
as trusted content. The adapter does not retain Lua callbacks or expose native
widget pointers to Lua. Host actions remain application-owned. The view handle
must outlive its widgets and is destroyed on the UI thread after event
dispatch stops and before its UI context is destroyed.

`form_field` groups a localized label and optional description with exactly
one local `text_field` draft. Its optional `rules` array uses the standalone
`plainroot-validation` library and accepts `required`, `nonblank`, `email`,
`length` (Unicode scalar bounds), `max_bytes`, and bounded RE2 `pattern`
rules. Every rule has a localized `message`. Rule definitions are data-only,
compiled while the document is validated, and rejected before replacing a live
view when malformed. Form drafts cannot bind directly to `plainroot-state`;
the host validates first, then decides whether to commit the value.
`plainroot_toolkit_lua_view_validate_v1` reports invalid user input with
`PLAINROOT_TOOLKIT_LUA_RESULT_OK` and `valid = 0`, while displaying the first
failing message per field. After the first validation call, edits refresh their
field's feedback. `plainroot_toolkit_lua_view_reset_validation_v1` clears the
feedback and turns off that automatic revalidation without changing drafts.
Each view creates a local `plainroot-state` form controller unless the host
supplies an app-owned one through `plainroot_toolkit_lua_view_options_v1`.
The view retains a supplied controller, whose field names must exactly match
the Lua form bindings. Hosts can acquire an immutable
`plainroot_state_form_snapshot` to inspect drafts, baseline values, touched and
dirty flags, validation state, and diagnostics. After a successful host save,
`plainroot_toolkit_lua_view_form_accept_v1` advances the baseline;
`plainroot_toolkit_lua_view_form_reset_v1` restores accepted values to the
widgets. Call `plainroot_toolkit_lua_view_refresh_form_v1` on the UI thread
after changing an app-owned controller directly. Successful hot reloads keep
the app-owned controller and its form state; compatible local drafts and
touched state retain their existing reload behavior. Failed reloads leave the
current controller and view intact.

The initial example is in [`examples/lua_ui/settings.ui.lua`](examples/lua_ui/settings.ui.lua),
with the embedding contract in [`examples/lua_ui/README.md`](examples/lua_ui/README.md).
Bindings support UTF-8 strings, booleans, and numbers. The host can explicitly
reload a view with `plainroot_toolkit_lua_view_reload_v1`; compatible dirty
local values, external state bindings, and registered host change callbacks
are retained. Clean local bindings take their new document defaults. A failed
reload leaves the current tree and subscriptions active. This is the reload
primitive for a
development file watcher; automatic watching is host-owned. Lua functions
remain data-only and are not executed as callbacks.

The application owns its windows. A window borrows its UI context, which must
remain alive until that window is destroyed. Create a window without a context
when startup work should overlap renderer setup, then attach the context with
`plainroot_toolkit_window_set_ui_context_v1` before `application_run`. Calls and
callbacks run on the thread that created the application. Destroy windows
after `application_run` returns; window destruction is rejected while the
event loop is active.
Worker threads can return results with `plainroot_toolkit_application_post_v1`;
posted callbacks run on the application thread. The application must outlive
all threads that may post tasks to it. Posting a task wakes the event loop.
The loop waits on Wayland input, posted work, and settings notifications; it
uses deadlines for key repeat and snackbar expiry, and ticks active animations
at roughly 60 Hz. A toplevel reporting `PLAINROOT_TOOLKIT_WINDOW_SUSPENDED`
pauses layout, animation ticks and drawing until the compositor resumes it.
Posted application work, input handling and snackbar expiration keep their
normal lifecycle. With no pending work or deadline the loop sleeps until the
next event.
Register `plainroot_toolkit_application_set_outputs_changed_callback_v1` to track monitor changes.
The application thread calls it once after a display-event batch that changed the outputs.
Read the refreshed list with `plainroot_toolkit_application_output_count_v1` and
`plainroot_toolkit_application_get_output_v1`. Output IDs are stable for the connection.
Toplevel and layer-window creation returns before the compositor configures the
surface. A toplevel starts Vulkan instance initialization asynchronously at
creation; its first configure prepares Wayland surfaces on the application
thread, and the render worker completes device and output resources. A ready
callback runs after renderer initialization and before the first frame.
Ordinary toplevels can request logical minimum and maximum sizes; zero limits
are unbounded and the compositor applies the requests. `content_max_width`
centers the UI tree inside a narrower logical content rectangle while the
window remains full size. The optional resize callback runs after the first
configure and on later logical width or height changes, before UI layout; its
state and content-bound snapshots are borrowed for the callback duration.
Register it before the window's first configure, including immediately after
creating a window while the event loop is running.

Configure/scale changes schedule target reconciliation before the next frame
submission. If the renderer is still waiting for old draw or presentation
fences, toolkit keeps the latest scene dirty and retries through the event
loop before submitting its new generation. A replacement target can commit
without waiting for the old target's compositor callback; an existing callback
request stays armed across retries. Scale/generation changes and explicit
`plainroot_toolkit_window_request_redraw()` calls schedule a frame even when
emitted UI commands compare equal. Ordinary input refreshes still skip frames
whose commands are unchanged. Graphics device loss remains a distinct fatal
result rather than a temporary rendering delay.

Layer windows can omit a UI context when they only need a rendered background.
They accept logical-unit margins in top/right/bottom/left order; callers using
the original v1 options size receive zero margins.
Applications can create additional windows while the event loop is active.
Window destruction is
available outside callbacks and after the event loop returns.

## Optional Canvas Lua drawing views

The optional `plainroot-toolkit-lua-canvas` library connects a
`plainroot-canvas-lua` script to the existing `plainroot-ui` custom-widget
render callback. It has its own Meson feature (`-Dtoolkit_lua_canvas=enabled`)
and can be built without enabling the declarative `plainroot-toolkit-lua`
adapter. Neither Lua integration adds Lua or Canvas dependencies to
`plainroot-toolkit` core.

Each render receives the widget bounds, active UI theme, monotonic time, frame
index, output scale, and caller-provided data snapshot. The adapter records
Canvas commands only into the UI's temporary command list, so existing widget,
scroll viewport, and ancestor clipping still apply. The host owns data updates,
source watching, invalidation, and renderer resources. An optional frame-provider
tail can expose named immutable Render text layouts and renderer-owned image
IDs; emitted commands retain text layouts, while the host keeps images alive
through their last submitted frame. Canvas does not load files, shape text, or
manage GPU resources. Source replacement is transactional: a failed load keeps
the current script active. Animated views can use
`plainroot_toolkit_window_set_animation_active_v1` to request deadline-paced
frames while visible, then let the toolkit return to an idle event wait when
paused or hidden.

When Canvas Lua is available, Meson builds
`plainroot-toolkit-canvas-demo`, a standalone static and animated view example.
Its responsive card layout stacks on narrow windows and places the views side
by side on wider windows. The static Lua view draws both host-provided text and
an image. The adapter test covers context values, theme and geometry, clipping,
transform and image forwarding, retained text-layout lifetime, successful and
failed replacement, provider errors, and callback teardown.

## Shared app bar and navigation actions

Toolkit 0.14 adds an MD3 small app bar with a 64-unit minimum height, title-large
typography, semantic surface color, and runtime actions. The existing
v1 creation API and its two-trailing-action policy remain supported. This limit
is Toolkit policy, not a claim that Material 3 mandates exactly two actions.
The bar uses semantic UI colors, shared spacing tokens, and the existing icon
buttons for hover, press, focus, disabled states, Enter/Space activation, and
localized tooltips. Leading/trailing placement follows layout direction;
semantic back arrows mirror through the UI icon implementation.

`plainroot_toolkit_app_bar_set_actions_v2` replaces an optional leading action
and up to two trailing actions together. Each v2 action has a unique nonzero
numeric ID, icon, copied accessible label, explicit enabled state, callback,
and borrowed user data. Invalid descriptors or widget construction failure
leave the visible bar unchanged. Replacement keeps focus when the same enabled
ID remains; removing or disabling the focused action clears its focus. Legacy
v1 actions initially receive IDs 1 and 2 in their supplied order.

Toolkit 0.22.20 exposes the borrowed action widget through
`plainroot_toolkit_app_bar_get_action_v1`. Use its stable ID to anchor a
menu. Fetch the widget again after replacing actions.
Toolkit 0.22.21 accepts the complete bundled UI icon catalog for app bar
actions and navigation host menus.

Toolkit 0.25 adds `plainroot_toolkit_app_bar_create_v2` for desktop headers.
The document title ellipsizes and keeps its full accessible name and tooltip.
The header can display a wordmark, a decorative image, and a secondary line for
a subtitle or status. Place persistent controls in the primary slot and
workspace commands in the toolbar slot. The toolbar shares the header surface
and moves to a lower row when the header is narrow or the commands need more
room. It stays mounted through reflow, preserving focus and menu anchors.

Supply detached controls from the same UI context. Use
`plainroot_toolkit_app_bar_set_toolbar_v1` to replace or detach a live toolbar.
Titles and secondary text are copied. Brand image IDs are borrowed renderer
resources. Keep the explicit command menu and action priorities in the
consumer. The App bar page in the Toolkit Showcase demonstrates the desktop
header and its anchored menu alongside the small AppBar.

For a navigation host, use:

- `plainroot_toolkit_navigation_host_set_navigation_action_v2` for the shared
  leading action, or pass null to clear it.
- `plainroot_toolkit_navigation_host_set_destination_actions_v2` for a page's
  trailing actions. Inactive destinations keep copied descriptors; selecting
  them updates the title, displayed page, and matching actions.

Use `plainroot_toolkit_navigation_host_set_global_menu_v1` and
`plainroot_toolkit_navigation_host_set_destination_menu_v1` to bind caller-owned
root menus as app-wide and page-specific app-bar actions. The global menu stays
available across destinations; each destination retains its own menu binding.
Menus share the two trailing slots with ordinary actions, so the host rejects
combinations that exceed its action limit. Menu triggers use copied accessible
names, and the UI menu provides keyboard traversal, Escape/outside dismissal,
and focus return. Both triggers and popup placement follow RTL direction.

Action IDs must not collide with the leading action within any destination.
Callbacks execute on the UI thread and may replace the current action set;
old button handles follow UI's deferred subtree destruction rules. Applications
own the menu/back behavior and navigation history. These APIs do not open the
host's drawer automatically. Call `window_request_redraw` after updates made
outside toolkit-dispatched UI callbacks. The standalone app-bar handle remains
an operations handle: its widgets stay context-owned, and callback user data
must remain alive while those widgets or stored destination actions exist.

The showcase opts into adaptive navigation: a modal START drawer below 600
logical units, a 192-unit labeled rail from 600 through 839, and a 256-unit
persistent drawer at 840 or wider. The compact menu action is toolkit-owned and
uses copied, consumer-localized open/close labels. It temporarily occupies the
leading slot; an application leading action is restored in wider layouts.
Without the adaptive API, the existing behavior remains a labeled rail below
600 and a persistent drawer at or above 600.

Configure adaptive navigation once per host, before or after attaching it to a
window. Opening the modal drawer requires an attached, configured window with
no other active modal. Escape, backdrop, close action, and destination selection
dismiss it. Programmatic close and window teardown are synchronous. Keyboard
arrows move focus through drawer destinations; Enter or Space activates the
focused destination. The selected page and its state survive responsive changes.
Each destination has its own scroll viewport, so switching pages does not
transfer the previous destination's scroll offset.

The showcase's Icons & buttons page changes its real top-bar actions at runtime:
an app-wide Application options menu remains available on every destination,
while the active page can show its own Page options menu or replace it with a
direct action. The page demonstrates both menus together, one enabled action,
a disabled page action, the global menu by itself, and Home/Back leading-action
replacement. The page information action opens a panel with guidance for the active
destination. The application menu opens the separate About dialog. Labels ship in
English, German, Italian, Russian, Arabic, and Hebrew.

Bottom and side sheets accept consumer-composed, detached UI containers. The
toolkit handles modal input, Escape and backdrop dismissal, animated dismissal,
focus restoration, and synchronous cleanup when a window closes. Side sheets
use logical inline-end placement and follow RTL automatically. A window can have
only one active dialog or sheet at a time.

Call `plainroot_toolkit_window_show_information_panel_v1` with a translated
title, description, and close label. The toolkit builds the scrollable panel,
moves it from the bottom to logical inline-end at 600 logical pixels, and
keeps keyboard focus inside it while the window resizes. The close button,
Escape, backdrop, and `plainroot_toolkit_window_dismiss_sheet_v1` return focus
to the invoking control.

Register shortcuts with stable action IDs and callbacks. Printable keys use
the active keyboard layout and lowercase Unicode key identity; named keys use
toolkit constants. Lock modifiers are ignored. UI controls receive key events
first, then active modal bindings, window bindings, and application bindings
are checked in order. A more specific scope shadows the same chord in broader
scopes. Bindings in one scope cannot share a chord. Replacing a scope's full
binding list is atomic and is suitable for applying an app-owned configuration
reload. Editable controls reserve Ctrl+C, Ctrl+X, and Ctrl+V for text editing.
The toolkit transfers UTF-8 text through the Wayland
data-device clipboard. A focused UI callback may return
`PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT` to consume a clipboard shortcut without
transferring the widget's current selection, for example when a virtual editor
selection extends beyond its visible text window.

Printable shortcuts normally run after focused text controls handle input.
Windows that intentionally use printable keys as direct commands can set
`PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE`; a matching key is then handled
before text insertion. Keep these bindings window-scoped and avoid them in
windows where users edit text. Repeated key events are consumed but only invoke
the action when `PLAINROOT_TOOLKIT_SHORTCUT_ALLOW_REPEAT` is also set.

```c
uint32_t key = 0;
uint32_t modifiers = 0;
plainroot_toolkit_shortcut_parse_v1("Ctrl+H", &key, &modifiers);

plainroot_toolkit_shortcut_v1 help = {0};
help.struct_size = sizeof(help);
help.action_id = "help";
help.description = "Show help";
help.key = key;
help.modifiers = modifiers;
help.callback = show_help;
plainroot_toolkit_application_set_shortcuts_v1(application, &help, 1);
```

Link the optional `plainroot-toolkit-shortcut-config` package and include
`<plainroot/toolkit/shortcut_config.h>` to use the shared Lua loader.
`-Dshortcut_config=enabled` requires the companion and its
`plainroot-config` dependency. The default `auto` builds it when that
dependency is available. Use `-Dshortcut_config=disabled` for a build without
the companion. Showcase requires it.

Pass configuration keys, default chords, and an apply callback to
`plainroot_toolkit_shortcut_config_reload_v1`. The callback receives parsed
chords in declaration order after the entire table passes validation. Use the
callback to replace the scope's bindings and then commit any app-owned
state, such as the chords displayed in Help. The application owns action IDs,
localized labels, and registration policy.

Showcase demonstrates this with Help, About, and Reload shortcuts. It loads
optional overrides from
`$XDG_CONFIG_HOME/plainroot/toolkit-showcase/shortcuts.lua` (falling back to
`~/.config/plainroot/toolkit-showcase/shortcuts.lua`) and keeps built-in defaults
when the file is absent. Copy `examples/showcase/shortcuts.lua` to that path, or
pass `--shortcut-config PATH`, then edit the Lua table and press the configured
reload chord to apply it. A malformed file leaves the current bindings active.

```lua
return {
  help = "F1",
  about = "Ctrl+Shift+A",
  reload = "Ctrl+Shift+R",
}
```

`plainroot_toolkit_shortcut_format_v1` reports the required byte count excluding
the terminating NUL; provide a buffer of at least `written + 1` bytes.

Register `plainroot_toolkit_window_set_ready_callback_v1` before starting the
event loop to create runtime images after the renderer initializes. Image
creation and updates copy straight-alpha RGBA8 pixels. Image IDs belong to that
window's renderer and can be passed to `plainroot_ui_image_create_v1`; decoding
files into pixels can use the separate `plainroot-image` library. Decode before
the event loop, then upload the returned RGBA data in the renderer-ready
callback. UI image widgets support contain, cover, and stretch fitting and
accept an accessible name.

The optional showcase in `examples/showcase` exercises toolkit application
bootstrap, windowing, input routing, rendering, and composition with
`plainroot-ui` widgets. Its responsive navigation host provides pages for Text
& forms, Choices, Range, Media, Markdown, System info, Styling, Icons & buttons,
Cards and chips, Menus & tooltips, Progress & feedback, Dialogs, Sheets, and
Date & time. It polls system metrics off the UI thread and applies
updates on the toolkit thread. The Range destination demonstrates continuous
and stepped sliders and a number stepper. The Media destination presents an
interactive playback mock with track-position, volume, and artwork controls;
it does not play audio. The showcase has no PipeWire, audio, or visualizer
dependency. Alerts in the showcase use the in-window overlay. The
foreign-parent window option is currently used for portal windows and does
not provide hard cross-process input modality.
Press F1 for the default Help binding. The Help dialog lists the active
chords, and the About action opens the toolkit-composed About view. The
showcase's app bar Info action opens the same About view.

The standalone todo-list example in `examples/todos` demonstrates state-backed
task creation and editing through a shared dialog, priorities, completion,
removal, and validated input.
Its task list can be searched by title or description and sorted by priority or
creation time in ascending or descending order. Each task shows its localized
local creation date and time. Run it with `just run-todos` from the desktop
workspace or use the build-tree executable shown below.

The standalone Lua todo example in `examples/lua_todos` exercises the same
host-owned collection boundary with a data-only `tasks.ui.lua` view. The native
host owns task IDs, add/edit/complete/remove commands, title and description
validation, and the bounded model projection. Task descriptions are optional,
multiline, and limited to 2,048 bytes. Tasks have Low, Medium, or High priority.
Search filters by title and description, ignoring ASCII letter case. Tasks show
their creation time in the local time zone and can be sorted by priority or
creation time, ascending or descending. It includes English-source, German,
Italian, Russian, Arabic, and Hebrew catalogs. Run it with `just run-lua-todos`; pass
`--ui FILE` to load another trusted view document. Tasks remain in memory.

Both Todo examples follow the Tasks v1.0 reference layout. See the
[component and contrast audit](examples/tasks-v1-audit.md).

## Touchpad gestures

Register a window observer with
`plainroot_toolkit_window_set_pointer_gesture_callback_v1()` to receive
compositor-recognized swipes and pinches on the application thread. Each
sequence begins on a window, reports incremental translation and clockwise
rotation, and ends or is cancelled. Pinch scale is relative to the beginning
of the gesture. Applications can preview zoom or navigation during updates,
commit it on end, and restore the initial state on cancellation. Opening a
modal interrupts the parent window’s gesture. The observer resumes with a new
gesture after the modal closes.

`plainroot_toolkit_application_has_pointer_gestures_v1()` reports current seat
support. A compositor may reserve some gestures for desktop navigation.

## Build from the project-family checkout

Build the dependencies, then configure this project against their uninstalled
Meson metadata so source changes do not require installation:

```sh
meson compile -C ../plainroot-render/build
meson compile -C ../plainroot-wayland/builddir
meson compile -C ../plainroot-gfx-vulkan/build
meson compile -C ../plainroot-system-info/builddir
meson setup ../plainroot-ui/builddir --prefix=/usr \
  -Dpkg_config_path="$(realpath ../plainroot-render/build/meson-uninstalled)"
meson compile -C ../plainroot-ui/builddir
meson setup builddir --prefix=/usr \
  -Dpkg_config_path="$(realpath ../plainroot-ui/builddir/meson-uninstalled),$(realpath ../plainroot-wayland/builddir/meson-uninstalled),$(realpath ../plainroot-gfx-vulkan/build/meson-uninstalled),$(realpath ../plainroot-render/build/meson-uninstalled),$(realpath ../plainroot-system-info/builddir/meson-uninstalled)"
meson compile -C builddir
```

To build and run the Wayland/Vulkan showcase after configuring the libraries:

```sh
meson configure builddir -Dbuild_showcase=true
meson compile -C builddir
./builddir/plainroot-toolkit-showcase
# Run the standalone todo list example:
./builddir/examples/todos/plainroot-toolkit-todos
# Run the Lua todo example when toolkit_lua is enabled:
./builddir/examples/lua_todos/plainroot-toolkit-lua-todos
# Run the Canvas Lua adapter example when toolkit_lua_canvas is available:
./builddir/plainroot-toolkit-canvas-demo
```

The showcase, todo examples, and Canvas demo are not installed. The showcase accepts an
alternate font file as its first argument. Its styling page reads
`examples/showcase/styles/showcase.css` at startup, so edits take effect on the
next launch without rebuilding. Set
`PLAINROOT_TOOLKIT_SHOWCASE_STYLESHEET` to load a stylesheet from another path.

Consumers can use the Meson/pkg-config `plainroot-toolkit` dependency and include
`<plainroot/toolkit/toolkit.h>`.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).

### Desktop tray items

Create a `plainroot_toolkit_tray_item` on the application thread with
`plainroot_toolkit_tray_item_create_v1()`. Supply an application ID, a
localized title, a theme icon name or RGBA image, and an activation callback.
Toolkit registers the item asynchronously and reconnects when the watcher
changes. The availability callback reports when a watcher with a live
tray host has accepted the item.

Applications that minimize to the tray can use
`PLAINROOT_TOOLKIT_APPLICATION_KEEP_ALIVE` and release the window with
`plainroot_toolkit_window_destroy()`. Retain the UI context and application
state, then recreate the window on activation or when the tray host becomes
unavailable. Check `plainroot_toolkit_tray_item_is_available_v1()` before
hiding the last window. Call `plainroot_toolkit_application_quit()` for the
normal exit action when using keep-alive, and destroy the tray item before
releasing its callback data.

## Linux accessibility

Toolkit windows participate in the desktop AT-SPI accessibility bus when the
session enables accessibility or a screen reader. The private adapter uses
ATK and atk-bridge from at-spi2-core 2.56 or newer and the toolkit's GLib
event loop. Desktop clients can read names, states, window-relative logical
bounds, editable text, caret and selection, and request widget actions.
Wayland does not supply absolute screen coordinates for ordinary toplevels.
Password fields expose an empty string and no selection offsets.
Once started, the process-wide AT-SPI adapter stays active until process exit.
Disabling session accessibility removes the window trees. Enabling
accessibility or a screen reader publishes the live windows again, including
after the accessibility service restarts. Live announcements are discarded
while session accessibility is disabled. Current widget text and state are
published when the tree returns.

The modal subtree replaces background controls during a dialog or sheet.
Detached popup menus and snackbars join the accessible window. Table headers
and cells, grouped inline links and calendar days are addressable children.
Time pickers and range controls expose scalar values. Give a custom widget a
localized accessible name and description and expose interactive operations
through its UI control semantics. Applications can enqueue status messages
with `plainroot_ui_context_announce_accessibility_v1` and request a redraw.
The active adapter consumes the context event queue after layout.

For an interoperability check, enable the desktop screen reader, start the
toolkit showcase, and navigate Text & forms. Orca announces the focused
multiline field, its current line, and checkbox state changes. An AT-SPI
inspector can query the selection in Unicode character offsets and invoke
the same checkbox action remotely.

Run `tests/run-atspi-restart.sh /path/to/plainroot-toolkit-showcase` to
verify enable/disable and accessibility service restart with headless Weston,
Vulkan, and a private AT-SPI session. Use a built Showcase with its normal
runtime library paths available.

## File previews

The optional `plainroot-toolkit-file-preview` package provides a selected-file
pane for the file chooser and file manager. It detects content on a worker,
fits image thumbnails within 256 × 192 pixels, and shows up to 16 KiB or 160
lines of UTF-8 text. Markdown uses the CommonMark viewer and source files use
the same syntax colors as fenced code. Binary files display a document icon
and a type description. Encoded images have a 16 MiB input limit.
The package builds with libavformat, libavcodec, libavutil and libswscale.
Local videos use those libraries to decode a frame near a random timestamp.
The worker reads at most 64 MiB and limits video demuxing and decoding work.
An unsupported or undecodable video uses the file-type fallback.

Use `plainroot/toolkit/file_preview.h` to create a pane, attach its widget, and
select a local path. The application supplies localized status labels and
associates its window when the renderer becomes ready. Clearing the selection
or closing the pane discards pending results.

The same package provides a file action menu in `plainroot/toolkit/file_actions.h`.
The consumer handles Open, supplies translated menu labels, and refreshes its
listing when a copy or a move to Trash completes. Copy publishes a Wayland
`text/uri-list` selection. Paste accepts local files and directories and
preserves symbolic links. Pasting into the source folder gives the copy a
numbered name. A conflict in another folder leaves the existing entry intact.
Open With lists associated applications first. Properties shows the file's
type, size, modification time, location, owner and permissions when available.
Delete first tries the volume's Trash. On a volume without Trash, a separate
confirmation permits permanent removal of the selected file, symlink or empty
directory.

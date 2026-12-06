# Tasks v1.0 component audit

The native and Lua Todo examples use the
[approved Tasks v1.0 visual references](https://github.com/LineageWorks/plainroot-art/tree/348701cfc7aaabdc88d156990f0fb33820e73dbc/design-system/applications/tasks/v1.0).
The reference SVGs document the layout and role assignments. The applications
use live Appearance theme roles and the existing Toolkit widget behavior.

| Component | Roles and interaction |
| --- | --- |
| Filled actions | Add task and Save task use primary and on-primary. The shared button supplies hover, pressed, focus, and disabled rendering. |
| Text action | Cancel uses primary text on the dialog surface. The logical-end action group puts Save last in reading order and wraps longer translations. |
| Icon actions | Edit and Remove use the bundled icons, localized accessible names, and matching tooltips. Enter and Space activate them. |
| Title field | Single-line input clips and scrolls with the caret. Moving focus into the editor starts here. |
| Search field | The search has a localized accessible name. Filtering keeps task identifiers and completion state intact. |
| Description field | The optional multiline field wraps and scrolls within the form. Empty descriptions are omitted from both task lists. |
| Dropdown | Sort and priority selectors have localized names and expose their selected values. The shared menu follows keyboard selection and stays within the available space. |
| Checkbox | The leading checkbox exposes the task title and checked state. Toggling keeps focus on the task control. |
| Form field | Fields retain their labels and existing host-owned validation. The description and priority remain separate controls. |
| Task row | Surface-container pairs with on-surface for titles and on-surface-variant for details. Actions sit at the logical end and move under the details as the row narrows. |
| Priority indicator | Low and Medium use secondary-container and on-secondary-container. High uses tertiary-container and on-tertiary-container. All three display their names. |
| Empty and filtered states | The localized result message distinguishes an empty collection from a search with zero matches. The heading reports pending and completed totals. |
| Validation feedback | The shared form field uses the error role for field diagnostics. Add and edit keep their current validation rules. |
| Modal | Add and edit share a scrollable form at up to 560 logical units. Escape cancels and returns keyboard focus to the opener. |
| Adaptive layout | The content width is capped at 960 logical units. The heading and Add action stack below 360 logical units of content width. Sort controls stack below 600. Leading and trailing placements mirror in Arabic and Hebrew. |

## Appearance contrast

The Appearance generator's Nord, Solarized, and a green wallpaper seed were
sampled in light and dark mode. The lowest measured contrast for the ordinary
priority pair was 7.24:1, and the high-priority pair was 7.20:1. The task surface
with on-surface and on-surface-variant measured at least 12.65:1 and 8.00:1
respectively. The sampled text-action and validation-error pairs on the dialog
surface passed 4.5:1. The focus role on the task surface passed 3:1. These are
measurements of the sampled generated themes.

The shared Toolkit controls retain their normal interaction states. The audit
covers the variants used by the examples. Independent visual measurements of
every disabled, hover, and pressed state are pending.

## Live coverage

Both apps passed the keyboard flow at the phone, tablet, and laptop reference
sizes and at a 320 × 320 output. The phone run covered English, German,
Russian, Arabic, and Hebrew. The other sizes covered English, Arabic, and
Hebrew. The flow checked the localized summary, Tab order, validation,
priority selection, completion focus, Escape returning to Edit, removal,
and mirrored positions. The four static previews imported into Designer.

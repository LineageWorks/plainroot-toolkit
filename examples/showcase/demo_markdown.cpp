#include "demo_markdown.hpp"

#include <lattice/ui/mdviewer.h>

#include <cstdio>
#include <string_view>

namespace showcase {
namespace {

constexpr std::string_view markdown = R"md(# Markdown text rendering

This page goes through **lattice-ui-mdviewer** and MD4C. It exercises ordinary
paragraph wrapping, *emphasis*, ~~strikethrough~~, `inline code`, and a [link](https://example.org/lattice).

## Unicode and wrapping

The quick brown fox jumps over the lazy dog. Καλημέρα κόσμε. שלום עולם. 日本語の表示も確認します。 Repeated text helps exercise line wrapping and glyph runs across several lines in the showcase window.

> A block quote uses the same text layout path as other rich text, with its own container and spacing.

## Lists and tasks

- First item with a longer description that should wrap naturally when the view is narrow.
- Second item
- [x] Completed task
- [ ] Pending task

1. Ordered item
2. Another item

## Code

```cpp
const char* message = "Markdown viewer";
render_text(message);
```

## Table

| Element | Expected rendering |
| --- | --- |
| Heading | Distinct text style |
| Link | Focusable and activatable |
| Code | Monospaced content |

---

> [!NOTE]
> This view is intended to make text layout paths easy to reproduce and inspect.
)md";

void set_error(std::string* error, std::string_view message) {
  if (error != nullptr) *error = message;
}

void link_activated(void*, const char* uri, uint32_t length) {
  std::fprintf(stderr, "lattice-toolkit-showcase: Markdown link: %.*s\n",
               static_cast<int>(length), uri);
}

} // namespace

bool append_markdown_view(lattice_ui_context* context,
                          lattice_ui_widget* parent, std::string* error) {
  constexpr std::string_view description_text =
      "Scroll through the sample and activate its link. This combines the "
      "parser, rich text, code, list, and table widgets.";
  auto* heading = lattice_ui_label_create_v1(
      context, "Markdown viewer", 15, LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
  auto* description = lattice_ui_label_create_v1(
      context, description_text.data(),
      static_cast<uint32_t>(description_text.size()),
      LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
  lattice_ui_widget* document = nullptr;
  lattice_ui_mdviewer_options_v1 options{};
  options.struct_size = sizeof(options);
  options.extensions = LATTICE_UI_MDVIEWER_TABLES |
                       LATTICE_UI_MDVIEWER_STRIKETHROUGH |
                       LATTICE_UI_MDVIEWER_TASK_LISTS |
                       LATTICE_UI_MDVIEWER_ADMONITIONS;
  options.block_spacing = 10.0F;
  options.code_viewport_width = 540.0F;
  options.code_visible_lines = 5;
  options.link_activated = link_activated;

  if (heading == nullptr || description == nullptr || parent == nullptr ||
      lattice_ui_mdviewer_create_v1(
          context, markdown.data(), static_cast<uint32_t>(markdown.size()),
          &options, &document) != LATTICE_UI_RESULT_OK ||
      document == nullptr ||
      lattice_ui_widget_add_child_v1(parent, heading) != LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_add_child_v1(parent, description) !=
          LATTICE_UI_RESULT_OK ||
      lattice_ui_widget_add_child_v1(parent, document) !=
          LATTICE_UI_RESULT_OK) {
    set_error(error, "unable to create the Markdown showcase view");
    return false;
  }
  return true;
}

} // namespace showcase

#include <plainroot/render/text.h>
#include <plainroot/toolkit/file_preview.h>
#include <glib.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;

void check(bool value, const char *message) {
  if (!value) throw std::runtime_error(message);
}

struct Fixture {
  std::filesystem::path dir;
  Fixture() {
    g_autofree char *name = g_dir_make_tmp("plainroot-preview-pane-XXXXXX", nullptr);
    check(name, "temporary directory");
    dir = name;
  }
  ~Fixture() { std::filesystem::remove_all(dir); }
  std::filesystem::path file(const char *name, std::string_view text) {
    auto path = dir / name;
    check(static_cast<bool>(std::ofstream(path, std::ios::binary).write(text.data(), text.size())),
          "write test document");
    return path;
  }
};

struct Frame {
  std::string text;
  std::set<std::array<float, 4>> colors;
  std::set<float> baselines;
};

Frame frame(plainroot_ui_context *context) {
  const plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 320, 240};
  std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  check(commands && plainroot_ui_context_layout_v1(context, &bounds) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_context_emit_v1(context, commands.get()) == PLAINROOT_UI_RESULT_OK,
        "render preview");
  Frame result;
  for (size_t i = 0; i < plainroot_render_command_list_v2_count(commands.get()); ++i) {
    plainroot_render_command_v2 cmd{};
    cmd.struct_size = sizeof(cmd);
    cmd.base.struct_size = sizeof(cmd.base);
    check(plainroot_render_command_list_v2_get(commands.get(), i, &cmd), "get render command");
    if (!cmd.layout) continue;
    uint32_t size = 0;
    auto *text = plainroot_render_text_layout_utf8(cmd.layout, &size);
    result.text.append(text, size);
    result.baselines.insert(cmd.base.y);
    const auto &c = cmd.base.color;
    result.colors.insert({c[0], c[1], c[2], c[3]});
  }
  return result;
}

Frame wait_for(plainroot_ui_context *context, const char *needle) {
  const auto deadline = Clock::now() + std::chrono::seconds(3);
  while (Clock::now() < deadline) {
    while (g_main_context_iteration(nullptr, false)) {}
    auto result = frame(context);
    if (result.text.find(needle) != std::string::npos) return result;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  throw std::runtime_error(std::string("missing preview text: ") + needle);
}
} // namespace

int main() {
  try {
    Fixture fixture;
    plainroot_toolkit_font_resolver_options_v1 font_options{};
    font_options.struct_size = sizeof(font_options);
    font_options.language = "he-IL";
    auto *fonts = plainroot_toolkit_font_set_create_v1(&font_options);
    plainroot_ui_context_options_v5 options{};
    options.struct_size = sizeof(options);
    options.base.struct_size = sizeof(options.base);
    options.base.base.struct_size = sizeof(options.base.base);
    options.base.base.base.struct_size = sizeof(options.base.base.base);
    auto &text = options.base.base.base.base;
    text.struct_size = sizeof(text);
    text.language = "he-IL";
    text.text_direction = PLAINROOT_UI_TEXT_RTL;
    std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)> context(
        plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &options), plainroot_ui_context_destroy);
    plainroot_toolkit_font_set_destroy(fonts);
    check(context != nullptr, "create preview context");
    auto *ctx = context.get();
    std::unique_ptr<plainroot_toolkit_file_preview, decltype(&plainroot_toolkit_file_preview_destroy_v1)>
        pane(plainroot_toolkit_file_preview_create_v1(ctx, "Preview", "Loading", "Unavailable",
                                                      "Truncated", "Empty"),
             plainroot_toolkit_file_preview_destroy_v1);
    auto *root = plainroot_ui_box_create_v1(ctx, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
    check(pane && plainroot_ui_widget_add_child_v1(root, plainroot_toolkit_file_preview_widget_v1(pane.get())) ==
                      PLAINROOT_UI_RESULT_OK &&
          plainroot_ui_context_set_root_v1(ctx, root) == PLAINROOT_UI_RESULT_OK, "attach preview");
    const auto markdown = fixture.file("readme.md", "# Heading.\n\n**Bold.**\n\nאבג.\n");
    const auto code = fixture.file("script.py", "def greet():\n    return \"world\"\n");
    const std::string plain_text = "English ends.\r\nאבג.\r\nSecond ends.\r\n**literal**";
    const auto plain = fixture.file("note.txt", plain_text);
    const auto select = [&](const std::filesystem::path &path) {
      plainroot_toolkit_file_preview_select_v1(pane.get(), path.c_str());
    };
    select(code);
    const auto highlighted = wait_for(ctx, "world");
    check(highlighted.colors.size() > 1, "use syntax colors for source");
    select(fixture.file("long.py",
        "result = first_parameter + second_parameter + third_parameter + final_parameter"));
    const auto wrapped = wait_for(ctx, "final_parameter");
    check(wrapped.baselines.size() > 1, "wrap a long source line in the preview");
    select(markdown);
    auto document = wait_for(ctx, "Bold.");
    check(document.text.find("Heading.") != document.text.npos,
          "English Markdown heading keeps its period at the end in an RTL interface");
    check(document.text.find('#') == document.text.npos && document.text.find('*') == document.text.npos,
          "render headings and emphasis");
    select(markdown);
    select(plain);
    const auto mixed = wait_for(ctx, "Second ends.");
    check(mixed.text.find("English ends.") != mixed.text.npos &&
              mixed.text.find("**literal**") != mixed.text.npos && mixed.baselines.size() >= 4,
          "plain text respects the content direction on either side of the Hebrew paragraph");
    std::ifstream original(plain, std::ios::binary);
    check(std::string(std::istreambuf_iterator<char>(original), {}) == plain_text,
          "preview preserves the file bytes and line endings");
    select(fixture.file("empty.txt", ""));
    wait_for(ctx, "Empty");
    select(fixture.dir / "missing");
    wait_for(ctx, "Unavailable");
    select(plain);
    plainroot_toolkit_file_preview_select_v1(pane.get(), nullptr);
    check(frame(ctx).text.empty(), "clearing selection removes stale content immediately");
    pane.reset();
    context.reset();
    // Deliver the outstanding completion after both UI objects have gone away.
    g_main_context_iteration(nullptr, true);
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}

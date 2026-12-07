#include <plainroot/toolkit/file_preview.h>
#include <plainroot/ui/mdviewer.h>

#include "preview_data.hpp"

#include <gio/gio.h>

#include <memory>
#include <new>
#include <string>
#include <utility>

namespace {
using namespace plainroot::toolkit::file_preview;
using Widget = plainroot_ui_widget;
constexpr float width = 288;
constexpr float height = 200;
constexpr float inset = 8;
constexpr float document_width = width - 2 * inset;

struct Pane : std::enable_shared_from_this<Pane> {
  plainroot_ui_context *context = nullptr;
  plainroot_toolkit_window *window = nullptr;
  Widget *viewport = nullptr;
  Widget *content = nullptr;
  std::string name, loading, unavailable, truncated, empty;
  plainroot_render_image_id image_id = 0;
  PreviewData data;
  std::string selected;
  uint64_t generation = 0;
  bool running = false;

  void clear_content() {
    if (content) {
      plainroot_ui_widget_remove_child_v1(viewport, content);
      plainroot_ui_widget_destroy_subtree_v1(content);
      content = nullptr;
    }
    plainroot_ui_scroll_area_set_offset_v1(viewport, 0, 0);
  }

  Widget *label(const std::string &value) {
    return plainroot_ui_label_create_v1(context, value.c_str(), value.size(),
                                       PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0);
  }

  void mount(Widget *widget) {
    clear_content();
    if (widget && plainroot_ui_widget_add_child_v1(viewport, widget) == PLAINROOT_UI_RESULT_OK)
      content = widget;
    if (window) plainroot_toolkit_window_request_redraw(window);
  }

  Widget *image_widget() {
    if (!window) return label(loading);
    const auto &image = data.image;
    plainroot_toolkit_image_data_v1 pixels{sizeof(pixels), image.width, image.height,
        static_cast<size_t>(image.width) * 4, image.rgba.data(), image.rgba.size()};
    const auto result = image_id == 0
        ? plainroot_toolkit_window_create_image_v1(window, &pixels, &image_id, nullptr, 0)
        : plainroot_toolkit_window_update_image_v1(window, image_id, &pixels, nullptr, 0);
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) return label(unavailable);
    return plainroot_ui_image_create_v1(context, image_id, image.width, image.height,
        width, height, PLAINROOT_UI_IMAGE_FIT_CONTAIN, name.c_str(), name.size(), 0);
  }

  Widget *document_widget() {
    const auto &text = data.text;
    if (text.empty()) return label(empty);
    if (data.kind == Kind::code)
      return plainroot_ui_mdviewer_code_block_create_v1(context, text.data(), text.size(),
          plainroot_source_language_id_v1(data.language), document_width, 0);
    if (data.kind == Kind::markdown) {
      plainroot_ui_mdviewer_options_v1 options{};
      options.struct_size = sizeof(options);
      options.extensions = PLAINROOT_UI_MDVIEWER_TABLES | PLAINROOT_UI_MDVIEWER_STRIKETHROUGH |
                           PLAINROOT_UI_MDVIEWER_TASK_LISTS |
                           PLAINROOT_UI_MDVIEWER_AUTO_PARAGRAPH_DIRECTION;
      options.code_viewport_width = document_width;
      Widget *document = nullptr;
      if (plainroot_ui_mdviewer_create_v1(context, text.data(), text.size(), &options,
                                          &document) == PLAINROOT_UI_RESULT_OK)
        return document;
    }
    auto *body = plainroot_ui_rich_text_create_v1(context, document_width, 0);
    if (!body) return nullptr;
    (void)plainroot_ui_widget_set_text_direction_v1(body, PLAINROOT_UI_TEXT_DIRECTION_AUTO);
    if (plainroot_ui_rich_text_append_v1(body, text.data(), text.size(),
            PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0, nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK)
      return nullptr;
    return body;
  }

  void render() {
    Widget *body = nullptr;
    switch (data.kind) {
    case Kind::image:
      body = image_widget();
      break;
    case Kind::binary: {
      auto *box = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
      auto *icon = plainroot_ui_icon_create_v2(context, PLAINROOT_UI_ICON_INSERT_DRIVE_FILE, 48,
          PLAINROOT_UI_COLOR_PRIMARY_V3, nullptr, 0, 1, 0);
      plainroot_ui_widget_add_child_v1(box, icon);
      plainroot_ui_widget_add_child_v1(box, label(data.type_description.empty() ? name : data.type_description));
      body = box;
      break;
    }
    case Kind::text:
    case Kind::markdown:
    case Kind::code:
      body = document_widget();
      if (body && data.truncated) {
        auto *stack = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 6, 0);
        plainroot_ui_widget_add_child_v1(stack, label(truncated));
        plainroot_ui_widget_add_child_v1(stack, body);
        body = stack;
      }
      break;
    case Kind::unavailable:
      break;
    }
    if (!body) body = label(unavailable);
    if (body && data.kind != Kind::image) {
      auto *padding = plainroot_ui_padding_create_v1(context, inset, inset, inset, inset, 0);
      if (padding && plainroot_ui_widget_add_child_v1(padding, body) == PLAINROOT_UI_RESULT_OK)
        body = padding;
    }
    mount(body);
  }

  struct Load {
    std::weak_ptr<Pane> pane;
    uint64_t generation;
    std::string path;
    PreviewData result;
  };

  static void loaded(GObject *, GAsyncResult *result, gpointer) {
    auto *load = static_cast<Load *>(g_task_get_task_data(G_TASK(result)));
    auto pane = load->pane.lock();
    if (!pane) return;
    pane->running = false;
    if (load->generation != pane->generation) {
      if (!pane->selected.empty()) pane->start();
      return;
    }
    pane->data = std::move(load->result);
    pane->render();
  }

  void start() {
    std::unique_ptr<Load> load;
    try {
      load = std::make_unique<Load>(Load{weak_from_this(), generation, selected, {}});
    } catch (const std::bad_alloc &) {
      mount(label(unavailable));
      return;
    }
    running = true;
    g_autoptr(GTask) task = g_task_new(nullptr, nullptr, loaded, nullptr);
    g_task_set_task_data(task, load.release(), [](gpointer data) { delete static_cast<Load *>(data); });
    g_task_run_in_thread(task, [](GTask *task, gpointer, gpointer data, GCancellable *) {
      auto &load = *static_cast<Load *>(data);
      try {
        load.result = load_preview(load.path.c_str());
      } catch (const std::exception &) {
        load.result = {};
      }
      g_task_return_boolean(task, true);
    });
  }

  void select(const char *path) {
    ++generation;
    data = {};
    try {
      selected.assign(path ? path : "");
    } catch (const std::bad_alloc &) {
      selected.clear();
      mount(label(unavailable));
      return;
    }
    mount(selected.empty() ? nullptr : label(loading));
    if (!selected.empty() && !running) start();
  }

  void detach_window() {
    if (image_id && window)
      plainroot_toolkit_window_destroy_image_v1(window, image_id, nullptr, 0);
    image_id = 0;
    window = nullptr;
  }
};
} // namespace

struct plainroot_toolkit_file_preview {
  std::shared_ptr<Pane> pane;
};

plainroot_toolkit_file_preview *plainroot_toolkit_file_preview_create_v1(
    plainroot_ui_context *context, const char *name, const char *loading, const char *unavailable,
    const char *truncated, const char *empty) {
  if (!context || !name || !*name || !loading || !unavailable || !truncated || !empty) return nullptr;
  try {
    auto handle = std::make_unique<plainroot_toolkit_file_preview>();
    auto &pane = handle->pane = std::make_shared<Pane>();
    pane->context = context;
    pane->name = name;
    pane->loading = loading;
    pane->unavailable = unavailable;
    pane->truncated = truncated;
    pane->empty = empty;
    pane->viewport = plainroot_ui_vertical_scroll_area_create_v1(context, width, height, 0);
    if (!pane->viewport) return nullptr;
    plainroot_ui_widget_set_accessible_name_v1(pane->viewport, name, pane->name.size());
    plainroot_ui_scroll_area_set_keyboard_navigation_v1(pane->viewport, 1);
    return handle.release();
  } catch (const std::bad_alloc &) {
    return nullptr;
  }
}

plainroot_ui_widget *plainroot_toolkit_file_preview_widget_v1(plainroot_toolkit_file_preview *handle) {
  return handle ? handle->pane->viewport : nullptr;
}

void plainroot_toolkit_file_preview_set_window_v1(plainroot_toolkit_file_preview *handle,
                                                   plainroot_toolkit_window *window) {
  if (!handle) return;
  auto &pane = *handle->pane;
  if (window != pane.window) {
    pane.detach_window();
    pane.window = window;
  }
  if (pane.data.kind == Kind::image) pane.render();
}

void plainroot_toolkit_file_preview_select_v1(plainroot_toolkit_file_preview *handle, const char *path) {
  if (handle) handle->pane->select(path);
}

void plainroot_toolkit_file_preview_destroy_v1(plainroot_toolkit_file_preview *handle) {
  if (!handle) return;
  plainroot_ui_widget_destroy_subtree_v1(handle->pane->viewport);
  handle->pane->detach_window();
  delete handle;
}

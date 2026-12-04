#include <plainroot/toolkit/tile_images.h>
#include "thumbnail.hpp"
#include <gio/gio.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace plainroot::toolkit::file_preview;
struct Tile {
  plainroot_ui_widget *widget;
  std::string path, type;
  bool preview;
};
struct Work {
  size_t index;
  std::string path, type;
  bool preview;
  std::shared_ptr<ImagePreview> image;
};
struct Collection : std::enable_shared_from_this<Collection> {
  plainroot_toolkit_window *window;
  plainroot_ui_widget *scroll;
  std::vector<Tile> tiles;
  std::vector<plainroot_render_image_id> free_ids;
  std::map<size_t,plainroot_render_image_id> visible;
  guint timer = 0;
  size_t generation = 0;
  bool loading = false;
  Collection(plainroot_toolkit_window *w, plainroot_ui_widget *s) : window(w), scroll(s) {}
  void recycle(size_t index, plainroot_render_image_id id) {
    if (id) {
      plainroot_ui_icon_button_set_image_v1(tiles[index].widget, 0, 0, 0);
      free_ids.push_back(id);
    }
  }
  void invalidate() {
    ++generation;
    for (auto [index,id] : visible) recycle(index, id);
    visible.clear();
  }
  void clear() {
    invalidate();
    tiles.clear();
  }
  ~Collection() {
    if (timer) g_source_remove(timer);
    clear();
    for (auto id : free_ids) plainroot_toolkit_window_destroy_image_v1(window, id, nullptr, 0);
  }
  struct Batch {
    std::weak_ptr<Collection> owner;
    size_t generation;
    std::vector<Work> jobs;
  };
  void scan() {
    if (loading || tiles.empty()) return;
    plainroot_ui_rect_v1 view{};
    view.struct_size = sizeof(view);
    plainroot_ui_widget_visual_bounds_v1(scroll, &view);
    if (view.height <= 0) return;
    auto bounds = [](const Tile &tile) {
      plainroot_ui_rect_v1 rect{};
      rect.struct_size = sizeof(rect);
      plainroot_ui_widget_visual_bounds_v1(tile.widget, &rect);
      return rect;
    };
    auto first = std::lower_bound(tiles.begin(), tiles.end(), view.y, [&](const Tile &tile, float top) {
      const auto r = bounds(tile);
      return r.y + r.height <= top;
    });
    auto first_index = static_cast<size_t>(first - tiles.begin());
    auto batch = std::make_unique<Batch>(Batch{weak_from_this(), generation, {}});
    size_t end = first_index;
    for (; end < tiles.size() && end - first_index < 128; ++end) {
      auto &tile = tiles[end];
      const auto r = bounds(tile);
      if (!r.height || r.y >= view.y + view.height) break;
      if (!visible.contains(end) && batch->jobs.size() < 12)
        batch->jobs.push_back({end, tile.path, tile.type, tile.preview, {}});
    }
    for (auto it = visible.begin(); it != visible.end();) {
      if (it->first < first_index || it->first >= end) {
        recycle(it->first, it->second);
        it = visible.erase(it);
      } else ++it;
    }
    if (batch->jobs.empty()) return;
    loading = true;
    g_autoptr(GTask) task = g_task_new(nullptr, nullptr, [](GObject *, GAsyncResult *result, gpointer) {
      auto &batch = *static_cast<Batch *>(g_task_get_task_data(G_TASK(result)));
      if (auto self = batch.owner.lock()) {
        self->loading = false;
        if (self->generation != batch.generation) return;
        for (auto &job : batch.jobs) self->apply(job);
        plainroot_toolkit_window_request_redraw(self->window);
      }
    }, nullptr);
    g_task_set_task_data(task, batch.release(), [](void *data) { delete static_cast<Batch *>(data); });
    g_task_run_in_thread(task, [](GTask *task, gpointer, gpointer data, GCancellable *) {
      std::map<std::string,std::shared_ptr<ImagePreview>> icons;
      for (auto &job : static_cast<Batch *>(data)->jobs) {
        if (job.type.empty()) {
          g_autofree char *type = g_content_type_guess(job.path.c_str(), nullptr, 0, nullptr);
          job.type = type ? type : "application/octet-stream";
        }
        if (job.preview && job.type.starts_with("image/")) job.image = std::make_shared<ImagePreview>(thumbnail(job.path.c_str()));
        if (!job.image || job.image->rgba.empty()) {
          auto [it, fresh] = icons.try_emplace(job.type);
          if (fresh) it->second = std::make_shared<ImagePreview>(mime_icon(job.type.c_str(), 48));
          job.image = it->second;
        }

      }
      g_task_return_boolean(task, true);
    });
  }
  void apply(Work &work) {
    auto &id = visible[work.index];
    if (!work.image || work.image->rgba.empty()) return;
    const auto &pixels = *work.image;
    plainroot_toolkit_image_data_v1 image{sizeof(image), pixels.width, pixels.height,
        size_t(pixels.width) * 4, pixels.rgba.data(), pixels.rgba.size()};
    if (!free_ids.empty()) {
      id = free_ids.back();
      if (plainroot_toolkit_window_update_image_v1(window, id, &image, nullptr, 0) != PLAINROOT_TOOLKIT_RESULT_OK) {
        id = 0;
        return;
      }
      free_ids.pop_back();
    } else if (plainroot_toolkit_window_create_image_v1(window, &image, &id, nullptr, 0) != PLAINROOT_TOOLKIT_RESULT_OK)
      return;
    plainroot_ui_icon_button_set_image_v1(tiles[work.index].widget, id, image.width, image.height);
  }
};
}
struct plainroot_toolkit_tile_images { std::shared_ptr<Collection> state; };
plainroot_toolkit_tile_images *plainroot_toolkit_tile_images_create_v1(plainroot_toolkit_window *window,
    plainroot_ui_widget *scroll) {
  if (!window || !scroll) return nullptr;
  try {
    auto state = std::make_shared<Collection>(window, scroll);
    state->timer = g_timeout_add(120, [](void *p) -> gboolean {
      static_cast<Collection *>(p)->scan();
      return G_SOURCE_CONTINUE;
    }, state.get());
    return new plainroot_toolkit_tile_images{std::move(state)};
  } catch (const std::bad_alloc &) { return nullptr; }
}
void plainroot_toolkit_tile_images_add_v1(plainroot_toolkit_tile_images *images, plainroot_ui_widget *tile,
    const char *path, const char *type, int thumbnails) {
  if (images && tile && path) {
    try { images->state->tiles.push_back({tile, path, type ? type : "", thumbnails != 0}); }
    catch (const std::bad_alloc &) {}
  }
}
void plainroot_toolkit_tile_images_invalidate_v1(plainroot_toolkit_tile_images *images) {
  if (images) images->state->invalidate();
}
void plainroot_toolkit_tile_images_clear_v1(plainroot_toolkit_tile_images *images) {
  if (images) images->state->clear();
}
void plainroot_toolkit_tile_images_destroy_v1(plainroot_toolkit_tile_images *images) { delete images; }

#include <plainroot/toolkit/directory_watch.h>
#include <plainroot/core/filesystem_watch.hpp>
#include <glib-unix.h>

#include <new>

struct plainroot_toolkit_directory_watch {
  plainroot::core::filesystem::Watcher watcher;
  GMainContext *context = g_main_context_ref_thread_default();
  GSource *input = nullptr;
  GSource *timer = nullptr;
  plainroot_toolkit_directory_changed_fn changed;
  void *user_data;
  bool unavailable = false;

  static void release(GSource *&source) {
    if (source) {
      g_source_destroy(source);
      g_source_unref(source);
      source = nullptr;
    }
  }
  ~plainroot_toolkit_directory_watch() {
    release(timer);
    release(input);
    g_main_context_unref(context);
  }

  static gboolean ready(gint, GIOCondition condition, gpointer data) {
    auto &self = *static_cast<plainroot_toolkit_directory_watch *>(data);
    size_t count = 0;
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL) ||
        self.watcher.dispatch([&self](const auto &event) {
          if (event.kind == PLAINROOT_CORE_FS_WATCH_ROOT_UNAVAILABLE) self.unavailable = true;
        }, 0, &count) != PLAINROOT_CORE_FS_OK) self.unavailable = true;
    if ((count || self.unavailable) && !self.timer) {
      self.timer = g_timeout_source_new(80);
      g_source_set_callback(self.timer, [](gpointer data) -> gboolean {
        auto &watch = *static_cast<plainroot_toolkit_directory_watch *>(data);
        release(watch.timer);
        watch.changed(watch.user_data, watch.unavailable);
        return G_SOURCE_REMOVE;
      }, data, nullptr);
      g_source_attach(self.timer, self.context);
    }
    return self.unavailable ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
  }
};

plainroot_toolkit_directory_watch *plainroot_toolkit_directory_watch_create_v1(
    const char *path, plainroot_toolkit_directory_changed_fn changed, void *user_data) {
  if (!path || !changed) return nullptr;
  auto *watch = new (std::nothrow) plainroot_toolkit_directory_watch;
  if (!watch) return nullptr;
  if (watch->watcher.watch_directory(path, watch->watcher) != PLAINROOT_CORE_FS_OK) {
    delete watch;
    return nullptr;
  }
  watch->changed = changed;
  watch->user_data = user_data;
  watch->input = g_unix_fd_source_new(watch->watcher.notification_fd(),
      static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL));
  g_source_set_callback(watch->input, G_SOURCE_FUNC(plainroot_toolkit_directory_watch::ready), watch, nullptr);
  g_source_attach(watch->input, watch->context);
  return watch;
}

void plainroot_toolkit_directory_watch_destroy_v1(plainroot_toolkit_directory_watch *watch) {
  delete watch;
}

#include <plainroot/toolkit/file_actions.h>
#include <plainroot/ui/style.h>
#include "file_copy.hpp"

#include <gio/gio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <array>
#include <cstddef>
#include <cerrno>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {
using Widget = plainroot_ui_widget;
enum Item { Open, OpenWith, Copy, Paste, Delete, Properties, NoApps, NoFiles, Type, Size, Modified, Location, Close, Owner, Permissions, PermanentDeletePrompt, Cancel, ChooseDefault, Cut, Rename, Count };
struct Actions : std::enable_shared_from_this<Actions> {
  plainroot_ui_context *context{};
  plainroot_toolkit_application *app{};
  plainroot_toolkit_window *window{};
  uint32_t direction = PLAINROOT_UI_TEXT_LTR;
  plainroot_toolkit_file_action_fn notify{};
  plainroot_toolkit_file_paste_fn paste_handler{};
  void *user{};
  std::array<std::string, Count> labels;
  Widget *menu{}, *anchor{};
  std::string path, directory, content_type;
  size_t generation{};
  std::string deletion_path;
  struct stat deletion_identity{};
  struct Entry {
    Actions *owner;
    Item item;
    GAppInfo *handler;
    ~Entry() { g_clear_object(&handler); }
  };
  std::vector<std::unique_ptr<Entry>> entries;

  void close() {
    ++generation;
    if (!deletion_path.empty() && window) {
      deletion_path.clear();
      plainroot_toolkit_window_dismiss_dialog_v1(window);
    }
    if (menu) {
      plainroot_ui_menu_set_open_v1(menu, 0);
      plainroot_ui_widget_destroy_subtree_v1(menu);
      menu = nullptr;
    }
    entries.clear();
    anchor = nullptr;
  }
  ~Actions() { close(); }
  void emit(uint32_t event, const char *file = nullptr, const char *message = nullptr) {
    if (notify) notify(user, event, file, message);
  }
  void item(Item action, const char *text, GAppInfo *handler = nullptr) {
    auto entry = std::make_unique<Entry>();
    entry->owner = this;
    entry->item = action;
    entry->handler = handler ? G_APP_INFO(g_object_ref(handler)) : nullptr;
    auto *widget = plainroot_ui_menu_item_create_v1(context, text, strlen(text), 0,
        [](void *opaque, Widget *) {
          auto *entry = static_cast<Entry *>(opaque);
          auto owner = entry->owner->shared_from_this();
          if (entry->handler) owner->launch(entry->handler, entry->item);
          else owner->activate(entry->item);
        }, entry.get());
    if (!widget || plainroot_ui_widget_add_child_v1(menu, widget) != PLAINROOT_UI_RESULT_OK) return;
    if ((action == Copy || action == Paste) && !app)
      plainroot_ui_widget_set_enabled_v1(widget, 0);
    entries.push_back(std::move(entry));
  }
  void show(Widget *source, const char *native, const char *cwd) {
    close();
    anchor = source;
    path = native ? native : "";
    directory = cwd;
    menu = plainroot_ui_menu_create_v1(context, anchor, 0);
    if (!menu) return;
    plainroot_ui_menu_set_click_through_v1(menu, 1);
    for (auto action : {Open, OpenWith, ChooseDefault, Rename, Cut, Copy, Paste, Delete, Properties}) {
      if (labels[action].empty()) continue;
      if (path.empty() && action != Paste) continue;
      item(action, labels[action].c_str());
    }
    plainroot_ui_menu_set_open_v1(menu, 1);
    emit(PLAINROOT_TOOLKIT_FILE_ACTION_REDRAW);
  }

  struct Request {
    std::weak_ptr<Actions> owner;
    size_t generation;
    Item item;
    std::string path, directory, uris;
  };
  Request *request(Item item) {
    return new Request{weak_from_this(), generation, item, path, directory, {}};
  }
  void launch(GAppInfo *handler, Item choice) {
    if (choice == ChooseDefault) {
      g_autoptr(GError) error = nullptr;
      if (content_type.empty() || !g_app_info_set_as_default_for_type(handler, content_type.c_str(), &error)) {
        emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, path.c_str(), error ? error->message : g_strerror(EINVAL));
        return;
      }
    }
    g_autoptr(GFile) target = g_file_new_for_path(path.c_str());
    g_autofree char *uri = g_file_get_uri(target);
    GList args{uri, nullptr, nullptr};
    g_app_info_launch_uris_async(handler, &args, nullptr, nullptr,
      [](GObject *app, GAsyncResult *result, gpointer data) {
        std::unique_ptr<Request> req(static_cast<Request *>(data));
        g_autoptr(GError) error = nullptr;
        if (!g_app_info_launch_uris_finish(G_APP_INFO(app), result, &error))
          if (auto self = req->owner.lock()) self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, req->path.c_str(), error->message);
      }, request(OpenWith));
  }
  void applications(const char *type, Item choice) {
    content_type = type ? type : "";
    GList *apps = type ? g_app_info_get_all_for_type(type) : nullptr;
    apps = g_list_concat(apps, g_app_info_get_all());
    auto *target = anchor;
    close();
    anchor = target;
    menu = plainroot_ui_menu_create_v1(context, anchor, 0);
    std::set<std::string> seen;
    for (GList *it = apps; it && menu; it = it->next) {
      auto *app = G_APP_INFO(it->data);
      const char *id = g_app_info_get_id(app);
      if (g_app_info_should_show(app) && (g_app_info_supports_uris(app) || g_app_info_supports_files(app)) &&
          seen.emplace(id ? id : g_app_info_get_display_name(app)).second)
        item(choice, g_app_info_get_display_name(app), app);
    }
    g_list_free_full(apps, g_object_unref);
    if (entries.empty()) emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, path.c_str(), labels[NoApps].c_str());
    else {
      plainroot_ui_menu_set_open_v1(menu, 1);
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_REDRAW);
    }
  }
  void properties(GFile *file, GFileInfo *info) {
    g_autofree char *location = g_file_get_parse_name(file);
    const char *type = g_file_info_get_content_type(info);
    g_autofree char *description = type ? g_content_type_get_description(type) : nullptr;
    g_autofree char *size = g_strdup_printf("%" G_GOFFSET_FORMAT " B", g_file_info_get_size(info));
    g_autoptr(GDateTime) when = g_file_info_get_modification_date_time(info);
    g_autoptr(GDateTime) local = when ? g_date_time_to_local(when) : nullptr;
    g_autofree char *date = local ? g_date_time_format(local, "%x %X") : nullptr;
    std::string message = g_file_info_get_display_name(info);
    auto field = [&](Item key, const char *value) {
      if (value && !labels[key].empty()) message += "\n" + labels[key] + "  " + value;
    };
    field(Type, description);
    if (g_file_info_get_file_type(info) != G_FILE_TYPE_DIRECTORY) field(Size, size);
    field(Modified, date);
    field(Location, location);
    field(Owner, g_file_info_get_attribute_string(info, G_FILE_ATTRIBUTE_OWNER_USER));
    if (g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_UNIX_MODE)) {
      g_autofree char *mode = g_strdup_printf("%04o",
          g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_UNIX_MODE) & 07777U);
      field(Permissions, mode);
    }
    plainroot_toolkit_dialog_options_v1 dialog{};
    dialog.struct_size = sizeof(dialog);
    dialog.title_utf8 = labels[Properties].c_str();
    dialog.title_length = labels[Properties].size();
    dialog.message_utf8 = message.c_str();
    dialog.message_length = message.size();
    dialog.primary_action_utf8 = labels[Close].c_str();
    dialog.primary_action_length = labels[Close].size();
    dialog.text_direction = direction;
    dialog.dismiss_on_escape = dialog.dismiss_on_backdrop = 1;
    if (window && plainroot_toolkit_window_show_alert_dialog_v1(window, &dialog) == PLAINROOT_TOOLKIT_RESULT_OK)
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_REDRAW);
    else
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, path.c_str(), message.c_str());
  }
  void query(GFile *file, Item item) {
    g_file_query_info_async(file, item == Properties
        ? "standard::display-name,standard::type,standard::content-type,standard::size,time::modified,owner::user,unix::mode"
        : "standard::content-type",
        item == Properties ? G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS : G_FILE_QUERY_INFO_NONE,
        G_PRIORITY_DEFAULT, nullptr, [](GObject *file, GAsyncResult *res, gpointer data) {
          std::unique_ptr<Request> req(static_cast<Request *>(data));
          g_autoptr(GError) error = nullptr;
          g_autoptr(GFileInfo) info = g_file_query_info_finish(G_FILE(file), res, &error);
          auto self = req->owner.lock();
          if (!self || self->generation != req->generation) return;
          if (!info) self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, req->path.c_str(), error->message);
          else if (req->item != Properties) self->applications(g_file_info_get_content_type(info), req->item);
          else self->properties(G_FILE(file), info);
        }, request(item));
  }
  void confirm_permanent_delete(const std::string &target) {
    struct stat identity{};
    if (lstat(target.c_str(), &identity) < 0) {
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, target.c_str(), g_strerror(errno));
      return;
    }
    g_autofree char *display = g_filename_display_name(target.c_str());
    const auto message = labels[PermanentDeletePrompt] + "\n" + display;
    plainroot_toolkit_dialog_options_v1 dialog{};
    dialog.struct_size = sizeof(dialog);
    dialog.title_utf8 = labels[Delete].c_str();
    dialog.title_length = labels[Delete].size();
    dialog.message_utf8 = message.c_str();
    dialog.message_length = message.size();
    // The toolkit places the secondary (cancel) action first in focus order.
    dialog.primary_action_utf8 = labels[Delete].c_str();
    dialog.primary_action_length = labels[Delete].size();
    dialog.secondary_action_utf8 = labels[Cancel].c_str();
    dialog.secondary_action_length = labels[Cancel].size();
    dialog.text_direction = direction;
    dialog.dismiss_on_escape = dialog.dismiss_on_backdrop = 1;
    dialog.user_data = this;
    dialog.dismissed = [](void *data, plainroot_toolkit_window *, plainroot_toolkit_dialog_dismiss_reason_v1) {
      static_cast<Actions *>(data)->deletion_path.clear();
    };
    dialog.primary_action = [](void *data, plainroot_toolkit_window *) {
      auto self = static_cast<Actions *>(data)->shared_from_this();
      const std::string selected = self->deletion_path;
      struct stat current{};
      if (selected.empty()) return;
      int error = 0;
      if (lstat(selected.c_str(), &current) < 0) error = errno;
      else if (current.st_dev != self->deletion_identity.st_dev ||
               current.st_ino != self->deletion_identity.st_ino) error = ESTALE;
      else if ((S_ISDIR(current.st_mode) ? rmdir(selected.c_str()) : unlink(selected.c_str())) < 0)
        error = errno;
      if (error) self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, selected.c_str(), g_strerror(error));
      else {
        g_autofree char *parent = g_path_get_dirname(selected.c_str());
        self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_CHANGED, parent);
      }
    };
    if (plainroot_toolkit_window_show_confirmation_dialog_v1(window, &dialog) == PLAINROOT_TOOLKIT_RESULT_OK) {
      deletion_identity = identity;
      deletion_path = target;
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_REDRAW);
    } else emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, target.c_str(), g_strerror(ENOTSUP));
  }
  void paste(const char *destination = nullptr) {
    char error[512]{};
    const char *uris = nullptr;
    size_t length = 0;
    if (plainroot_toolkit_application_get_clipboard_uri_list_v1(app, 300, &uris, &length, error, sizeof(error))
        != PLAINROOT_TOOLKIT_RESULT_OK || !length) {
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, nullptr, *error ? error : labels[NoFiles].c_str());
      return;
    }
    const std::string payload(uris, length);
    if (paste_handler) {
      const char *dest = destination ? destination :
          !path.empty() && g_file_test(path.c_str(), G_FILE_TEST_IS_DIR) ? path.c_str() : directory.c_str();
      if (paste_handler(user, dest, payload.c_str())) return;
    }
    auto *req = request(Paste);
    if (destination) { req->directory = destination; req->path.clear(); }
    req->uris = payload;
    g_autoptr(GTask) task = g_task_new(nullptr, nullptr, [](GObject *, GAsyncResult *result, gpointer) {
      auto *task = G_TASK(result);
      auto &req = *static_cast<Request *>(g_task_get_task_data(task));
      g_autoptr(GError) error = nullptr;
      g_task_propagate_boolean(task, &error);
      if (auto self = req.owner.lock()) {
        // A multi-file transfer can have completed earlier entries before a failure.
        self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_CHANGED, req.directory.c_str());
        if (error)
          self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, req.directory.c_str(), error->message);
      }
    }, nullptr);
    g_task_set_task_data(task, req, [](void *data) { delete static_cast<Request *>(data); });
    g_task_run_in_thread(task, [](GTask *task, gpointer, gpointer data, GCancellable *) {
      auto &req = *static_cast<Request *>(data);
      try {
        if (!req.path.empty() && g_file_test(req.path.c_str(), G_FILE_TEST_IS_DIR)) req.directory = req.path;
        GError *error = nullptr;
        if (plainroot::toolkit::file_actions::paste_files(req.uris.c_str(), req.directory.c_str(), &error))
          g_task_return_boolean(task, true);
        else g_task_return_error(task, error);
      } catch (const std::exception &e) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", e.what());
      }
    });
  }
  void activate(Item item) {
    if (item == Paste) { paste(); return; }
    if (path.empty()) return;
    if (item == Cut || item == Rename) {
      emit(item == Cut ? PLAINROOT_TOOLKIT_FILE_ACTION_CUT : PLAINROOT_TOOLKIT_FILE_ACTION_RENAME, path.c_str());
      return;
    }
    if (item == Open) {
      std::string selected = path;
      emit(PLAINROOT_TOOLKIT_FILE_ACTION_OPEN, selected.c_str());
      return;
    }
    g_autoptr(GFile) file = g_file_new_for_path(path.c_str());
    if (item == Copy) {
      g_autofree char *uri = g_file_get_uri(file);
      const std::string data = std::string(uri) + "\r\n";
      char error[512]{};
      if (plainroot_toolkit_application_set_clipboard_uri_list_v1(app, data.c_str(), data.size(), error, sizeof(error))
          != PLAINROOT_TOOLKIT_RESULT_OK)
        emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, path.c_str(), error);
    } else if (item == Delete) {
      g_file_trash_async(file, G_PRIORITY_DEFAULT, nullptr, [](GObject *file, GAsyncResult *res, gpointer data) {
        std::unique_ptr<Request> req(static_cast<Request *>(data));
        g_autoptr(GError) error = nullptr;
        const bool ok = g_file_trash_finish(G_FILE(file), res, &error);
        if (auto self = req->owner.lock()) {
          g_autofree char *parent = g_path_get_dirname(req->path.c_str());
          if (ok) self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_CHANGED, parent);
          else if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED) &&
                   self->window && self->generation == req->generation &&
                   !self->labels[PermanentDeletePrompt].empty() && !self->labels[Cancel].empty())
            self->confirm_permanent_delete(req->path);
          else self->emit(PLAINROOT_TOOLKIT_FILE_ACTION_ERROR, req->path.c_str(), error->message);
        }
      }, request(item));
    } else query(file, item);
  }
};
}

struct plainroot_toolkit_file_actions { std::shared_ptr<Actions> state; };

plainroot_toolkit_file_actions *plainroot_toolkit_file_actions_create_v1(plainroot_ui_context *context,
    plainroot_toolkit_application *application, const plainroot_toolkit_file_action_labels_v1 *labels,
    plainroot_toolkit_file_action_fn callback, void *user_data) {
  if (!context || !labels || labels->struct_size < offsetof(plainroot_toolkit_file_action_labels_v1, owner) ||
      !callback) return nullptr;
  try {
    auto state = std::make_shared<Actions>();
    const char *strings[] = {labels->open, labels->open_with, labels->copy, labels->paste, labels->remove,
        labels->properties, labels->no_apps, labels->no_files, labels->type, labels->size, labels->modified,
        labels->location, labels->close};
    for (size_t i = 0; i < std::size(strings); ++i) {
      if (!strings[i]) return nullptr;
      state->labels[i] = strings[i];
    }
    if (labels->struct_size >= offsetof(plainroot_toolkit_file_action_labels_v1, permanent_delete_prompt)) {
      if (labels->owner) state->labels[Owner] = labels->owner;
      if (labels->permissions) state->labels[Permissions] = labels->permissions;
    }
    if (labels->struct_size >= offsetof(plainroot_toolkit_file_action_labels_v1, choose_default)) {
      if (labels->permanent_delete_prompt) state->labels[PermanentDeletePrompt] = labels->permanent_delete_prompt;
      if (labels->cancel) state->labels[Cancel] = labels->cancel;
    }
    if (labels->struct_size >= offsetof(plainroot_toolkit_file_action_labels_v1, cut) && labels->choose_default)
      state->labels[ChooseDefault] = labels->choose_default;
    if (labels->struct_size >= sizeof(*labels)) {
      if (labels->cut) state->labels[Cut] = labels->cut;
      if (labels->rename) state->labels[Rename] = labels->rename;
    }
    state->context = context;
    state->app = application;
    state->notify = callback;
    state->user = user_data;
    return new plainroot_toolkit_file_actions{std::move(state)};
  } catch (const std::bad_alloc &) { return nullptr; }
}
void plainroot_toolkit_file_actions_set_window_v1(plainroot_toolkit_file_actions *actions,
    plainroot_toolkit_window *window, uint32_t text_direction) {
  if (!actions) return;
  actions->state->window = window;
  actions->state->direction = text_direction;
}
void plainroot_toolkit_file_actions_show_v1(plainroot_toolkit_file_actions *actions, Widget *anchor,
    const char *path, const char *directory) {
  if (actions && anchor && directory) actions->state->show(anchor, path, directory);
}
void plainroot_toolkit_file_actions_set_paste_handler_v1(plainroot_toolkit_file_actions *actions,
    plainroot_toolkit_file_paste_fn handler) {
  if (actions) actions->state->paste_handler = handler;
}
void plainroot_toolkit_file_actions_paste_v1(plainroot_toolkit_file_actions *actions, const char *directory) {
  if (actions && actions->state->app && directory) actions->state->paste(directory);
}
void plainroot_toolkit_file_actions_properties_v1(plainroot_toolkit_file_actions *actions, const char *path) {
  if (!actions || !path) return;
  auto &state = *actions->state;
  state.close();
  state.path = path;
  g_autoptr(GFile) file = g_file_new_for_path(path);
  state.query(file, Properties);
}
void plainroot_toolkit_file_actions_close_v1(plainroot_toolkit_file_actions *actions) {
  if (actions) actions->state->close();
}
void plainroot_toolkit_file_actions_destroy_v1(plainroot_toolkit_file_actions *actions) {
  if (actions) { actions->state->close(); actions->state->notify = nullptr; delete actions; }
}

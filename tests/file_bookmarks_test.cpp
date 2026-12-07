#include <plainroot/toolkit/file_bookmarks.h>

#include <glib.h>
#include <glib/gstdio.h>

#include <string>
#include <vector>

namespace {

struct Bookmark {
  std::string uri, label, path;
};

void collect(void *data, const char *uri, const char *label, const char *path) {
  static_cast<std::vector<Bookmark> *>(data)->push_back({uri, label, path ? path : ""});
}

} // namespace

int main() {
  g_autofree char *config = g_dir_make_tmp("plainroot-bookmarks-XXXXXX", nullptr);
  g_assert_nonnull(config);
  g_assert_true(g_setenv("XDG_CONFIG_HOME", config, TRUE));
  std::vector<Bookmark> bookmarks;
  g_assert_true(plainroot_toolkit_visit_gtk_bookmarks_v1(collect, &bookmarks));
  g_assert_true(bookmarks.empty());

  g_autofree char *directory = g_build_filename(config, "gtk-3.0", nullptr);
  g_autofree char *file = g_build_filename(directory, "bookmarks", nullptr);
  g_assert_cmpint(g_mkdir(directory, 0700), ==, 0);
  const char source[] =
      "file:///tmp/Search%20folder/old/.. مرحبا café\r\n"
      "sftp://example.invalid/saved Remote project\n"
      "file://remote.invalid/tmp Not a local folder\n"
      "file:///tmp/invalid Invalid \xff\n"
      "\nfile://localhost/tmp/unnamed";
  g_assert_true(g_file_set_contents(file, source, sizeof(source) - 1, nullptr));
  g_assert_true(plainroot_toolkit_visit_gtk_bookmarks_v1(collect, &bookmarks));
  g_assert_cmpuint(bookmarks.size(), ==, 4);
  g_assert_cmpstr(bookmarks[0].uri.c_str(), ==, "file:///tmp/Search%20folder/old/..");
  g_assert_cmpstr(bookmarks[0].label.c_str(), ==, "مرحبا café");
  g_assert_cmpstr(bookmarks[0].path.c_str(), ==, "/tmp/Search folder");
  g_assert_cmpstr(bookmarks[1].uri.c_str(), ==, "sftp://example.invalid/saved");
  g_assert_cmpstr(bookmarks[1].label.c_str(), ==, "Remote project");
  g_assert_true(bookmarks[1].path.empty() && bookmarks[2].path.empty());
  g_assert_true(bookmarks[3].label.empty());
  g_assert_cmpstr(bookmarks[3].path.c_str(), ==, "/tmp/unnamed");
  g_autofree char *stored = nullptr;
  gsize size = 0;
  g_assert_true(g_file_get_contents(file, &stored, &size, nullptr));
  g_assert_cmpmem(stored, size, source, sizeof(source) - 1);

  const std::string too_large(1024 * 1024 + 1, 'x');
  g_assert_true(g_file_set_contents(file, too_large.data(), too_large.size(), nullptr));
  bookmarks.clear();
  g_assert_false(plainroot_toolkit_visit_gtk_bookmarks_v1(collect, &bookmarks));
  g_assert_true(bookmarks.empty());
  g_assert_cmpint(g_remove(file), ==, 0);
  g_assert_cmpint(g_rmdir(directory), ==, 0);
  g_assert_cmpint(g_rmdir(config), ==, 0);
}

#include <plainroot/toolkit/file_bookmarks.h>

#include <plainroot/core/filesystem.hpp>

#include <glib.h>

#include <string>
#include <string_view>

namespace {

constexpr uint64_t kMaximumBookmarkBytes = 1024U * 1024U;

void visit_bookmark(std::string_view line,
                    plainroot_toolkit_file_bookmark_fn_v1 visit, void *user_data) {
  if (line.ends_with('\r')) line.remove_suffix(1);
  if (line.empty() || !g_utf8_validate(line.data(), line.size(), nullptr))
    return;
  const auto separator = line.find(' ');
  if (separator == 0) return;
  const std::string uri(line.substr(0, separator));
  const std::string label(separator == line.npos ? std::string_view{}
                                                : line.substr(separator + 1));
  g_autofree char *hostname = nullptr;
  g_autofree char *filename = g_filename_from_uri(uri.c_str(), &hostname, nullptr);
  const bool local = !hostname || !*hostname ||
                     g_ascii_strcasecmp(hostname, "localhost") == 0;
  g_autofree char *native_path = local && filename && filename[0] == '/'
      ? g_canonicalize_filename(filename, nullptr) : nullptr;
  visit(user_data, uri.c_str(), label.c_str(), native_path);
}

} // namespace

int plainroot_toolkit_visit_gtk_bookmarks_v1(
    plainroot_toolkit_file_bookmark_fn_v1 visit, void *user_data) {
  if (!visit) return 0;
  try {
    const char *config = g_get_user_config_dir();
    if (!config || config[0] != '/') return 0;
    const std::string path = std::string(config) + "/gtk-3.0/bookmarks";
    plainroot::core::filesystem::Buffer contents;
    const auto result = plainroot::core::filesystem::read_bytes(
        path, contents, {.maximum_bytes = kMaximumBookmarkBytes});
    if (result == PLAINROOT_CORE_FS_NOT_FOUND) return 1;
    if (result != PLAINROOT_CORE_FS_OK) return 0;

    auto text = contents.text();
    while (!text.empty()) {
      const auto newline = text.find('\n');
      visit_bookmark(text.substr(0, newline), visit, user_data);
      if (newline == text.npos) break;
      text.remove_prefix(newline + 1);
    }
    return 1;
  } catch (...) {
    return 0;
  }
}

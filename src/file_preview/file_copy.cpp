#include "file_copy.hpp"

#include <cerrno>
#include <filesystem>
#include <string>
#include <vector>
#include <stdio.h>
#include <fcntl.h>

namespace plainroot::toolkit::file_actions {
namespace fs = std::filesystem;
namespace {
bool fail(int code, GError **error) {
  g_set_error_literal(error, G_IO_ERROR, g_io_error_from_errno(code), g_strerror(code));
  return false;
}

bool copy_entry(const fs::path &from, const fs::path &to, GError **error) {
  std::error_code ec;
  const auto type = fs::symlink_status(from, ec).type();
  if (ec) return fail(ec.value(), error);
  if (type == fs::file_type::directory) {
    if (!fs::create_directory(to, ec)) return fail(ec ? ec.value() : EEXIST, error);
    fs::directory_iterator it(from, ec), end;
    while (!ec && it != end) {
      const auto child = it->path();
      if (!copy_entry(child, to / child.filename(), error)) return false;
      it.increment(ec);
    }
    if (ec) return fail(ec.value(), error);
    // Apply the original mode only after writing children of read-only folders.
    const auto mode = fs::status(from, ec).permissions();
    if (ec) return fail(ec.value(), error);
    fs::permissions(to, mode, ec);
    return ec ? fail(ec.value(), error) : true;
  }
  if (type != fs::file_type::regular && type != fs::file_type::symlink)
    return fail(ENOTSUP, error);
  g_autoptr(GFile) source = g_file_new_for_path(from.c_str());
  g_autoptr(GFile) target = g_file_new_for_path(to.c_str());
  return g_file_copy(source, target, G_FILE_COPY_NOFOLLOW_SYMLINKS,
                     nullptr, nullptr, nullptr, error);
}

struct Staging {
  fs::path path;
  ~Staging() {
    std::error_code ec;
    fs::remove_all(path, ec);
    if (!ec) return;
    // A copied read-only folder can prevent cleanup after a later failure.
    fs::recursive_directory_iterator it(path, ec), end;
    while (!ec && it != end) {
      if (it->symlink_status(ec).type() == fs::file_type::directory)
        fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
      if (!ec) it.increment(ec);
    }
    fs::remove_all(path, ec);
  }
};

bool copy_one(const fs::path &from, const fs::path &directory, GError **error) {
  if (from.filename().empty() || from.filename() == "." || from.filename() == "..")
    return fail(EINVAL, error);
  std::error_code ec;
  const auto type = fs::symlink_status(from, ec).type();
  if (ec) return fail(ec.value(), error);
  if (type == fs::file_type::directory) {
    const auto source = fs::canonical(from, ec);
    if (ec) return fail(ec.value(), error);
    const auto relative = directory.lexically_relative(source);
    if (directory == source || (!relative.empty() && *relative.begin() != ".."))
      return fail(EINVAL, error);
  }
  const bool same_parent = fs::equivalent(from.parent_path(), directory, ec);
  if (ec) return fail(ec.value(), error);
  auto temporary = (directory / ".plainroot-paste-XXXXXX").string();
  if (!g_mkdtemp(temporary.data())) return fail(errno, error);
  Staging staging{temporary};
  const auto content = staging.path / "entry";
  if (!copy_entry(from, content, error)) return false;
  fs::path name = from.filename();
  for (unsigned number = 2;; ++number) {
    if (renameat2(AT_FDCWD, content.c_str(), AT_FDCWD, (directory / name).c_str(), RENAME_NOREPLACE) == 0)
      return true;
    if (errno != EEXIST || !same_parent) return fail(errno, error);
    const auto ext = type == fs::file_type::directory ? fs::path{} : from.extension();
    const auto stem = ext.empty() ? from.filename() : from.stem();
    name = stem.string() + " (" + std::to_string(number) + ")" + ext.string();
  }
}
}

bool paste_files(const char *uris, const char *directory, GError **error) {
  std::error_code ec;
  const auto dest = fs::canonical(directory, ec);
  if (ec) return fail(ec.value(), error);
  g_auto(GStrv) list = g_uri_list_extract_uris(uris);
  if (!list || !list[0]) return fail(EINVAL, error);
  std::vector<fs::path> inputs;
  for (char **uri = list; *uri; ++uri) {
    g_autofree char *host = nullptr;
    g_autofree char *path = g_filename_from_uri(*uri, &host, error);
    if (!path) return false;
    if (host && *host && g_ascii_strcasecmp(host, "localhost") != 0 &&
        g_ascii_strcasecmp(host, g_get_host_name()) != 0) return fail(ENOTSUP, error);
    inputs.emplace_back(path);
  }
  for (const auto &path : inputs)
    if (!copy_one(path, dest, error)) return false;
  return true;
}
}

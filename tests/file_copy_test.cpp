#include "file_preview/file_copy.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>

namespace fs = std::filesystem;
using plainroot::toolkit::file_actions::paste_files;
namespace {
void check(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}
std::string uri(const fs::path &path) {
  g_autoptr(GFile) file = g_file_new_for_path(path.c_str());
  g_autofree char *value = g_file_get_uri(file);
  return std::string(value) + "\r\n";
}
bool paste(const std::string &uris, const fs::path &path) {
  g_autoptr(GError) error = nullptr;
  return paste_files(uris.c_str(), path.c_str(), &error);
}
std::string read(const fs::path &path) {
  std::ifstream f(path);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
struct Fixture {
  fs::path path;
  ~Fixture() { std::error_code ec; fs::remove_all(path, ec); }
};
}
int main() {
  try {
    g_autofree char *temp = g_dir_make_tmp("plainroot-copy-XXXXXX", nullptr);
    check(temp, "create temporary folder");
    Fixture fixture{temp};
    const fs::path src = fixture.path / "src", dest = fixture.path / "dest";
    fs::create_directories(src / "tree" / "child");
    fs::create_directory(dest);
    std::ofstream(src / "a b#%.txt") << "original";
    std::ofstream(src / "tree" / ".hidden") << "nested";
    fs::create_symlink("unavailable", src / "tree" / "broken");
    check(paste(uri(src / "a b#%.txt") + uri(src / "tree"), dest), "copy escaped URI list");
    check(read(dest / "a b#%.txt") == "original" && read(dest / "tree" / ".hidden") == "nested",
          "copy directory contents");
    check(fs::read_symlink(dest / "tree" / "broken") == "unavailable", "preserve broken symlink");
    std::ofstream(dest / "a b#%.txt") << "keep";
    check(!paste(uri(src / "a b#%.txt"), dest) && read(dest / "a b#%.txt") == "keep",
          "existing destination survives");
    check(paste(uri(src / "a b#%.txt"), src) && read(src / "a b#% (2).txt") == "original",
          "copy in original folder");
    fs::create_directory_symlink(src / "tree" / "child", src / "alias");
    check(!paste(uri(src / "tree"), src / "alias") && fs::is_empty(src / "alias"),
          "reject copy into own descendant reached through symlink");
    check(!paste("https://example.invalid/document\r\n", dest), "reject remote clipboard entry");
    check(!paste("file://example.invalid/etc/hosts\r\n", dest) && !fs::exists(dest / "hosts"),
          "reject a file URI for a different host");
    check(mkfifo((src / "tree" / "pipe").c_str(), 0600) == 0, "create special file fixture");
    fs::create_directory(dest / "partial");
    check(!paste(uri(src / "tree"), dest / "partial") && fs::is_empty(dest / "partial"),
          "clean up failed directory copy");
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}

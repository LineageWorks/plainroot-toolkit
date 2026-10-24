#include "resource_paths.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>

namespace {

class TemporaryBundle {
 public:
  TemporaryBundle() {
    const auto suffix = std::chrono::steady_clock::now()
                            .time_since_epoch()
                            .count();
    root_ = std::filesystem::temp_directory_path() /
        ("plainroot-todos-bundle-" + std::to_string(suffix));
    outside_ = root_.parent_path() /
        (root_.filename().string() + "-outside.lua");
    std::error_code error;
    if (!std::filesystem::create_directory(root_, error) || error) return;
    std::ofstream(root_ / "home.lua") << "return {}\n";
    std::ofstream(outside_) << "return {}\n";
    std::filesystem::create_symlink(outside_, root_ / "linked.lua", error);
    ready_ = !error &&
        std::filesystem::is_regular_file(root_ / "home.lua") &&
        std::filesystem::is_regular_file(outside_);
  }

  ~TemporaryBundle() {
    std::error_code ignored;
    std::filesystem::remove_all(root_, ignored);
    std::filesystem::remove(outside_, ignored);
  }

  bool ready() const noexcept { return ready_; }
  const std::filesystem::path &root() const noexcept { return root_; }
  const std::filesystem::path &outside() const noexcept { return outside_; }

 private:
  std::filesystem::path root_;
  std::filesystem::path outside_;
  bool ready_ = false;
};

bool check(bool condition, const char *message) {
  if (condition) return true;
  std::cerr << "resource path test failed: " << message << '\n';
  return false;
}

}  // namespace

int main() {
  TemporaryBundle bundle;
  if (!check(bundle.ready(), "creates fixture files and an external symlink"))
    return 1;

  std::filesystem::path resolved;
  std::string error;
  bool ok = check(plainroot::toolkit_lua_todos::resolve_file_within_root(
                      bundle.root(), "home.lua", &resolved, &error) &&
                      resolved == std::filesystem::canonical(
                                      bundle.root() / "home.lua"),
                  "resolves a regular file within the bundle");
  error.clear();
  ok = check(!plainroot::toolkit_lua_todos::resolve_file_within_root(
                 bundle.root(), "../" + bundle.outside().filename().string(),
                 &resolved, &error),
             "rejects a traversal to an existing file outside the bundle") && ok;
  error.clear();
  ok = check(!plainroot::toolkit_lua_todos::resolve_file_within_root(
                 bundle.root(), bundle.outside(), &resolved, &error),
             "rejects an absolute resource path") && ok;
  error.clear();
  ok = check(!plainroot::toolkit_lua_todos::resolve_file_within_root(
                 bundle.root(), "linked.lua", &resolved, &error),
             "rejects a symlink that escapes the bundle") && ok;
  if (ok) std::cout << "PASS: Lua todo bundle resource paths\n";
  return ok ? 0 : 1;
}

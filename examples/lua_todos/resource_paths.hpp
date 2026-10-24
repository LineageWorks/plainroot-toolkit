#ifndef PLAINROOT_TOOLKIT_LUA_TODOS_RESOURCE_PATHS_HPP
#define PLAINROOT_TOOLKIT_LUA_TODOS_RESOURCE_PATHS_HPP

#include <filesystem>
#include <string>
#include <system_error>

namespace plainroot::toolkit_lua_todos {

inline bool resolve_file_within_root(const std::filesystem::path &root,
                                     const std::filesystem::path &relative,
                                     std::filesystem::path *resolved,
                                     std::string *error) {
  if (resolved == nullptr || relative.empty() || relative.is_absolute()) {
    if (error != nullptr) *error = "manifest resource path is invalid";
    return false;
  }
  std::error_code filesystem_error;
  const auto canonical_root = std::filesystem::canonical(root, filesystem_error);
  if (filesystem_error) {
    if (error != nullptr) *error = "unable to resolve the application bundle";
    return false;
  }
  const auto candidate = std::filesystem::canonical(
      canonical_root / relative, filesystem_error);
  if (filesystem_error || !std::filesystem::is_regular_file(candidate)) {
    if (error != nullptr) *error = "unable to resolve a manifest view file";
    return false;
  }
  const auto within_root = candidate.lexically_relative(canonical_root);
  if (within_root.empty() || within_root.is_absolute() ||
      *within_root.begin() == "..") {
    if (error != nullptr)
      *error = "manifest view resolves outside the application bundle";
    return false;
  }
  if (candidate.string().size() > 4096) {
    if (error != nullptr) *error = "resolved view path exceeds its limit";
    return false;
  }
  *resolved = candidate;
  return true;
}

}  // namespace plainroot::toolkit_lua_todos

#endif

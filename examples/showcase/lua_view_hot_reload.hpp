#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <string>
#include <string_view>
#include <thread>

namespace showcase {

class DemoUi;

class LuaViewHotReload final {
public:
  LuaViewHotReload() = default;
  ~LuaViewHotReload();
  LuaViewHotReload(const LuaViewHotReload &) = delete;
  LuaViewHotReload &operator=(const LuaViewHotReload &) = delete;

  bool start(plainroot_toolkit_application *application,
             std::string_view source_path, DemoUi *ui, std::string *error);
  void stop() noexcept;

private:
  std::jthread worker_;
};

} // namespace showcase

#pragma once

#include "demo_media_audio.hpp"
#include "lua_bars_view.hpp"

#include <lattice/ui/widgets.h>
#include <lattice/toolkit/toolkit.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace showcase {

class MediaView final {
 public:
  MediaView();
  ~MediaView();
  MediaView(const MediaView&) = delete;
  MediaView& operator=(const MediaView&) = delete;

  bool append(lattice_ui_context* context, lattice_ui_widget* parent,
              std::string* error);
  bool start(lattice_toolkit_application* application,
             lattice_toolkit_window* window);
  void stop();
  void update_bars(
      const std::array<double, AudioSourceMonitor::kBarCount>& bars);

 private:
  static void source_changed(void* user_data, lattice_ui_widget* dropdown);
  static void bars_changed(
      void* user_data,
      const std::array<double, AudioSourceMonitor::kBarCount>& bars);
  bool populate_sources(const std::vector<std::string>& labels);

  lattice_ui_context* context_ = nullptr;
  lattice_ui_widget* source_dropdown_ = nullptr;
  lattice_ui_widget* source_status_ = nullptr;
  lattice_ui_widget* visualizer_widget_ = nullptr;
  visualizer_test::LuaBarsView lua_view_;
  lattice_toolkit_application* application_ = nullptr;
  lattice_toolkit_window* window_ = nullptr;
  std::unique_ptr<AudioSourceMonitor> monitor_;
};

}  // namespace showcase

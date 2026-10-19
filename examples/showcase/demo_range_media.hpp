#pragma once

#include <plainroot/ui/widgets.h>

#include <cstdint>
#include <string>

namespace showcase {

class RangeMediaShowcase final {
 public:
  bool append(plainroot_ui_context* context, plainroot_ui_widget* range_parent,
              plainroot_ui_widget* media_parent, std::string* error);
  plainroot_ui_result_v1 set_artwork_resource(
      plainroot_render_image_id image_id);

 private:
  static void play_pause_activated(void* user_data,
                                   plainroot_ui_widget* button);
  static void previous_activated(void* user_data,
                                 plainroot_ui_widget* button);
  static void next_activated(void* user_data, plainroot_ui_widget* button);
  void set_playing(bool playing);
  void select_track(int direction);

  plainroot_ui_widget* artwork_ = nullptr;
  plainroot_ui_widget* track_title_ = nullptr;
  plainroot_ui_widget* playback_status_ = nullptr;
  plainroot_ui_widget* play_pause_button_ = nullptr;
  plainroot_ui_widget* position_slider_ = nullptr;
  bool playing_ = false;
  uint32_t track_index_ = 0;
};

}  // namespace showcase

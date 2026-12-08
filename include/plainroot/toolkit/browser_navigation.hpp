/**
 * @file
 * @brief C++ state and navigation history for Toolkit file browsers.
 */

#pragma once

#include <plainroot/ui/widgets.h>

#include <cmath>
#include <cstddef>
#include <limits>

namespace plainroot::toolkit {

// Visual direction follows the actual tile layout, including RTL grids.
template<class GetWidget>
size_t browser_neighbor(size_t count, size_t current, uint32_t key, GetWidget widget) {
  if (!count || current >= count) return current;
  if (key == PLAINROOT_UI_KEY_HOME) return 0;
  if (key == PLAINROOT_UI_KEY_END) return count - 1;
  const int dx = (key == PLAINROOT_UI_KEY_RIGHT) - (key == PLAINROOT_UI_KEY_LEFT);
  const int dy = (key == PLAINROOT_UI_KEY_DOWN) - (key == PLAINROOT_UI_KEY_UP);
  if (!dx && !dy) return current;
  plainroot_ui_rect_v1 source{sizeof(source), 0, 0, 0, 0};
  if (plainroot_ui_widget_bounds_v1(widget(current), &source) != PLAINROOT_UI_RESULT_OK)
    return current;
  size_t best = current;
  float distance = std::numeric_limits<float>::infinity();
  for (size_t index = 0; index < count; ++index) {
    if (index == current) continue;
    plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 0, 0};
    if (plainroot_ui_widget_bounds_v1(widget(index), &bounds) != PLAINROOT_UI_RESULT_OK ||
        bounds.width <= 0 || bounds.height <= 0) continue;
    const float x = bounds.x + bounds.width / 2 - source.x - source.width / 2;
    const float y = bounds.y + bounds.height / 2 - source.y - source.height / 2;
    const float forward = dx * x + dy * y;
    const float cross = std::abs(dy * x + dx * y);
    if (forward > .5F && forward + cross * 2 < distance) {
      distance = forward + cross * 2;
      best = index;
    }
  }
  return best;
}

inline bool browser_band_hits(const plainroot_ui_rect_v1 &band, const plainroot_ui_widget *entry) {
  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 0, 0};
  return plainroot_ui_widget_visual_bounds_v1(entry, &bounds) == PLAINROOT_UI_RESULT_OK &&
         band.width > 0 && band.height > 0 && bounds.width > 0 && bounds.height > 0 &&
         band.x < bounds.x + bounds.width && bounds.x < band.x + band.width &&
         band.y < bounds.y + bounds.height && bounds.y < band.y + band.height;
}

inline bool browser_navigation_key(uint32_t key) {
  return key == PLAINROOT_UI_KEY_HOME || key == PLAINROOT_UI_KEY_END ||
         key == PLAINROOT_UI_KEY_LEFT || key == PLAINROOT_UI_KEY_RIGHT ||
         key == PLAINROOT_UI_KEY_UP || key == PLAINROOT_UI_KEY_DOWN;
}

} // namespace plainroot::toolkit

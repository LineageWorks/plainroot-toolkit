#include "../examples/showcase/demo_status.hpp"
#include "../examples/showcase/demo_task_progress.hpp"

#include <plainroot/ui/theme.h>

#include <cstdlib>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool require(bool condition, const char *message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

bool test_sample_task_progress() {
  showcase::SampleTaskProgress progress;
  if (!require(progress.completed_work_units() == 0U &&
                   progress.value() == 0.0F && !progress.complete(),
               "sample task begins at zero completed work"))
    return false;

  for (uint32_t index = 0U; index < 25U; ++index)
    progress.record_completed_work_unit();
  if (!require(progress.completed_work_units() == 25U &&
                   std::abs(progress.value() - 0.5F) < 0.0001F &&
                   !progress.complete(),
               "sample task progress reflects half of the completed batches"))
    return false;

  for (uint32_t index = 25U; index < 50U; ++index)
    progress.record_completed_work_unit();
  progress.record_completed_work_unit();
  if (!require(progress.completed_work_units() == 50U &&
                   progress.value() == 1.0F && progress.complete(),
               "sample task progress reaches one and stays bounded"))
    return false;

  progress.reset();
  return require(progress.completed_work_units() == 0U &&
                     progress.value() == 0.0F,
                 "restarting a sample task resets completed work");
}

std::vector<char> load_font() {
  std::vector<std::string> candidates;
  if (const char *configured = std::getenv("PLAINROOT_UI_TEST_FONT"))
    candidates.emplace_back(configured);
  candidates.insert(candidates.end(), {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/FiraSans-Regular.ttf",
      "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  });
  for (const auto &path : candidates) {
    std::ifstream input(path, std::ios::binary);
    if (!input) continue;
    std::vector<char> data{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};
    if (!data.empty()) return data;
  }
  return {};
}

bool drain_events(plainroot_ui_context *context, uint64_t expected_node,
                  size_t *announcement_count, std::string *message,
                  uint32_t *priority) {
  *announcement_count = 0;
  plainroot_ui_accessibility_event_v1 event{};
  event.struct_size = sizeof(event);
  for (;;) {
    if (plainroot_ui_context_next_accessibility_event_v1(context, &event) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
    if (event.changes == 0) return true;
    if ((event.changes & PLAINROOT_UI_ACCESSIBILITY_CHANGE_ANNOUNCEMENT) == 0)
      continue;
    ++*announcement_count;
    if (event.node_id != expected_node) return false;
    *message = event.message_utf8 == nullptr
        ? std::string{}
        : std::string(event.message_utf8, event.message_length);
    *priority = event.priority;
  }
}

}  // namespace

int main() {
  if (!test_sample_task_progress()) return 1;
  const auto font = load_font();
  if (!require(!font.empty(), "loads a font for the showcase status test"))
    return 1;

  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.language = "en";
  auto *context = plainroot_ui_context_create_v1(&options);
  if (!require(context != nullptr, "creates a UI context")) return 1;

  auto *status_label = plainroot_ui_label_create_v1(
      context, "Choose an action", 16U,
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  uint64_t node_id = 0;
  const bool label_ready = status_label != nullptr &&
      plainroot_ui_widget_get_accessibility_id_v1(status_label, &node_id) ==
          PLAINROOT_UI_RESULT_OK;
  if (!require(label_ready, "creates a status label with an accessibility ID")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  size_t announcement_count = 0;
  std::string announcement;
  uint32_t priority = 0;
  const bool silent_update =
      showcase::set_feedback_status_message(
          context, status_label, "File saved", false) ==
          PLAINROOT_UI_RESULT_OK &&
      drain_events(context, node_id, &announcement_count, &announcement,
                   &priority) &&
      announcement_count == 0;
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  const bool updated_label =
      plainroot_ui_widget_accessibility_v1(status_label, &info) ==
          PLAINROOT_UI_RESULT_OK && info.name_utf8 != nullptr &&
      std::string_view(info.name_utf8, info.name_length) == "File saved";
  if (!require(silent_update && updated_label,
               "updates visible text without duplicating a snackbar announcement")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  const bool announced_update =
      showcase::set_feedback_status_message(
          context, status_label, "Last save undone.", true) ==
          PLAINROOT_UI_RESULT_OK &&
      drain_events(context, node_id, &announcement_count, &announcement,
                   &priority) &&
      announcement_count == 1 && announcement == "Last save undone." &&
      priority == PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE;
  plainroot_ui_context_destroy(context);
  if (!require(announced_update,
               "announces an inline status update once with polite priority"))
    return 1;

  std::cout << "Toolkit Showcase status tests passed\n";
  return 0;
}

#include "demo_media.hpp"

#include <algorithm>
#include <cmath>
#include <new>
#include <string_view>

namespace showcase {
namespace {

bool add_child(lattice_ui_widget* parent, lattice_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK)
    return true;
  if (error != nullptr) *error = "unable to create the media showcase view";
  return false;
}

struct LevelsTask {
  MediaView* view;
  std::array<double, AudioSourceMonitor::kBarCount> bars;
};

void update_levels_task(void* data) {
  const auto* update = static_cast<const LevelsTask*>(data);
  update->view->update_bars(update->bars);
}

void destroy_levels_task(void* data) { delete static_cast<LevelsTask*>(data); }

std::string spectrum_line(
    const std::array<double, AudioSourceMonitor::kBarCount>& bars) {
  constexpr std::array<std::string_view, 9> levels = {
      "·", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
  std::string result;
  result.reserve(bars.size() * 3);
  for (const double value : bars) {
    const auto level = static_cast<std::size_t>(std::lround(
        std::clamp(value, 0.0, 1.0) * (levels.size() - 1)));
    result += levels[level];
  }
  return result;
}

}  // namespace

MediaView::MediaView() = default;
MediaView::~MediaView() { stop(); }

bool MediaView::append(lattice_ui_context* context, lattice_ui_widget* parent,
                       std::string* error) {
  context_ = context;
  if (!lua_view_.initialize(AUDIO_VISUALIZER_BARS_LUA_PATH, error))
    return false;
  const char* heading = "Audio visualizer";
  auto* title = lattice_ui_label_create_v1(
      context, heading, static_cast<uint32_t>(std::string_view(heading).size()),
      LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
  const char* source_title = "Audio source";
  auto* source_label = lattice_ui_label_create_v1(
      context, source_title,
      static_cast<uint32_t>(std::string_view(source_title).size()),
      LATTICE_UI_COLOR_TEXT_PRIMARY, 0.0F);
  source_dropdown_ = lattice_ui_dropdown_create_v1(
      context, "Discovering PipeWire sources…",
      static_cast<uint32_t>(std::string_view(
          "Discovering PipeWire sources…").size()), 0.0F,
      source_changed, this);
  constexpr std::string_view waiting_status = "Waiting for PipeWire";
  source_status_ = lattice_ui_label_create_v1(
      context, waiting_status.data(),
      static_cast<uint32_t>(waiting_status.size()),
      LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
  constexpr std::string_view initial_levels =
      "························";
  levels_label_ = lattice_ui_label_create_v1(
      context, initial_levels.data(),
      static_cast<uint32_t>(initial_levels.size()),
      LATTICE_UI_COLOR_ACCENT, 0.0F);
  visualizer_widget_ = lattice_ui_scroll_area_create_v1(
      context, 0.0F, 144.0F, 1.0F);
  if (visualizer_widget_ != nullptr &&
      lattice_ui_widget_set_render_callback_v1(
          visualizer_widget_, visualizer_test::LuaBarsView::render_callback,
          &lua_view_) != LATTICE_UI_RESULT_OK)
    visualizer_widget_ = nullptr;
  const char* help =
      "Select an input or output monitor to view its live frequency spectrum.";
  auto* description = lattice_ui_label_create_v1(
      context, help, static_cast<uint32_t>(std::string_view(help).size()),
      LATTICE_UI_COLOR_TEXT_SECONDARY, 0.0F);
  return title != nullptr && source_label != nullptr &&
      source_dropdown_ != nullptr && source_status_ != nullptr &&
      levels_label_ != nullptr && visualizer_widget_ != nullptr &&
      description != nullptr &&
      add_child(parent, title, error) && add_child(parent, source_label, error) &&
      add_child(parent, source_dropdown_, error) &&
      add_child(parent, source_status_, error) &&
      add_child(parent, visualizer_widget_, error) &&
      add_child(parent, levels_label_, error) &&
      add_child(parent, description, error);
}

bool MediaView::start(lattice_toolkit_application* application) {
  application_ = application;
  monitor_ = std::make_unique<AudioSourceMonitor>();
  std::string error;
  if (!monitor_->start(application, bars_changed, this, &error)) {
    if (error.empty()) error = "PipeWire source discovery failed";
    (void)lattice_ui_widget_set_text_v1(
        source_status_, error.c_str(), static_cast<uint32_t>(error.size()));
    return false;
  }
  std::vector<std::string> labels;
  labels.reserve(monitor_->sources().size());
  for (const auto& source : monitor_->sources()) labels.push_back(source.label);
  if (labels.empty()) {
    const std::string message = "No audio sources are available";
    (void)lattice_ui_widget_set_text_v1(
        source_status_, message.c_str(), static_cast<uint32_t>(message.size()));
    const char* empty = "No sources available";
    auto* option = lattice_ui_list_box_option_create_v1(
        context_, empty, static_cast<uint32_t>(std::string_view(empty).size()),
        0, 0.0F);
    if (option != nullptr)
      (void)lattice_ui_widget_add_child_v1(source_dropdown_, option);
    return true;
  }
  if (!populate_sources(labels)) return false;
  (void)lattice_ui_dropdown_set_value_v1(source_dropdown_, 0);
  const auto& selected = monitor_->sources().front().label;
  const std::string listening = "Selected " + selected;
  (void)lattice_ui_widget_set_text_v1(
      source_status_, listening.c_str(), static_cast<uint32_t>(listening.size()));
  return true;
}

void MediaView::stop() {
  if (monitor_ != nullptr) {
    monitor_->stop();
    monitor_.reset();
  }
  application_ = nullptr;
}

void MediaView::source_changed(void* user_data, lattice_ui_widget* dropdown) {
  auto* self = static_cast<MediaView*>(user_data);
  int32_t selected = 0;
  uint32_t has_value = 0;
  if (self == nullptr || self->monitor_ == nullptr ||
      lattice_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
          LATTICE_UI_RESULT_OK || has_value == 0 || selected < 0)
    return;
  if (static_cast<std::size_t>(selected) >= self->monitor_->sources().size())
    return;
  if (!self->monitor_->select_source(static_cast<std::size_t>(selected))) {
    const std::string message = "Unable to connect to the selected source";
    (void)lattice_ui_widget_set_text_v1(
        self->source_status_, message.c_str(),
        static_cast<uint32_t>(message.size()));
    return;
  }
  const auto& sources = self->monitor_->sources();
  if (static_cast<std::size_t>(selected) >= sources.size()) return;
  const std::string message = "Listening to " +
      sources[static_cast<std::size_t>(selected)].label;
  (void)lattice_ui_widget_set_text_v1(
      self->source_status_, message.c_str(),
      static_cast<uint32_t>(message.size()));
}

void MediaView::bars_changed(
    void* user_data,
    const std::array<double, AudioSourceMonitor::kBarCount>& bars) {
  auto* self = static_cast<MediaView*>(user_data);
  if (self == nullptr || self->application_ == nullptr) return;
  auto* update = new (std::nothrow) LevelsTask{self, bars};
  if (update == nullptr) return;
  const auto result = lattice_toolkit_application_post_v1(
      self->application_, update_levels_task, update, destroy_levels_task);
  if (result != LATTICE_TOOLKIT_RESULT_OK) delete update;
}

void MediaView::update_bars(
    const std::array<double, AudioSourceMonitor::kBarCount>& bars) {
  lua_view_.set_bars(bars);
  if (levels_label_ == nullptr) return;
  const std::string text = spectrum_line(bars);
  (void)lattice_ui_widget_set_text_v1(
      levels_label_, text.c_str(), static_cast<uint32_t>(text.size()));
}

bool MediaView::populate_sources(const std::vector<std::string>& labels) {
  for (std::size_t index = 0; index < labels.size(); ++index) {
    if (index > static_cast<std::size_t>(INT32_MAX)) return false;
    const auto& label = labels[index];
    auto* option = lattice_ui_list_box_option_create_v1(
        context_, label.c_str(), static_cast<uint32_t>(label.size()),
        static_cast<int32_t>(index), 0.0F);
    if (option == nullptr ||
        lattice_ui_widget_add_child_v1(source_dropdown_, option) !=
            LATTICE_UI_RESULT_OK)
      return false;
  }
  const std::string message = std::to_string(labels.size()) +
      (labels.size() == 1 ? " audio source available" : " audio sources available");
  (void)lattice_ui_widget_set_text_v1(
      source_status_, message.c_str(), static_cast<uint32_t>(message.size()));
  return true;
}

}  // namespace showcase

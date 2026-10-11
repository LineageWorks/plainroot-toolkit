#include "demo_media.hpp"

#include <new>
#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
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

}  // namespace

MediaView::MediaView() = default;
MediaView::~MediaView() { stop(); }

bool MediaView::append(plainroot_ui_context* context, plainroot_ui_widget* parent,
                       std::string* error) {
  context_ = context;
  if (!lua_view_.initialize(AUDIO_VISUALIZER_BARS_LUA_PATH, error))
    return false;
  const char* heading = "Audio visualizer";
  auto* title = plainroot_ui_label_create_v1(
      context, heading, static_cast<uint32_t>(std::string_view(heading).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char* source_title = "Audio source";
  auto* source_label = plainroot_ui_label_create_v1(
      context, source_title,
      static_cast<uint32_t>(std::string_view(source_title).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  source_dropdown_ = plainroot_ui_dropdown_create_v1(
      context, "Discovering PipeWire sources…",
      static_cast<uint32_t>(std::string_view(
          "Discovering PipeWire sources…").size()), 0.0F,
      source_changed, this);
  constexpr std::string_view waiting_status = "Waiting for PipeWire";
  source_status_ = plainroot_ui_label_create_v1(
      context, waiting_status.data(),
      static_cast<uint32_t>(waiting_status.size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  visualizer_widget_ = plainroot_ui_scroll_area_create_v1(
      context, 0.0F, 144.0F, 1.0F);
  if (visualizer_widget_ != nullptr &&
      plainroot_ui_widget_set_render_callback_v1(
          visualizer_widget_, visualizer_test::LuaBarsView::render_callback,
          &lua_view_) != PLAINROOT_UI_RESULT_OK)
    visualizer_widget_ = nullptr;
  const char* help =
      "Select an input or output monitor to view its live frequency spectrum.";
  auto* description = plainroot_ui_label_create_v1(
      context, help, static_cast<uint32_t>(std::string_view(help).size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  return title != nullptr && source_label != nullptr &&
      source_dropdown_ != nullptr && source_status_ != nullptr &&
      visualizer_widget_ != nullptr &&
      description != nullptr &&
      add_child(parent, title, error) && add_child(parent, source_label, error) &&
      add_child(parent, source_dropdown_, error) &&
      add_child(parent, source_status_, error) &&
      add_child(parent, visualizer_widget_, error) &&
      add_child(parent, description, error);
}

bool MediaView::start(plainroot_toolkit_application* application,
                      plainroot_toolkit_window* window) {
  application_ = application;
  window_ = window;
  monitor_ = std::make_unique<AudioSourceMonitor>();
  monitor_->set_bar_count(lua_view_.requested_bar_count());
  std::string error;
  if (!monitor_->start(application, bars_changed, this, &error)) {
    if (error.empty()) error = "PipeWire source discovery failed";
    (void)plainroot_ui_widget_set_text_v1(
        source_status_, error.c_str(), static_cast<uint32_t>(error.size()));
    return false;
  }
  std::vector<std::string> labels;
  labels.reserve(monitor_->sources().size());
  for (const auto& source : monitor_->sources()) labels.push_back(source.label);
  if (labels.empty()) {
    const std::string message = "No audio sources are available";
    (void)plainroot_ui_widget_set_text_v1(
        source_status_, message.c_str(), static_cast<uint32_t>(message.size()));
    const char* empty = "No sources available";
    auto* option = plainroot_ui_list_box_option_create_v1(
        context_, empty, static_cast<uint32_t>(std::string_view(empty).size()),
        0, 0.0F);
    if (option != nullptr)
      (void)plainroot_ui_widget_add_child_v1(source_dropdown_, option);
    return true;
  }
  if (!populate_sources(labels)) return false;
  (void)plainroot_ui_dropdown_set_value_v1(source_dropdown_, 0);
  const auto& selected = monitor_->sources().front().label;
  const std::string listening = "Selected " + selected;
  (void)plainroot_ui_widget_set_text_v1(
      source_status_, listening.c_str(), static_cast<uint32_t>(listening.size()));
  return true;
}

void MediaView::stop() {
  if (monitor_ != nullptr) {
    monitor_->stop();
    monitor_.reset();
  }
  application_ = nullptr;
  window_ = nullptr;
}

void MediaView::source_changed(void* user_data, plainroot_ui_widget* dropdown) {
  auto* self = static_cast<MediaView*>(user_data);
  int32_t selected = 0;
  uint32_t has_value = 0;
  if (self == nullptr || self->monitor_ == nullptr ||
      plainroot_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
          PLAINROOT_UI_RESULT_OK || has_value == 0 || selected < 0)
    return;
  if (static_cast<std::size_t>(selected) >= self->monitor_->sources().size())
    return;
  if (!self->monitor_->select_source(static_cast<std::size_t>(selected))) {
    const std::string message = "Unable to connect to the selected source";
    (void)plainroot_ui_widget_set_text_v1(
        self->source_status_, message.c_str(),
        static_cast<uint32_t>(message.size()));
    return;
  }
  const auto& sources = self->monitor_->sources();
  if (static_cast<std::size_t>(selected) >= sources.size()) return;
  const std::string message = "Listening to " +
      sources[static_cast<std::size_t>(selected)].label;
  (void)plainroot_ui_widget_set_text_v1(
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
  const auto result = plainroot_toolkit_application_post_v1(
      self->application_, update_levels_task, update, destroy_levels_task);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK) delete update;
}

void MediaView::update_bars(
    const std::array<double, AudioSourceMonitor::kBarCount>& bars) {
  lua_view_.set_bars(bars);
  if (window_ != nullptr)
    (void)plainroot_toolkit_window_request_redraw(window_);
}

bool MediaView::populate_sources(const std::vector<std::string>& labels) {
  for (std::size_t index = 0; index < labels.size(); ++index) {
    if (index > static_cast<std::size_t>(INT32_MAX)) return false;
    const auto& label = labels[index];
    auto* option = plainroot_ui_list_box_option_create_v1(
        context_, label.c_str(), static_cast<uint32_t>(label.size()),
        static_cast<int32_t>(index), 0.0F);
    if (option == nullptr ||
        plainroot_ui_widget_add_child_v1(source_dropdown_, option) !=
            PLAINROOT_UI_RESULT_OK)
      return false;
  }
  const std::string message = std::to_string(labels.size()) +
      (labels.size() == 1 ? " audio source available" : " audio sources available");
  (void)plainroot_ui_widget_set_text_v1(
      source_status_, message.c_str(), static_cast<uint32_t>(message.size()));
  return true;
}

}  // namespace showcase

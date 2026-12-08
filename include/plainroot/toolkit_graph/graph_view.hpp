/**
 * @file
 * @brief C++ convenience helpers for integrating graph widgets into Toolkit applications.
 */

#ifndef PLAINROOT_TOOLKIT_GRAPH_GRAPH_VIEW_HPP
#define PLAINROOT_TOOLKIT_GRAPH_GRAPH_VIEW_HPP

#include <plainroot/toolkit_graph/graph_view.h>

#include <string>
#include <utility>

namespace plainroot::toolkit_graph {

class GraphView final {
 public:
  GraphView() noexcept = default;
  ~GraphView() { reset(); }
  GraphView(const GraphView &) = delete;
  GraphView &operator=(const GraphView &) = delete;
  GraphView(GraphView &&other) noexcept
      : handle_(std::exchange(other.handle_, nullptr)) {}
  GraphView &operator=(GraphView &&other) noexcept {
    if (this == &other) return *this;
    reset();
    handle_ = std::exchange(other.handle_, nullptr);
    return *this;
  }

  static bool create(plainroot_ui_context *context,
                     const plainroot_toolkit_graph_view_options_v1 &options,
                     GraphView &output, std::string *error = nullptr) {
    if (output.handle_ != nullptr) {
      if (error != nullptr) *error = "output graph view is already initialized";
      return false;
    }
    char buffer[512]{};
    const auto result = plainroot_toolkit_graph_view_create_v1(
        context, &options, &output.handle_, buffer, sizeof(buffer));
    if (error != nullptr)
      *error = buffer[0] == '\0' ? std::string{} : std::string(buffer);
    return result == PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK;
  }

  bool valid() const noexcept { return handle_ != nullptr; }
  plainroot_ui_widget *widget() const noexcept {
    return plainroot_toolkit_graph_view_get_widget_v1(handle_);
  }
  bool refresh(std::string *error = nullptr) {
    char buffer[512]{};
    const auto result = plainroot_toolkit_graph_view_refresh_v1(
        handle_, buffer, sizeof(buffer));
    if (error != nullptr)
      *error = buffer[0] == '\0' ? std::string{} : std::string(buffer);
    return result == PLAINROOT_TOOLKIT_GRAPH_VIEW_RESULT_OK;
  }
  plainroot_toolkit_graph_view_result_v1 selection(
      plainroot_toolkit_graph_view_selection_v1 *output) const noexcept {
    return plainroot_toolkit_graph_view_get_selection_v1(handle_, output);
  }

  void reset() noexcept {
    plainroot_toolkit_graph_view_destroy_v1(handle_);
    handle_ = nullptr;
  }

 private:
  plainroot_toolkit_graph_view *handle_ = nullptr;
};

}  // namespace plainroot::toolkit_graph

#endif

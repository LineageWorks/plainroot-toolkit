#include "demo_ui.hpp"

#include <lattice/toolkit/toolkit.h>

#include <array>
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
  const std::string font_path =
      argc > 1 ? argv[1] : "/usr/share/fonts/TTF/DejaVuSans.ttf";
  std::string error;
  showcase::DemoUi ui;
  if (!ui.initialize(font_path, &error)) {
    std::fprintf(stderr, "lattice-toolkit-showcase: %s\n", error.c_str());
    return 1;
  }

  std::array<char, 512> message{};
  lattice_toolkit_application_options_v1 application_options{};
  application_options.struct_size = sizeof(application_options);
  auto* application = lattice_toolkit_application_create_v1(
      &application_options, message.data(), message.size());
  if (application == nullptr) {
    std::fprintf(stderr, "lattice-toolkit-showcase: %s\n", message.data());
    return 1;
  }

  lattice_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Lattice Toolkit Showcase";
  window_options.app_id = "org.praxion.lattice.toolkit-showcase";
  window_options.initial_width = 1024;
  window_options.initial_height = 720;
  window_options.minimum_width = 480;
  window_options.minimum_height = 320;
  window_options.ui_context = ui.context();
  window_options.clear_color[0] = 0.055F;
  window_options.clear_color[1] = 0.065F;
  window_options.clear_color[2] = 0.085F;
  window_options.clear_color[3] = 1.0F;
  lattice_toolkit_window* window = nullptr;
  if (lattice_toolkit_window_create_v1(
          application, &window_options, nullptr, nullptr, &window,
          message.data(), message.size()) != LATTICE_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "lattice-toolkit-showcase: %s\n", message.data());
    lattice_toolkit_application_destroy(application);
    return 1;
  }

  const auto result = lattice_toolkit_application_run_v1(
      application, message.data(), message.size());
  if (result != LATTICE_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "lattice-toolkit-showcase: %s\n", message.data());
  lattice_toolkit_window_destroy(window);
  lattice_toolkit_application_destroy(application);
  return result == LATTICE_TOOLKIT_RESULT_OK ? 0 : 1;
}

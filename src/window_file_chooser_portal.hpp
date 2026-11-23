#pragma once

#include "internal.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace plainroot::toolkit::file_chooser {

using StateRef = std::shared_ptr<plainroot_toolkit_file_chooser_state>;

struct Selection {
  std::string uri;
  std::string local_path;
};

struct FilterPattern {
  uint32_t type = PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB;
  std::string value;
};

struct Filter {
  std::string name;
  std::vector<FilterPattern> patterns;
};

struct ChoiceValue {
  std::string id;
  std::string value;
};

struct PortalResponse {
  uint32_t response = 2U;
  bool has_error = false;
  bool has_uris = false;
  bool has_current_filter = false;
  bool has_writable = false;
  bool writable = false;
  std::string error;
  std::string uri;
  std::vector<Selection> uris;
  Filter current_filter;
  std::vector<ChoiceValue> choices;
};

void start_portal_request(const StateRef &state);

void complete_chooser(const StateRef &state,
                      plainroot_toolkit_file_chooser_result_v1 result,
                      const std::vector<Selection> &selections,
                      const char *error_message, bool close_request = false,
                      const PortalResponse *portal_response = nullptr);

} // namespace plainroot::toolkit::file_chooser

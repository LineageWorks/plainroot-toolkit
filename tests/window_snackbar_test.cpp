#include "internal.hpp"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace {
uint32_t refresh_calls = 0U;
}

namespace plainroot::toolkit {

bool on_owner_thread(const plainroot_toolkit_application*) { return true; }

void set_error(char* buffer, size_t size, const char* message) {
  if (buffer == nullptr || size == 0U) return;
  std::snprintf(buffer, size, "%s", message == nullptr ? "" : message);
}

plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window* window, char*, size_t) {
  ++refresh_calls;
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

plainroot_toolkit_result_v1 refresh_window_ui(
    plainroot_toolkit_window* window, char*, size_t) {
  ++refresh_calls;
  window->dirty = true;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace plainroot::toolkit

namespace {

bool require(bool condition, const char* description) {
  if (condition) return true;
  std::fprintf(stderr, "FAIL: %s\n", description);
  return false;
}

std::vector<char> load_font() {
  std::vector<std::string> paths;
  if (const char* configured = std::getenv("PLAINROOT_UI_TEST_FONT"))
    paths.emplace_back(configured);
  paths.insert(paths.end(), {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/TTF/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  });
  for (const auto& path : paths) {
    std::ifstream input(path, std::ios::binary);
    if (!input) continue;
    std::vector<char> bytes{std::istreambuf_iterator<char>(input),
                            std::istreambuf_iterator<char>()};
    if (!bytes.empty()) return bytes;
  }
  return {};
}

bool expect_announcement(plainroot_ui_context* context,
                         const char* expected_message) {
  for (;;) {
    plainroot_ui_accessibility_event_v1 event{};
    event.struct_size = sizeof(event);
    if (plainroot_ui_context_next_accessibility_event_v1(context, &event) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
    if (event.changes == 0U) return false;
    if ((event.changes & PLAINROOT_UI_ACCESSIBILITY_CHANGE_ANNOUNCEMENT) == 0U)
      continue;
    const std::string message = event.message_utf8 == nullptr
        ? std::string{} : std::string(event.message_utf8, event.message_length);
    return event.priority == PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE &&
           message == expected_message;
  }
}

}  // namespace

int main() {
  const auto font = load_font();
  if (!require(!font.empty(), "loads a font for snackbar text")) return 1;

  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.text_direction = PLAINROOT_UI_TEXT_LTR;
  options.language = "en";
  auto* context = plainroot_ui_context_create_v1(&options);
  if (!require(context != nullptr, "creates the snackbar UI context")) return 1;

  auto* root = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  const bool root_ready = root != nullptr &&
      plainroot_ui_context_set_root_v1(context, root) == PLAINROOT_UI_RESULT_OK;
  if (!require(root_ready, "sets a root for the detached snackbar surface")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  constexpr char first_message[] = "File saved";
  constexpr char replacement_message[] = "Upload complete";
  auto* first = plainroot_ui_snackbar_create_v1(
      context, first_message, sizeof(first_message) - 1U, nullptr, 0U,
      nullptr, nullptr);
  auto* replacement = plainroot_ui_snackbar_create_v1(
      context, replacement_message, sizeof(replacement_message) - 1U,
      nullptr, 0U, nullptr, nullptr);
  if (!require(first != nullptr && replacement != nullptr,
               "creates snackbar instances for replacement and persistence")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  plainroot_toolkit_application application;
  plainroot_toolkit_window window;
  window.application = &application;
  window.ui_context = context;
  window.configured = true;
  const auto before_first = std::chrono::steady_clock::now();
  const auto first_result = plainroot_toolkit_window_show_snackbar_v1(
      &window, first, 1500U);
  const auto after_first = std::chrono::steady_clock::now();
  if (!require(first_result == PLAINROOT_TOOLKIT_RESULT_OK &&
                   window.snackbar_deadline_active &&
                   window.snackbar_expires_at >= before_first +
                       std::chrono::milliseconds(1500) &&
                   window.snackbar_expires_at <= after_first +
                       std::chrono::milliseconds(1500) &&
                   refresh_calls == 1U && window.dirty,
               "timed snackbar schedules an expiry and refreshes the window") ||
      !require(expect_announcement(context, first_message),
               "Toolkit snackbar announces its message politely")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  const auto scheduled_expiry = window.snackbar_expires_at;
  if (!require(plainroot_toolkit_window_show_snackbar_v1(
                   &window, replacement, 999U) ==
                   PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   plainroot_toolkit_window_show_snackbar_v1(
                       &window, replacement, 60001U) ==
                       PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
                   window.snackbar_deadline_active &&
                   window.snackbar_expires_at == scheduled_expiry &&
                   refresh_calls == 1U,
               "invalid snackbar durations preserve the active message")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  const auto replacement_result = plainroot_toolkit_window_show_snackbar_v1(
      &window, replacement, 2500U);
  if (!require(replacement_result == PLAINROOT_TOOLKIT_RESULT_OK &&
                   window.snackbar_deadline_active &&
                   window.snackbar_expires_at > scheduled_expiry &&
                   refresh_calls == 2U,
               "replacement snackbar gets a fresh timeout and refresh") ||
      !require(expect_announcement(context, replacement_message),
               "replacement snackbar announces its own message")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  const auto replacement_expiry = window.snackbar_expires_at;
  std::array<char, 128> expiry_error{};
  bool expired = true;
  if (!require(plainroot::toolkit::expire_window_snackbar_if_due(
                   &window, replacement_expiry - std::chrono::milliseconds(1),
                   &expired, expiry_error.data(), expiry_error.size()) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   !expired && window.snackbar_deadline_active &&
                   refresh_calls == 2U,
               "a snackbar stays visible until its deadline")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }
  if (!require(plainroot::toolkit::expire_window_snackbar_if_due(
                   &window, replacement_expiry, &expired, expiry_error.data(),
                   expiry_error.size()) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   expired && !window.snackbar_deadline_active &&
                   refresh_calls == 3U,
               "the timeout dismisses the snackbar and refreshes the window")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  if (!require(plainroot_toolkit_window_show_snackbar_v1(
                   &window, replacement, 0U) == PLAINROOT_TOOLKIT_RESULT_OK &&
                   !window.snackbar_deadline_active && refresh_calls == 4U,
               "zero duration keeps the snackbar visible without a deadline") ||
      !require(plainroot_toolkit_window_dismiss_snackbar_v1(&window) ==
                       PLAINROOT_TOOLKIT_RESULT_OK &&
                   !window.snackbar_deadline_active && refresh_calls == 5U,
               "explicit dismissal clears persistence and refreshes the window")) {
    plainroot_ui_context_destroy(context);
    return 1;
  }

  window.closed = true;
  const bool rejects_closed_window =
      plainroot_toolkit_window_show_snackbar_v1(&window, first, 1000U) ==
      PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  plainroot_ui_context_destroy(context);
  if (!require(rejects_closed_window,
               "closed windows reject snackbar updates"))
    return 1;

  std::puts("Toolkit snackbar lifecycle tests passed");
  return 0;
}

#pragma once

#include <plainroot/gfx/vulkan.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/motion.h>
#include <plainroot/wayland/wayland.h>

#include <array>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <list>
#include <memory>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

struct xkb_compose_state;
struct plainroot_settings_client;
struct _GMainContext;
struct _GDBusConnection;
struct _GCancellable;

struct plainroot_toolkit_shortcut_entry {
  std::string action_id;
  std::string description;
  uint32_t key = 0;
  uint32_t modifiers = 0;
  uint32_t flags = 0;
  plainroot_toolkit_shortcut_fn callback = nullptr;
  void *user_data = nullptr;
};

struct plainroot_toolkit_dialog_state {
  plainroot_toolkit_window *window = nullptr;
  plainroot_ui_widget *root = nullptr;
  plainroot_ui_widget *primary_button = nullptr;
  plainroot_ui_widget *secondary_button = nullptr;
  plainroot_toolkit_dialog_action_fn primary_action = nullptr;
  plainroot_toolkit_dialog_action_fn secondary_action = nullptr;
  plainroot_toolkit_dialog_dismissed_fn dismissed = nullptr;
  void *user_data = nullptr;
  bool notify_dismissed = true;
};

struct plainroot_toolkit_sheet_state {
  plainroot_ui_widget *owned_content = nullptr;
  plainroot_toolkit_window *window = nullptr;
  plainroot_toolkit_sheet_dismissed_fn dismissed = nullptr;
  void *user_data = nullptr;
  bool notify_dismissed = true;
};

struct plainroot_toolkit_file_chooser_state {
  struct FilterPattern {
    uint32_t type = PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB;
    std::string value;
  };

  struct Filter {
    std::string name;
    std::vector<FilterPattern> patterns;
  };

  struct ChoiceOption {
    std::string value;
    std::string label;
  };

  struct Choice {
    std::string id;
    std::string label;
    std::vector<ChoiceOption> options;
    std::string initial_value;
  };

  plainroot_toolkit_window *window = nullptr;
  plainroot_toolkit_application *application = nullptr;
  plainroot_toolkit_file_chooser_completed_fn completed = nullptr;
  plainroot_toolkit_file_chooser_completed_v2_fn completed_v2 = nullptr;
  void *user_data = nullptr;
  _GDBusConnection *connection = nullptr;
  _GCancellable *cancellable = nullptr;
  uint32_t response_subscription = 0;
  uint32_t portal_watch = 0;
  std::string portal_owner;
  bool open_call_pending = false;
  std::string request_path;
  std::string handle_token;
  std::string title;
  std::string accept_label;
  std::string initial_folder;
  std::string suggested_name;
  std::vector<std::string> save_files;
  std::vector<Filter> filters;
  std::vector<Choice> choices;
  uint32_t mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  uint32_t allow_multiple = 0;
  uint32_t initial_filter_index =
      PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER;
  bool finished = false;
  bool notify = true;

  ~plainroot_toolkit_file_chooser_state();
};

struct plainroot_toolkit_about_credit_data {
  std::string role;
  std::string name;
};

struct plainroot_toolkit_about_info_data {
  std::string application_name;
  std::string version;
  std::string copyright;
  std::string summary;
  uint32_t logo_width = 0;
  uint32_t logo_height = 0;
  std::vector<uint8_t> logo_rgba;
  std::vector<plainroot_toolkit_about_credit_data> credits;
};

struct plainroot_toolkit_renderer_frame_job {
  bool initialize_instance = false;
  bool initialize_renderer = false;
  plainroot_render_command_list_v2 *commands = nullptr;
  uint64_t sequence = 0;
  uint64_t target_generation = 0;
  uint64_t command_revision = 0;
  uint64_t presentation_sequence = 0;
  uint64_t frame_ready_sequence = 0;
  uint64_t target_id = 0;
  uint64_t a01_refresh_ordinal = 0;
  void *user_tag = nullptr;
  float scale = 1.0F;
  std::chrono::steady_clock::time_point queued_at{};

  plainroot_toolkit_renderer_frame_job() = default;
  ~plainroot_toolkit_renderer_frame_job() { reset(); }
  plainroot_toolkit_renderer_frame_job(
      const plainroot_toolkit_renderer_frame_job &) = delete;
  plainroot_toolkit_renderer_frame_job &operator=(
      const plainroot_toolkit_renderer_frame_job &) = delete;
  plainroot_toolkit_renderer_frame_job(
      plainroot_toolkit_renderer_frame_job &&other) noexcept
      : initialize_instance(other.initialize_instance),
        initialize_renderer(other.initialize_renderer),
        commands(std::exchange(other.commands, nullptr)),
        sequence(other.sequence), target_generation(other.target_generation),
        command_revision(other.command_revision),
        presentation_sequence(other.presentation_sequence),
        frame_ready_sequence(other.frame_ready_sequence),
        target_id(other.target_id),
        a01_refresh_ordinal(other.a01_refresh_ordinal),
        user_tag(other.user_tag), scale(other.scale),
        queued_at(other.queued_at) {}
  plainroot_toolkit_renderer_frame_job &operator=(
      plainroot_toolkit_renderer_frame_job &&other) noexcept {
    if (this == &other) return *this;
    reset();
    initialize_instance = other.initialize_instance;
    initialize_renderer = other.initialize_renderer;
    commands = std::exchange(other.commands, nullptr);
    sequence = other.sequence;
    target_generation = other.target_generation;
    command_revision = other.command_revision;
    presentation_sequence = other.presentation_sequence;
    frame_ready_sequence = other.frame_ready_sequence;
    target_id = other.target_id;
    a01_refresh_ordinal = other.a01_refresh_ordinal;
    user_tag = other.user_tag;
    scale = other.scale;
    queued_at = other.queued_at;
    return *this;
  }
  void reset() noexcept {
    if (commands != nullptr)
      plainroot_render_command_list_v2_destroy(commands);
    commands = nullptr;
  }
};

struct plainroot_toolkit_renderer_completion {
  bool instance_initialization_completed = false;
  bool initialization_completed = false;
  uint64_t sequence = 0;
  uint64_t target_generation = 0;
  uint64_t command_revision = 0;
  uint64_t presentation_sequence = 0;
  uint64_t frame_ready_sequence = 0;
  uint32_t frame_flags = 0;
  double worker_queue_wait_ms = 0.0;
  double renderer_api_lock_wait_ms = 0.0;
  double renderer_submit_call_ms = 0.0;
  double renderer_render_call_ms = 0.0;
  double render_duration_ms = 0.0;
  plainroot_toolkit_result_v1 result = PLAINROOT_TOOLKIT_RESULT_OK;
  bool recreate_required = false;
  std::array<char, 512> error{};
};

struct plainroot_toolkit_window {
  plainroot_toolkit_application *application = nullptr;
  plainroot_wayland_window *wayland_window = nullptr;
  plainroot_gfx_vulkan_renderer *renderer = nullptr;
  plainroot_render_command_list_v2 *commands = nullptr;
  plainroot_ui_context *ui_context = nullptr;
  plainroot_toolkit_window_close_fn close_requested = nullptr;
  plainroot_toolkit_window_ready_fn ready_callback = nullptr;
  plainroot_toolkit_window *modal_parent_window = nullptr;
  plainroot_toolkit_window *modal_child_window = nullptr;
  uint64_t restore_focus_id = 0;
  plainroot_toolkit_window *popup_parent = nullptr;
  plainroot_toolkit_window *popup_child = nullptr;
  plainroot_toolkit_layer_popup_position_v1 popup_position{};
  bool popup_has_layout = false;
  plainroot_ui_widget *popup_menu = nullptr;
  plainroot_toolkit_window_resize_fn resize_callback = nullptr;
  plainroot_toolkit_window_keyboard_focus_fn keyboard_focus_callback = nullptr;
  void *keyboard_focus_user_data = nullptr;
  plainroot_toolkit_window_pointer_presence_fn pointer_presence_callback = nullptr;
  void *pointer_presence_user_data = nullptr;
  plainroot_toolkit_window_pointer_gesture_fn gesture_callback = nullptr;
  void *gesture_user_data = nullptr;
  plainroot_toolkit_pointer_gesture_v1 active_pointer_gesture{};
  plainroot_toolkit_window_context_menu_fn context_menu_callback = nullptr;
  void *context_menu_user_data = nullptr;
  plainroot_toolkit_window_presentation_fn presentation_callback = nullptr;
  plainroot_toolkit_navigation_host *navigation_host = nullptr;
  std::unique_ptr<plainroot_toolkit_dialog_state> active_dialog;
  std::unique_ptr<plainroot_toolkit_sheet_state> active_sheet;
  std::shared_ptr<plainroot_toolkit_file_chooser_state> active_file_chooser;
  uint64_t file_chooser_restore_focus_id = 0;
  bool file_chooser_completed_before_wayland_dispatch = false;
  plainroot_render_image_id about_logo_image_id = 0;
  uint64_t about_logo_image_revision = 0;
  void *user_data = nullptr;
  void *ready_user_data = nullptr;
  plainroot_toolkit_window_ready_fn first_frame_callback = nullptr;
  void *first_frame_user_data = nullptr;
  plainroot_toolkit_window_ready_fn frame_ready_callback = nullptr;
  void *frame_ready_user_data = nullptr;
  void *resize_user_data = nullptr;
  void *presentation_user_data = nullptr;
  std::string title;
  std::string app_id;
  std::vector<plainroot_toolkit_shortcut_entry> shortcuts;
  std::vector<plainroot_toolkit_shortcut_entry> modal_shortcuts;
  std::unordered_set<uint32_t> held_key_codes;
  plainroot_wayland_event_v1 repeating_key{};
  std::chrono::steady_clock::time_point key_repeat_deadline{};
  bool key_repeat_active = false;
  bool compose_initialized = false, ime_entered = false;
  uint64_t compose_field = 0;
  std::shared_ptr<xkb_compose_state> compose;
  uint64_t id = 0;
  uint64_t generation = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t buffer_width = 0;
  uint32_t buffer_height = 0;
  uint32_t minimum_width = 0;
  uint32_t minimum_height = 0;
  float content_max_width = 0.0F;
  float scale = 1.0F;
  float clear_color[4]{};
  bool clear_color_uses_ui_theme = false;
  bool transparent_layer = false;
  float pointer_x = 0.0F;
  float pointer_y = 0.0F;
  bool pointer_button_down = false;
  bool configured = false;
  bool suspended = false;
  bool ready_callback_called = false;
  bool has_presented_frame = false;
  bool renderer_instance_ready = false;
  bool renderer_surfaces_prepared = false;
  bool renderer_initializing = false;
  bool renderer_ready = false;
  bool renderer_init_profiled = false;
  std::chrono::steady_clock::time_point renderer_init_started{};
  bool keyboard_focused = false;
  bool close_request_received = false;
  bool close_deferred = false;
  bool destroy_deferred = false;
  bool closed = false;
  // Tracks the Wayland request independently of a successfully presented
  // frame. On acquire/recreate retries, the request remains armed until the
  // next surface commit can satisfy it.
  bool frame_callback_armed = false;
  bool frame_pending = false;
  // Render/present runs on a private per-window worker. Only the owner thread
  // changes render_in_flight and frame pacing state; the worker communicates
  // through renderer_completion and the application's eventfd.
  bool render_in_flight = false;
  uint64_t frame_ready_sequence = 0;
  uint64_t command_revision = 1;
  uint64_t render_sequence = 0;
  uint64_t a01_refresh_ordinal = 0;
  uint64_t a01_command_refresh_ordinal = 0;
  uint64_t a01_queue_attempt_ordinal = 0;
  std::mutex renderer_worker_mutex;
  std::condition_variable renderer_worker_condition;
  std::mutex renderer_api_mutex;
  std::thread renderer_worker;
  std::optional<plainroot_toolkit_renderer_frame_job> pending_renderer_job;
  std::optional<plainroot_toolkit_renderer_completion> renderer_completion;
  bool renderer_worker_stop = false;
  uint64_t profile_frame_sequence = 0;
  uint64_t profile_frame_callback_sequence = 0;
  bool profile_initial_configure_logged = false;
  bool external_animation_active = false;
  std::chrono::steady_clock::time_point external_animation_deadline{};
  // Target snapshots may change while graphics waits for presentation fences.
  // Reconcile the latest snapshot before submitting its generation or scale.
  bool renderer_reconcile_pending = false;
  // Owner-thread deadline for pending reconciliation or an unavailable frame.
  std::optional<std::chrono::steady_clock::time_point> render_retry_at;
  std::chrono::milliseconds unavailable_frame_retry_delay{};

  void reset_unavailable_frame_retry() {
    if (unavailable_frame_retry_delay.count() == 0) return;
    render_retry_at.reset();
    unavailable_frame_retry_delay = {};
  }
  bool dirty = true;
  bool ui_refresh_pending = false;
  bool animation_tick_initialized = false;
  bool snackbar_deadline_active = false;
  std::chrono::steady_clock::time_point last_animation_tick{};
  std::chrono::steady_clock::time_point snackbar_expires_at{};

  ~plainroot_toolkit_window();
};

struct plainroot_toolkit_posted_task {
  plainroot_toolkit_application_task_fn callback = nullptr;
  plainroot_toolkit_application_task_destroy_fn destroy = nullptr;
  void *user_data = nullptr;
};

namespace plainroot::toolkit {
struct StateStoreDispatcher;
}

struct plainroot_toolkit_application {
  plainroot_wayland_display *display = nullptr;
  _GMainContext *main_context = nullptr;
  int wake_fd = -1;
  // Window callbacks can create other windows during event and render dispatch.
  std::list<std::unique_ptr<plainroot_toolkit_window>> windows;
  plainroot_toolkit_window *input_window = nullptr;
  uint32_t input_serial = 0;
  plainroot_settings_client *settings_client = nullptr;
  // Window-owned registrations are derived from live windows.
  std::vector<plainroot_ui_context *> explicit_theme_contexts;
  std::string active_theme_id;
  std::string theme_override_id;
  std::unordered_map<plainroot_ui_context *, std::string> theme_targets;
  std::string active_theme_bundle;
  uint32_t active_bundle_variant = PLAINROOT_UI_THEME_VARIANT_FOLLOW_ACTIVE;
  std::string active_color_scheme;
  plainroot_ui_theme_v5 active_theme_snapshot{};
  bool active_theme_loaded = false;
  bool desktop_theme_observed = false;
  int32_t active_theme_variant = 0; // 0 follows bundle, 1 light, 2 dark
  bool follows_active_theme = true;
  bool keep_alive = false;
  bool outputs_changed = false;
  bool notifying_outputs_changed = false;
  plainroot_toolkit_outputs_changed_fn outputs_changed_callback = nullptr;
  void *outputs_changed_user_data = nullptr;
  std::vector<plainroot_toolkit_shortcut_entry> shortcuts;
  std::optional<plainroot_toolkit_about_info_data> about_info;
  uint64_t about_info_revision = 0;
  bool running = false;
  std::atomic<bool> shutting_down{false};
  bool dispatching = false;
  int32_t key_repeat_rate = 0;
  int32_t key_repeat_delay = 0;
  bool quit_requested = false;
  bool animations_active = false;
  bool animation_deadline_active = false;
  std::chrono::steady_clock::time_point animation_deadline{};
  std::thread::id owner_thread;
  std::mutex posted_tasks_mutex;
  std::deque<plainroot_toolkit_posted_task> posted_tasks;
  std::vector<std::shared_ptr<plainroot::toolkit::StateStoreDispatcher>>
      state_stores;

  ~plainroot_toolkit_application();
};

namespace plainroot::toolkit {

inline void notify_first_frame(plainroot_toolkit_window *window) {
  if (window->closed || !window->has_presented_frame || window->frame_pending)
    return;
  if (const auto callback = std::exchange(window->first_frame_callback, nullptr))
    callback(window->first_frame_user_data, window);
}

inline plainroot_toolkit_result_v1 renderer_failure_result(
    const plainroot_toolkit_window *window) {
  return window != nullptr && window->renderer != nullptr &&
                 plainroot_gfx_vulkan_renderer_device_lost(window->renderer)
             ? PLAINROOT_TOOLKIT_RESULT_DEVICE_LOST
             : PLAINROOT_TOOLKIT_RESULT_GRAPHICS_ERROR;
}

void set_error(char *buffer, size_t size, const char *message);
bool a01_trace_enabled() noexcept;
const char *a01_trace_run_id() noexcept;
void a01_trace_event(const char *format, ...) noexcept;
bool on_owner_thread(const plainroot_toolkit_application *application);
void detach_application_state_stores(
    plainroot_toolkit_application *application) noexcept;
void dispatch_settings(plainroot_toolkit_application *application);
void sync_window_theme(plainroot_toolkit_window &window);
bool profile_enabled();
bool transient_blocks_input(const plainroot_toolkit_window *window);
uint64_t focused_control_id(plainroot_ui_context *context);
void focus_control(plainroot_ui_context *context, uint64_t id);
void initialize_dialog_focus(plainroot_toolkit_window *dialog);
void attach_modal_dialog(plainroot_toolkit_window *parent, plainroot_toolkit_window *dialog);
void detach_modal_dialog(plainroot_toolkit_window *dialog);
void sync_text_input(plainroot_toolkit_window* window, bool from_ime = false);
void record_profile_loop(double milliseconds);
void record_profile_render(double milliseconds);
void record_profile_frame_submitted(plainroot_toolkit_window *window,
                                    uint32_t frame_flags,
                                    uint64_t presentation_sequence);
void record_profile_window_configured(plainroot_toolkit_window *window);
void record_profile_frame_ready(plainroot_toolkit_window *window);
plainroot_toolkit_result_v1
dispatch_events(plainroot_toolkit_application *application,
                int timeout_milliseconds, char *error_buffer,
                size_t error_buffer_size);
void cancel_pointer_gesture(plainroot_toolkit_window *window);
void dispatch_pointer_gesture(plainroot_toolkit_window *window, const plainroot_wayland_event_v1 &event);
plainroot_toolkit_result_v1
process_event(plainroot_toolkit_application *application,
              const plainroot_wayland_event_v1 &event, char *error_buffer,
              size_t error_buffer_size);
plainroot_toolkit_result_v1
initialize_window_renderer(plainroot_toolkit_window *window, char *error_buffer,
                           size_t error_buffer_size);
plainroot_toolkit_result_v1 prepare_window_renderer_surfaces(
    plainroot_toolkit_window *window, char *error_buffer,
    size_t error_buffer_size);
plainroot_toolkit_result_v1 refresh_window_ui(plainroot_toolkit_window *window,
                                            char *error_buffer,
                                            size_t error_buffer_size);
plainroot_toolkit_result_v1 request_window_ui_refresh(
    plainroot_toolkit_window *window, char *error_buffer,
    size_t error_buffer_size);
plainroot_toolkit_result_v1 expire_window_snackbar_if_due(
    plainroot_toolkit_window *window,
    std::chrono::steady_clock::time_point now, bool *expired,
    char *error_buffer, size_t error_buffer_size);
plainroot_toolkit_result_v1 draw_window(plainroot_toolkit_window *window,
                                      char *error_buffer,
                                      size_t error_buffer_size);
void close_window_backend(plainroot_toolkit_window *window);
bool start_window_renderer_worker(plainroot_toolkit_window *window,
                                  char *error_buffer,
                                  size_t error_buffer_size);
bool queue_window_renderer_initialization(plainroot_toolkit_window *window,
                                          char *error_buffer,
                                          size_t error_buffer_size);
void stop_window_renderer_worker(plainroot_toolkit_window *window) noexcept;
plainroot_toolkit_result_v1 queue_window_renderer_frame(
    plainroot_toolkit_window *window,
    const plainroot_gfx_vulkan_frame_v2 &frame,
    uint64_t presentation_sequence, char *error_buffer,
    size_t error_buffer_size);
plainroot_toolkit_result_v1 dispatch_renderer_completions(
    plainroot_toolkit_application *application, char *error_buffer,
    size_t error_buffer_size) noexcept;
void dismiss_active_dialog(plainroot_toolkit_window *window, bool notify);
void dismiss_active_sheet(plainroot_toolkit_window *window, bool notify);
void dismiss_active_file_chooser(plainroot_toolkit_window *window, bool notify);
plainroot_ui_rect_v1 window_content_bounds(
    const plainroot_toolkit_window *window);
void notify_window_resize(plainroot_toolkit_window *window);
void navigation_host_on_resize(plainroot_toolkit_navigation_host *host,
                               uint32_t width);
void navigation_host_detach_window(plainroot_toolkit_navigation_host *host,
                                   plainroot_toolkit_window *window);
void close_navigation_drawer(plainroot_toolkit_navigation_host *host);
void finalize_deferred_closes(plainroot_toolkit_application *application);
plainroot_toolkit_result_v1
run_posted_tasks(plainroot_toolkit_application *application, char *error_buffer,
                 size_t error_buffer_size) noexcept;
bool valid_shortcut_key(uint32_t key);
uint32_t ui_key_from_wayland(const plainroot_wayland_event_v1 &event);
uint32_t shortcut_key_from_wayland(const plainroot_wayland_event_v1 &event);
uint32_t shortcut_modifiers_from_wayland(uint32_t modifiers);
bool invoke_shortcut(plainroot_toolkit_application *application,
                     plainroot_toolkit_window *window, uint32_t key,
                     uint32_t modifiers, bool repeated,
                     uint32_t required_flags = 0);

} // namespace plainroot::toolkit

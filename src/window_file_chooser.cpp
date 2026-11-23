#include "internal.hpp"
#include "window_file_chooser_portal.hpp"

#include <glib.h>

#include <cstring>
#include <string_view>
#include <utility>

using plainroot::toolkit::file_chooser::start_portal_request;

namespace {

using ChooserState = plainroot_toolkit_file_chooser_state;

bool valid_utf8(const char *value, uint32_t length, bool required,
                uint32_t maximum = 4096U) {
  if (length > maximum || (required && length == 0U) ||
      (length != 0U &&
       (value == nullptr || std::memchr(value, '\0', length) != nullptr)))
    return false;
  return length == 0U || g_utf8_validate(value, length, nullptr);
}

bool same_text(const char *left, uint32_t left_length,
               const char *right, uint32_t right_length) {
  return left_length == right_length &&
         (left_length == 0U ||
          std::memcmp(left, right, left_length) == 0);
}

bool valid_native_path(const char *path, uint32_t length) {
  return length == 0U ||
         (path != nullptr && length <= 65535U && path[0] == '/' &&
          std::memchr(path, '\0', length) == nullptr);
}

bool valid_basename(const char *name, uint32_t length) {
  if (length == 0U) return true;
  const std::string_view value(name, length);
  return value != "." && value != ".." &&
         value.find('/') == std::string_view::npos;
}

bool valid_save_files_basename(const char *name, uint32_t length) {
  if (name == nullptr || length == 0U ||
      length > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_BASENAME_BYTES ||
      std::memchr(name, '\0', length) != nullptr)
    return false;
  const std::string_view value(name, length);
  return value != "." && value != ".." &&
         value.find('/') == std::string_view::npos;
}

void copy_options_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_options_v1 &options) {
  state.mode = options.mode;
  state.title.assign(options.title_utf8, options.title_length);
  if (options.accept_label_length != 0U)
    state.accept_label.assign(options.accept_label_utf8,
                              options.accept_label_length);
  if (options.initial_folder_length != 0U)
    state.initial_folder.assign(options.initial_folder_bytes,
                                options.initial_folder_length);
  if (options.suggested_name_length != 0U)
    state.suggested_name.assign(options.suggested_name_utf8,
                                options.suggested_name_length);
  state.allow_multiple = options.allow_multiple;
  state.filters.reserve(options.filter_count);
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &source = options.filters[index];
    ChooserState::Filter filter;
    filter.name.assign(source.name_utf8, source.name_length);
    filter.patterns.reserve(source.pattern_count);
    for (uint32_t pattern = 0; pattern < source.pattern_count; ++pattern)
      filter.patterns.push_back(
          {PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_GLOB,
           source.patterns_utf8[pattern]});
    state.filters.push_back(std::move(filter));
  }
}

bool valid_file_chooser_base_options(
    const plainroot_toolkit_file_chooser_options_v1 &options) {
  if (options.struct_size < sizeof(options) ||
      !valid_utf8(options.title_utf8, options.title_length, true) ||
      !valid_utf8(options.accept_label_utf8, options.accept_label_length,
                  false) ||
      !valid_native_path(options.initial_folder_bytes,
                         options.initial_folder_length) ||
      options.allow_multiple > 1U ||
      options.filter_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTERS ||
      (options.filter_count != 0U && options.filters == nullptr) ||
      options.mode < PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES ||
      options.mode > PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE ||
      (options.allow_multiple != 0U &&
       options.mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES) ||
      (options.mode == PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       (!valid_utf8(options.suggested_name_utf8,
                    options.suggested_name_length, false) ||
        !valid_basename(options.suggested_name_utf8,
                        options.suggested_name_length))) ||
      (options.mode != PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE &&
       options.suggested_name_length != 0U))
    return false;

  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &filter = options.filters[index];
    if (filter.struct_size < sizeof(filter) ||
        !valid_utf8(filter.name_utf8, filter.name_length, true, 512U) ||
        filter.pattern_count == 0U ||
        filter.pattern_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTER_PATTERNS ||
        filter.patterns_utf8 == nullptr)
      return false;
    for (uint32_t pattern = 0; pattern < filter.pattern_count; ++pattern) {
      const char *value = filter.patterns_utf8[pattern];
      if (value == nullptr || *value == '\0' || std::strlen(value) > 4096U ||
          !g_utf8_validate(value, -1, nullptr))
        return false;
    }
  }
  return true;
}

bool valid_file_chooser_v2_options(
    const plainroot_toolkit_file_chooser_options_v2 &options) {
  if (options.struct_size < sizeof(options) || options.base_options == nullptr ||
      !valid_file_chooser_base_options(*options.base_options) ||
      options.base_options->filter_count != 0U ||
      options.base_options->filters != nullptr ||
      options.filter_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTERS ||
      (options.filter_count != 0U && options.filters == nullptr) ||
      options.choice_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICES ||
      (options.choice_count != 0U && options.choices == nullptr))
    return false;
  if (options.initial_filter_index !=
          PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER &&
      options.initial_filter_index >= options.filter_count)
    return false;
  if (options.filter_count == 0U &&
      options.initial_filter_index !=
          PLAINROOT_TOOLKIT_FILE_CHOOSER_NO_FILTER)
    return false;

  uint32_t total_patterns = 0U;
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &filter = options.filters[index];
    if (filter.struct_size < sizeof(filter) ||
        !valid_utf8(filter.name_utf8, filter.name_length, true, 512U) ||
        filter.pattern_count == 0U ||
        filter.pattern_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_FILTER_PATTERNS ||
        filter.patterns == nullptr ||
        filter.pattern_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_FILTER_PATTERNS -
                total_patterns)
      return false;
    total_patterns += filter.pattern_count;
    for (uint32_t pattern_index = 0;
         pattern_index < filter.pattern_count; ++pattern_index) {
      const auto &pattern = filter.patterns[pattern_index];
      if (pattern.struct_size < sizeof(pattern) ||
          pattern.type > PLAINROOT_TOOLKIT_FILE_CHOOSER_PATTERN_MIME_TYPE ||
          !valid_utf8(pattern.value_utf8, pattern.value_length, true))
        return false;
    }
  }

  uint32_t total_options = 0U;
  for (uint32_t index = 0; index < options.choice_count; ++index) {
    const auto &choice = options.choices[index];
    if (choice.struct_size < sizeof(choice) ||
        !valid_utf8(choice.id_utf8, choice.id_length, true) ||
        !valid_utf8(choice.label_utf8, choice.label_length, true) ||
        !valid_utf8(choice.initial_value_utf8, choice.initial_value_length,
                    false) ||
        choice.option_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_CHOICE_OPTIONS ||
        choice.option_count >
            PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_TOTAL_CHOICE_OPTIONS -
                total_options ||
        (choice.option_count != 0U && choice.options == nullptr))
      return false;
    for (uint32_t previous = 0; previous < index; ++previous) {
      const auto &other = options.choices[previous];
      if (same_text(choice.id_utf8, choice.id_length,
                    other.id_utf8, other.id_length))
        return false;
    }
    total_options += choice.option_count;

    bool initial_value_found = choice.initial_value_length == 0U;
    for (uint32_t option_index = 0; option_index < choice.option_count;
         ++option_index) {
      const auto &option = choice.options[option_index];
      if (option.struct_size < sizeof(option) ||
          !valid_utf8(option.value_utf8, option.value_length, true) ||
          !valid_utf8(option.label_utf8, option.label_length, true))
        return false;
      if (same_text(choice.initial_value_utf8, choice.initial_value_length,
                    option.value_utf8, option.value_length))
        initial_value_found = true;
      for (uint32_t previous = 0; previous < option_index; ++previous) {
        const auto &other = choice.options[previous];
        if (same_text(option.value_utf8, option.value_length,
                      other.value_utf8, other.value_length))
          return false;
      }
    }
    if (choice.option_count == 0U) {
      const std::string_view initial(choice.initial_value_utf8 == nullptr
                                         ? ""
                                         : choice.initial_value_utf8,
                                     choice.initial_value_length);
      if (!initial.empty() && initial != "true" && initial != "false")
        return false;
    } else if (!initial_value_found) {
      return false;
    }
  }
  return true;
}

void copy_options_v2_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_options_v2 &options) {
  copy_options_to_state(state, *options.base_options);
  state.filters.clear();
  state.filters.reserve(options.filter_count);
  state.initial_filter_index = options.initial_filter_index;
  for (uint32_t index = 0; index < options.filter_count; ++index) {
    const auto &source = options.filters[index];
    ChooserState::Filter filter;
    filter.name.assign(source.name_utf8, source.name_length);
    filter.patterns.reserve(source.pattern_count);
    for (uint32_t pattern_index = 0;
         pattern_index < source.pattern_count; ++pattern_index) {
      const auto &pattern = source.patterns[pattern_index];
      filter.patterns.push_back(
          {pattern.type,
           std::string(pattern.value_utf8, pattern.value_length)});
    }
    state.filters.push_back(std::move(filter));
  }
  state.choices.reserve(options.choice_count);
  for (uint32_t index = 0; index < options.choice_count; ++index) {
    const auto &source = options.choices[index];
    ChooserState::Choice choice;
    choice.id.assign(source.id_utf8, source.id_length);
    choice.label.assign(source.label_utf8, source.label_length);
    if (source.initial_value_length != 0U)
      choice.initial_value.assign(source.initial_value_utf8,
                                  source.initial_value_length);
    choice.options.reserve(source.option_count);
    for (uint32_t option_index = 0; option_index < source.option_count;
         ++option_index) {
      const auto &option = source.options[option_index];
      choice.options.push_back(
          {std::string(option.value_utf8, option.value_length),
           std::string(option.label_utf8, option.label_length)});
    }
    state.choices.push_back(std::move(choice));
  }
}

void copy_save_files_options_to_state(
    ChooserState &state,
    const plainroot_toolkit_file_chooser_save_files_options_v1 &options) {
  state.mode = PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILES;
  state.title.assign(options.title_utf8, options.title_length);
  if (options.accept_label_length != 0U)
    state.accept_label.assign(options.accept_label_utf8,
                              options.accept_label_length);
  if (options.initial_folder_length != 0U)
    state.initial_folder.assign(options.initial_folder_bytes,
                                options.initial_folder_length);
  state.save_files.reserve(options.file_count);
  for (uint32_t index = 0; index < options.file_count; ++index) {
    const auto &file = options.files[index];
    state.save_files.emplace_back(file.bytes, file.length);
  }
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr ||
      completed == nullptr || !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_file_chooser_base_options(*options))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed = completed;
    state->user_data = user_data;
    copy_options_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_file_chooser_v2(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_options_v2 *options,
    plainroot_toolkit_file_chooser_completed_v2_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr || completed == nullptr ||
      !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_file_chooser_v2_options(*options))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed_v2 = completed;
    state->user_data = user_data;
    copy_options_v2_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_save_files_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_file_chooser_save_files_options_v1 *options,
    plainroot_toolkit_file_chooser_completed_fn completed, void *user_data) {
  using namespace plainroot::toolkit;
  if (window == nullptr || window->application == nullptr || window->closed ||
      options == nullptr || options->struct_size < sizeof(*options) ||
      completed == nullptr || !on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      !valid_utf8(options->title_utf8, options->title_length, true) ||
      !valid_utf8(options->accept_label_utf8, options->accept_label_length,
                  false) ||
      !valid_native_path(options->initial_folder_bytes,
                         options->initial_folder_length) ||
      options->file_count == 0U ||
      options->file_count > PLAINROOT_TOOLKIT_FILE_CHOOSER_MAX_SAVE_FILES ||
      options->files == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  for (uint32_t index = 0; index < options->file_count; ++index) {
    const auto &file = options->files[index];
    if (file.struct_size < sizeof(file) ||
        !valid_save_files_basename(file.bytes, file.length))
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  }

  try {
    auto state = std::make_shared<plainroot_toolkit_file_chooser_state>();
    state->window = window;
    state->application = window->application;
    state->completed = completed;
    state->user_data = user_data;
    copy_save_files_options_to_state(*state, *options);
    window->active_file_chooser = state;
    start_portal_request(state);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_cancel_file_chooser_v1(
    plainroot_toolkit_window *window) {
  if (window == nullptr || window->application == nullptr ||
      !plainroot::toolkit::on_owner_thread(window->application))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (window->active_file_chooser == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;
  plainroot::toolkit::file_chooser::complete_chooser(
      window->active_file_chooser,
                   PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {}, nullptr, true);
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

namespace plainroot::toolkit {

void dismiss_active_file_chooser(plainroot_toolkit_window *window,
                                 bool notify) {
  if (window == nullptr || window->active_file_chooser == nullptr) return;
  const auto state = window->active_file_chooser;
  state->notify = notify;
  file_chooser::complete_chooser(state, PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED, {}, nullptr,
                   true);
}

} // namespace plainroot::toolkit

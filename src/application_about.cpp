#include "internal.hpp"

#include <cstring>
#include <string_view>
#include <utility>

namespace {

bool valid_utf8(std::string_view value) noexcept {
  size_t index = 0;
  while (index < value.size()) {
    const auto first = static_cast<uint8_t>(value[index]);
    if (first <= 0x7f) {
      ++index;
      continue;
    }
    size_t continuation_count = 0;
    uint32_t codepoint = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      continuation_count = 1;
      codepoint = first & 0x1f;
    } else if (first >= 0xe0 && first <= 0xef) {
      continuation_count = 2;
      codepoint = first & 0x0f;
    } else if (first >= 0xf0 && first <= 0xf4) {
      continuation_count = 3;
      codepoint = first & 0x07;
    } else {
      return false;
    }
    if (index + continuation_count >= value.size())
      return false;
    for (size_t offset = 1; offset <= continuation_count; ++offset) {
      const auto next = static_cast<uint8_t>(value[index + offset]);
      if ((next & 0xc0) != 0x80)
        return false;
      codepoint = (codepoint << 6) | (next & 0x3f);
    }
    if ((continuation_count == 1 && codepoint < 0x80) ||
        (continuation_count == 2 && codepoint < 0x800) ||
        (continuation_count == 3 && codepoint < 0x10000) ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff) || codepoint > 0x10ffff)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool copy_text(const char *source, uint32_t length, bool required,
               size_t maximum_bytes, size_t *total_bytes, std::string *output) {
  if (total_bytes == nullptr || output == nullptr)
    return false;
  if (length == 0) {
    output->clear();
    return !required;
  }
  if (source == nullptr || length > maximum_bytes ||
      length > PLAINROOT_TOOLKIT_ABOUT_MAX_TOTAL_TEXT_BYTES - *total_bytes)
    return false;
  const std::string_view text(source, length);
  if (text.find('\0') != std::string_view::npos || !valid_utf8(text))
    return false;
  output->assign(text);
  *total_bytes += length;
  return true;
}

bool copy_logo(const plainroot_toolkit_image_data_v1 *source,
               plainroot_toolkit_about_info_data *output) {
  if (source == nullptr)
    return true;
  if (source->struct_size < sizeof(*source) || source->width == 0 ||
      source->height == 0 ||
      source->width > PLAINROOT_TOOLKIT_ABOUT_MAX_LOGO_DIMENSION ||
      source->height > PLAINROOT_TOOLKIT_ABOUT_MAX_LOGO_DIMENSION ||
      source->rgba == nullptr)
    return false;

  const size_t row_bytes = static_cast<size_t>(source->width) * 4;
  const size_t stride =
      source->row_stride == 0 ? row_bytes : source->row_stride;
  if (stride < row_bytes ||
      source->height - 1 > (SIZE_MAX - row_bytes) / stride)
    return false;
  const size_t required =
      static_cast<size_t>(source->height - 1) * stride + row_bytes;
  const size_t packed_size = row_bytes * source->height;
  if (source->byte_count < required ||
      packed_size > PLAINROOT_TOOLKIT_ABOUT_MAX_LOGO_BYTES)
    return false;

  output->logo_rgba.resize(packed_size);
  for (uint32_t row = 0; row < source->height; ++row) {
    std::memcpy(output->logo_rgba.data() + static_cast<size_t>(row) * row_bytes,
                source->rgba + static_cast<size_t>(row) * stride, row_bytes);
  }
  output->logo_width = source->width;
  output->logo_height = source->height;
  return true;
}

bool copy_about_info(const plainroot_toolkit_about_info_v1 *source,
                     plainroot_toolkit_about_info_data *output) {
  if (source == nullptr || output == nullptr ||
      source->struct_size < sizeof(*source) ||
      source->credit_count > PLAINROOT_TOOLKIT_ABOUT_MAX_CREDITS ||
      (source->credit_count != 0 && source->credits == nullptr))
    return false;

  size_t total_text_bytes = 0;
  if (!copy_text(source->application_name_utf8, source->application_name_length,
                 true, PLAINROOT_TOOLKIT_ABOUT_MAX_APPLICATION_NAME_BYTES,
                 &total_text_bytes, &output->application_name) ||
      !copy_text(source->version_utf8, source->version_length, true,
                 PLAINROOT_TOOLKIT_ABOUT_MAX_VERSION_BYTES, &total_text_bytes,
                 &output->version) ||
      !copy_text(source->copyright_utf8, source->copyright_length, false,
                 PLAINROOT_TOOLKIT_ABOUT_MAX_COPYRIGHT_BYTES, &total_text_bytes,
                 &output->copyright) ||
      !copy_text(source->summary_utf8, source->summary_length, false,
                 PLAINROOT_TOOLKIT_ABOUT_MAX_SUMMARY_BYTES, &total_text_bytes,
                 &output->summary))
    return false;

  output->credits.reserve(source->credit_count);
  for (uint32_t index = 0; index < source->credit_count; ++index) {
    const auto &credit = source->credits[index];
    if (credit.struct_size < sizeof(credit))
      return false;
    plainroot_toolkit_about_credit_data copied;
    if (!copy_text(credit.role_utf8, credit.role_length, true,
                   PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_ROLE_BYTES,
                   &total_text_bytes, &copied.role) ||
        !copy_text(credit.name_utf8, credit.name_length, true,
                   PLAINROOT_TOOLKIT_ABOUT_MAX_CREDIT_NAME_BYTES,
                   &total_text_bytes, &copied.name))
      return false;
    output->credits.push_back(std::move(copied));
  }
  return copy_logo(source->logo_rgba8, output);
}

void advance_about_info_revision(
    plainroot_toolkit_application *application) noexcept {
  application->about_info_revision =
      application->about_info_revision == UINT64_MAX
          ? 1
          : application->about_info_revision + 1;
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_application_set_about_info_v1(
    plainroot_toolkit_application *application,
    const plainroot_toolkit_about_info_v1 *info, char *error_buffer,
    size_t error_buffer_size) {
  if (application == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (!plainroot::toolkit::on_owner_thread(application))
    return PLAINROOT_TOOLKIT_RESULT_WRONG_THREAD;
  if (info == nullptr) {
    application->about_info.reset();
    advance_about_info_revision(application);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }

  try {
    plainroot_toolkit_about_info_data replacement;
    if (!copy_about_info(info, &replacement)) {
      plainroot::toolkit::set_error(
          error_buffer, error_buffer_size,
          "invalid About metadata, UTF-8 text, credit, or logo pixels");
      return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
    }
    application->about_info = std::move(replacement);
    advance_about_info_revision(application);
    return PLAINROOT_TOOLKIT_RESULT_OK;
  } catch (const std::bad_alloc &) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  "out of memory copying About metadata");
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    plainroot::toolkit::set_error(error_buffer, error_buffer_size,
                                  "unexpected failure copying About metadata");
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

#pragma once

#include <plainroot/i18n/i18n.h>

#include <array>
#include <charconv>
#include <string>

#define _(message)                                                             \
  plainroot_i18n_gettext_v1("plainroot-toolkit-showcase", message)

namespace showcase::i18n {

inline std::string format_number(double value,
                                uint32_t minimum_integer_digits = 1,
                                uint32_t minimum_fraction_digits = 0,
                                uint32_t maximum_fraction_digits = 0,
                                bool use_grouping = false) {
  std::array<char, 2048> buffer{};
  size_t length = 0;
  if (plainroot_i18n_format_number_for_tag_v1(
          nullptr, value, minimum_integer_digits, minimum_fraction_digits,
          maximum_fraction_digits, use_grouping ? 1U : 0U, buffer.data(),
          buffer.size(), &length) == PLAINROOT_I18N_RESULT_OK)
    return std::string(buffer.data(), length);

  std::array<char, 128> fallback{};
  const auto result = std::to_chars(fallback.data(),
                                    fallback.data() + fallback.size(), value,
                                    std::chars_format::general, 6);
  if (result.ec != std::errc{}) return "0";
  std::string text(fallback.data(), result.ptr);
  const size_t sign_offset = !text.empty() && text.front() == '-' ? 1U : 0U;
  const size_t integer_end = text.find_first_of(".eE", sign_offset);
  const size_t integer_length = (integer_end == std::string::npos
      ? text.size() : integer_end) - sign_offset;
  if (integer_length < minimum_integer_digits)
    text.insert(sign_offset, minimum_integer_digits - integer_length, '0');
  return text;
}

}  // namespace showcase::i18n

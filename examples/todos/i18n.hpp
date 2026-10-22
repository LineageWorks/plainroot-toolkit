#pragma once

#include <plainroot/i18n/i18n.h>

#include <array>
#include <charconv>
#include <string>

#define _(message) plainroot_i18n_gettext_v1("plainroot-toolkit-todos", message)

namespace todos::i18n {

inline std::string format_number(double value,
                                 uint32_t minimum_integer_digits = 1) {
  std::array<char, 128> buffer{};
  size_t length = 0;
  if (plainroot_i18n_format_number_for_tag_v1(
          nullptr, value, minimum_integer_digits, 0, 0, 0, buffer.data(),
          buffer.size(), &length) ==
      PLAINROOT_I18N_RESULT_OK)
    return std::string(buffer.data(), length);

  std::array<char, 64> fallback{};
  const auto result = std::to_chars(fallback.data(),
                                    fallback.data() + fallback.size(), value,
                                    std::chars_format::general, 6);
  if (result.ec != std::errc{}) return "0";
  return std::string(fallback.data(), result.ptr);
}

}  // namespace todos::i18n

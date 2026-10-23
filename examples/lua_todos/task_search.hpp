#pragma once

#include <string>
#include <string_view>

namespace plainroot::toolkit_lua_todos {

inline std::string ascii_lowercase(std::string_view value) {
  std::string result(value);
  for (char &character : result) {
    if (character >= 'A' && character <= 'Z')
      character = static_cast<char>(character - 'A' + 'a');
  }
  return result;
}

inline bool matches_task_search(std::string_view title,
                                std::string_view description,
                                std::string_view query) {
  // Keep the example's search policy locale-independent and allocation-bounded
  // by the toolkit's text limit; non-ASCII UTF-8 bytes still match exactly.
  if (query.empty())
    return true;
  const auto folded_query = ascii_lowercase(query);
  return ascii_lowercase(title).find(folded_query) != std::string::npos ||
         ascii_lowercase(description).find(folded_query) !=
             std::string::npos;
}

} // namespace plainroot::toolkit_lua_todos

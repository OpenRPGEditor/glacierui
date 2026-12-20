#pragma once
#include <string_view>

namespace glacier::translation {
enum class Format {
  Detect,
  Braces,
  Printf,
  Literal
};

bool matchingArguments(std::string_view source, std::string_view translated, Format format);
} // namespace glacier::translation

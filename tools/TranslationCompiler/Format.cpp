#include "Format.hpp"

#include <charconv>
#include <set>
#include <string>

namespace glacier::translation {
namespace {
using Signature = std::multiset<std::pair<unsigned, std::string>>;

struct Arguments {
  Signature values;
  unsigned automatic{};
  bool explicitIndex{};

  bool add(std::string_view index, std::string_view spec, bool oneBased = false) {
    unsigned position{};
    if (index.empty()) {
      if (explicitIndex) {
        return false;
      }

      position = automatic++;
    } else {
      if (automatic) {
        return false;
      }

      explicitIndex = true;
      const auto last = index.data() + index.size();
      const auto [end, error] = std::from_chars(index.data(), last, position);
      if (error != std::errc{} || end != last || (oneBased && !position)) {
        return false;
      }

      position -= oneBased;
    }

    values.emplace(position, spec);
    return true;
  }
};

bool braces(std::string_view text, Arguments& args) {
  for (size_t i = 0; i < text.size();) {
    const char c = text[i++];
    if (c != '{' && c != '}') {
      continue;
    }

    if (i < text.size() && text[i] == c) {
      ++i;
      continue;
    }

    if (c == '}') {
      return false;
    }

    const auto end = text.find_first_of(":}", i);
    if (end == text.npos) {
      return false;
    }

    const auto index = text.substr(i, end - i);
    i = end;
    if (text[i] == '}') {
      if (!args.add(index, {})) {
        return false;
      }

      ++i;
      continue;
    }

    const auto start = ++i;
    unsigned nestedArguments = 0;
    while (i < text.size() && text[i] != '}') {
      if (text[i] == '{') {
        const auto nested = text.find('}', i + 1);
        if (nested == text.npos) {
          return false;
        }

        const auto id = text.substr(i + 1, nested - i - 1);
        if (id.find_first_not_of("0123456789") != id.npos || id.empty() != index.empty()) {
          return false;
        }

        if (id.empty()) {
          ++nestedArguments;
        }

        i = nested;
      }

      ++i;
    }

    if (i == text.size() || !args.add(index, text.substr(start, i - start))) {
      return false;
    }

    args.automatic += nestedArguments;
    ++i;
  }

  return true;
}

bool percent(std::string_view text, Arguments& args) {
  while (!text.empty()) {
    const auto next = text.find('%');
    if (next == text.npos) {
      break;
    }

    text.remove_prefix(next + 1);
    if (text.starts_with('%')) {
      text.remove_prefix(1);
      continue;
    }

    const auto position = [&]() -> std::string_view {
      const auto end = text.find_first_not_of("0123456789");
      if (!end || end == text.npos || text[end] != '$') {
        return {};
      }

      const auto value = text.substr(0, end);
      text.remove_prefix(end + 1);
      return value;
    };

    const auto index = position();
    while (!text.empty() && std::string_view("-+ #0'").contains(text.front())) {
      text.remove_prefix(1);
    }

    for (int field = 0; field < 2; ++field) {
      if (field) {
        if (!text.starts_with('.')) {
          break;
        }

        text.remove_prefix(1);
      }

      if (text.starts_with('*')) {
        text.remove_prefix(1);
        if (!args.add(position(), "*", true)) {
          return false;
        }
      } else {
        while (!text.empty() && text.front() >= '0' && text.front() <= '9') {
          text.remove_prefix(1);
        }
      }
    }

    const auto length = text.find_first_not_of("hljztL");
    if (length == text.npos || length > 2 || !std::string_view("diouxXfFeEgGaAcspn").contains(text[length]) || !args.add(index, text.substr(0, length + 1), true)) {
      return false;
    }

    text.remove_prefix(length + 1);
  }

  return true;
}
} // namespace

bool matchingArguments(std::string_view source, std::string_view translated, Format format) {
  if (format == Format::Literal) {
    return true;
  }

  Arguments original;
  Arguments target;
  if (format == Format::Braces || (format == Format::Detect && (source.find_first_of("{}") != source.npos || translated.find_first_of("{}") != translated.npos))) {
    if (braces(source, original)) {
      return braces(translated, target) && original.values == target.values;
    }

    if (format == Format::Braces) {
      return false;
    }
  }

  original = {};
  if (format == Format::Printf || source.contains('%') || translated.contains('%')) {
    if (percent(source, original) && (format == Format::Printf || !original.values.empty())) {
      return percent(translated, target) && original.values == target.values;
    }

    return format != Format::Printf && (!percent(translated, target) || target.values.empty());
  }

  return true;
}
} // namespace glacier::translation

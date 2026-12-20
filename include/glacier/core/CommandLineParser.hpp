#pragma once

#include <algorithm>
#include <charconv>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace glacier {
class CommandLineParser {
public:
  struct Option {
    std::string name;
    std::string description;
    std::string parameter{};
    bool repeatable = false;
    std::string group{};
    std::string implicitValue{};
  };

  explicit CommandLineParser(std::string usage)
  : m_usage(std::move(usage)) {
    add({"--help", "Show this help and exit"});
  }

  void add(Option option) {
    m_options.push_back(std::move(option));
  }

  [[nodiscard]] std::string help() const {
    std::string text = m_usage + "\n\n";
    for (const auto& option : m_options) {
      auto label = option.name == "--help" ? std::string("-h, --help") : option.name;
      if (!option.parameter.empty()) {
        label += " " + option.parameter;
      }

      text += "  " + label + std::string(label.size() < 28 ? 28 - label.size() : 1, ' ') + option.description + "\n";
    }

    return text;
  }

  [[nodiscard]] bool parse(std::span<const char* const> args) {
    m_values.clear();
    m_positional.clear();
    m_error.clear();
    bool options = true;
    for (size_t i = 0; i < args.size(); ++i) {
      std::string_view token = args[i];
      if (options && token == "--") {
        options = false;
        continue;
      }

      if (!options || !token.starts_with('-') || token == "-") {
        if (!m_positional.empty()) {
          return fail("Unexpected argument " + std::string(token));
        }

        if (token.empty()) {
          return fail("Empty file name");
        }

        m_positional = token;
        continue;
      }

      const auto separator = token.find('=');
      const auto key = token.substr(0, separator);
      const auto it = std::ranges::find(m_options, key == "-h" ? "--help" : key, &Option::name);
      if (it == m_options.end()) {
        return fail("Unknown option " + std::string(key));
      }

      if (!it->repeatable && has(it->name)) {
        return fail("Repeated option " + it->name);
      }

      if (!it->group.empty()) {
        for (const auto& other : m_options) {
          if (other.group == it->group && other.name != it->name && has(other.name)) {
            return fail("Cannot combine " + other.name + " and " + it->name);
          }
        }
      }

      std::string_view value;
      if (it->parameter.empty()) {
        if (separator != token.npos) {
          return fail(it->name + " takes no value");
        }
      } else {
        if (separator != token.npos) {
          value = token.substr(separator + 1);
        } else if (!it->implicitValue.empty()) {
          value = it->implicitValue;
        } else if (i + 1 < args.size() && !std::string_view(args[i + 1]).starts_with('-')) {
          value = args[++i];
        }

        if (value.empty()) {
          return fail(it->name + " requires " + it->parameter);
        }
      }

      m_values.push_back({it->name, std::string(value)});
    }

    return true;
  }

  [[nodiscard]] bool parse(int argc, const char* const* argv) {
    return parse(argc > 1 ? std::span<const char* const>(argv + 1, size_t(argc - 1)) : std::span<const char* const>{});
  }

  [[nodiscard]] const std::string& positional() const {
    return m_positional;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

  [[nodiscard]] bool has(std::string_view key) const {
    return std::ranges::find(m_values, key, &Entry::name) != m_values.end();
  }

  [[nodiscard]] std::string_view selected(std::string_view group) const {
    for (const auto& option : m_options) {
      if (!group.empty() && option.group == group && has(option.name)) {
        return option.name;
      }
    }

    return {};
  }

  [[nodiscard]] std::string value(std::string_view key) const {
    auto it = std::ranges::find(m_values, key, &Entry::name);
    return it == m_values.end() ? std::string{} : it->value;
  }

  [[nodiscard]] std::vector<std::string> values(std::string_view key) const {
    std::vector<std::string> result;
    for (const auto& entry : m_values) {
      if (entry.name == key) {
        result.push_back(entry.value);
      }
    }

    return result;
  }

  [[nodiscard]] bool integer(std::string_view key, int& result, int minimum, int maximum) {
    if (!has(key)) {
      return true;
    }

    const auto text = value(key);
    int parsed{};
    const auto end = text.data() + text.size();
    const auto conversion = std::from_chars(text.data(), end, parsed);
    if (conversion.ec != std::errc{} || conversion.ptr != end || parsed < minimum || parsed > maximum) {
      return fail(std::string(key) + " requires an integer from " + std::to_string(minimum) + " to " + std::to_string(maximum));
    }

    result = parsed;
    return true;
  }

private:
  struct Entry {
    std::string name, value;
  };

  bool fail(std::string message) {
    m_error = std::move(message);
    return false;
  }

  std::string m_usage, m_error, m_positional;
  std::vector<Option> m_options;
  std::vector<Entry> m_values;
};
} // namespace glacier

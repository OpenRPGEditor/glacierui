#pragma once

#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace glacier {

// An in-memory settings tree. Slash-separated paths select nested properties,
// and numeric segments inside arrays select elements, e.g. "windows/0/width".
// Dots remain literal so existing layout and dock keys keep their meaning.
class Settings {
public:
  using Json = nlohmann::ordered_json;

  bool setValue(std::string_view path, Json value);
  bool appendValue(std::string_view path, Json value);

  template <typename T>
  bool setValue(std::string_view path, const T& value) {
    return setValue(path, Json(value));
  }

  template <typename T>
  bool appendValue(std::string_view path, const T& value) {
    return appendValue(path, Json(value));
  }

  [[nodiscard]] bool contains(std::string_view path) const;
  void remove(std::string_view path);
  void clear();

  template <typename T>
  [[nodiscard]] T getValue(std::string_view path, const T& fallback = {}) const {
    const auto* item = lookup(path);
    return item ? read<T>(*item).value_or(fallback) : fallback;
  }

  [[nodiscard]] size_t getArraySize(std::string_view path) const;

  template <typename T>
  [[nodiscard]] T getArrayElement(std::string_view path, size_t index, const T& fallback = {}) const {
    const auto* array = lookup(path);
    if (!array || !array->is_array() || index >= array->size()) {
      return fallback;
    }

    return read<T>((*array)[index]).value_or(fallback);
  }

  // String clients can also read native JSON numbers and legacy checkbox values.
  [[nodiscard]] std::string value(std::string_view path, std::string_view fallback = {}) const;

  [[nodiscard]] const Json& getJson() const noexcept {
    return m_entries;
  }

  [[nodiscard]] bool isDirty() const noexcept {
    return m_dirty;
  }

  // Objects merge recursively, while arrays and scalars replace whole values.
  bool merge(const Json& overrides);
  [[nodiscard]] std::string serialize() const;
  bool deserialize(std::string_view text);
  bool saveToFile(const std::filesystem::path& path) const;
  bool loadFromFile(const std::filesystem::path& path);

private:
  friend class SettingsManager;
  [[nodiscard]] const Json* lookup(std::string_view path) const;
  Json* ensure(std::string_view path);

  template <typename T>
  static std::optional<T> read(const Json& value) {
    if constexpr (std::is_same_v<T, Json>) {
      return value;
    } else if constexpr (std::is_same_v<T, bool>) {
      if (value.is_boolean()) {
        return value.get<bool>();
      }
    } else if constexpr (std::is_same_v<T, std::string>) {
      if (value.is_string()) {
        return value.get<std::string>();
      }
    } else if constexpr (std::is_enum_v<T>) {
      if (auto number = read<std::underlying_type_t<T>>(value)) {
        return static_cast<T>(*number);
      }
    } else if constexpr (std::is_integral_v<T>) {
      if (value.is_number_unsigned()) {
        const auto number = value.get<Json::number_unsigned_t>();
        if (std::in_range<T>(number)) {
          return static_cast<T>(number);
        }
      } else if (value.is_number_integer()) {
        const auto number = value.get<Json::number_integer_t>();
        if (std::in_range<T>(number)) {
          return static_cast<T>(number);
        }
      }
    } else if constexpr (std::is_floating_point_v<T>) {
      if (value.is_number()) {
        const auto number = value.get<double>();
        if (number >= std::numeric_limits<T>::lowest() && number <= std::numeric_limits<T>::max()) {
          return static_cast<T>(number);
        }
      }
    } else if constexpr (requires {
                           typename T::first_type;
                           typename T::second_type;
                         }) {
      if (value.is_array() && value.size() == 2) {
        auto first = read<typename T::first_type>(value[0]);
        auto second = read<typename T::second_type>(value[1]);
        if (first && second) {
          return T{std::move(*first), std::move(*second)};
        }
      }
    } else if constexpr (requires(T sequence, typename T::value_type item) { sequence.push_back(item); }) {
      if (!value.is_array()) {
        return {};
      }

      T result;
      for (const auto& item : value) {
        auto decoded = read<typename T::value_type>(item);
        if (!decoded) {
          return {};
        }

        result.push_back(std::move(*decoded));
      }

      return result;
    } else {
      static_assert(std::is_same_v<T, Json>, "Read custom settings as Settings::Json and validate their fields");
    }

    return {};
  }

  Json m_entries = Json::object();
  mutable bool m_dirty{};
};

} // namespace glacier

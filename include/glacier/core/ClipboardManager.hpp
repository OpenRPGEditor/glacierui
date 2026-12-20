#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
// Main-thread system clipboard. One binary payload can be offered under multiple
// MIME types, in priority order. Applications provide their own format names.
class ClipboardManager final {
public:
  using Types = std::vector<std::string>;
  static ClipboardManager& instance();
  ClipboardManager(const ClipboardManager&) = delete;
  ClipboardManager& operator=(const ClipboardManager&) = delete;

  bool set(const Types& types, std::string_view data);
  [[nodiscard]] std::optional<std::string> get(const Types& types) const;
  // Queries the available formats without requesting the payload.
  [[nodiscard]] bool has(const Types& types) const;

  bool setJson(const Types& types, const nlohmann::ordered_json& data);
  // Tries all compatible types in order, skipping malformed JSON.
  [[nodiscard]] std::optional<nlohmann::ordered_json> getJson(const Types& types) const;

  bool setText(std::string_view text);
  [[nodiscard]] std::optional<std::string> text() const;

private:
  ClipboardManager() = default;
};
} // namespace glacier

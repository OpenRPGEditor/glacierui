#include "glacier/core/ClipboardManager.hpp"
#include "../platform/Clipboard.hpp"

#include <algorithm>

namespace glacier {
namespace {
bool valid(const ClipboardManager::Types& types) {
  return !types.empty() && std::ranges::all_of(types, [](const std::string& type) {
    return !type.empty() && !type.contains('\0');
  });
}
} // namespace

ClipboardManager& ClipboardManager::instance() {
  static ClipboardManager clipboard;
  return clipboard;
}

bool ClipboardManager::set(const Types& types, std::string_view data) {
  return valid(types) && !data.empty() && platform::Clipboard::set(types, data);
}

std::optional<std::string> ClipboardManager::get(const Types& types) const {
  if (valid(types)) {
    for (const auto& type : types) {
      if (auto bytes = platform::Clipboard::get(type)) {
        return bytes;
      }
    }
  }

  return std::nullopt;
}

bool ClipboardManager::has(const Types& types) const {
  return valid(types) && platform::Clipboard::has(types);
}

bool ClipboardManager::setJson(const Types& types, const nlohmann::ordered_json& data) {
  if (data.is_discarded()) {
    return false;
  }

  return set(types, data.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace));
}

std::optional<nlohmann::ordered_json> ClipboardManager::getJson(const Types& types) const {
  if (!valid(types)) {
    return std::nullopt;
  }

  for (const auto& type : types) {
    auto bytes = platform::Clipboard::get(type);
    if (!bytes) {
      continue;
    }

    // Clipboard allocations can be padded. Interior zeroes are invalid JSON.
    while (!bytes->empty() && bytes->back() == '\0') {
      bytes->pop_back();
    }

    if (bytes->contains('\0')) {
      continue;
    }

    auto json = nlohmann::ordered_json::parse(*bytes, nullptr, false);
    if (!json.is_discarded()) {
      return json;
    }
  }

  return std::nullopt;
}

bool ClipboardManager::setText(std::string_view text) {
  return !text.contains('\0') && platform::Clipboard::setText(text);
}

std::optional<std::string> ClipboardManager::text() const {
  return platform::Clipboard::text();
}
} // namespace glacier

#pragma once

#include "glacier/core/ClipboardManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <algorithm>
#include <string_view>

namespace glacier::detail {
// Selection endpoints are UTF-8 byte offsets, always on code point boundaries.
inline size_t advanceText(std::string_view text, size_t pos, bool right) {
  do {
    if (right && pos < text.size()) {
      ++pos;
    } else if (!right && pos) {
      --pos;
    } else {
      break;
    }
  } while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80);
  return pos;
}

inline std::string_view selectedText(std::string_view text, size_t cursor, size_t anchor) {
  const auto [first, last] = std::minmax(cursor, anchor);
  return text.substr(first, last - first);
}

// Keep keyboard selection and clipboard behavior identical in both editors.
// Each owner performs its own replacement and emits one change notification.
inline bool editText(const render::InputEvent& event, std::string_view text, size_t& cursor, size_t& anchor, bool readOnly, auto replace) {
  using enum render::InputEventType;
  switch (event.type) {
  case KeySelectAll:
    anchor = 0;
    cursor = text.size();
    return true;
  case KeyLeft:
  case KeyRight: {
    const bool right = event.type == KeyRight;
    if (!event.shift && cursor != anchor) {
      cursor = right ? std::max(cursor, anchor) : std::min(cursor, anchor);
    } else {
      cursor = advanceText(text, cursor, right);
    }

    if (!event.shift) {
      anchor = cursor;
    }

    return true;
  }
  case KeyCopy:
  case KeyCut:
    if (cursor != anchor && (event.type == KeyCopy || !readOnly)) {
      const bool copied = ClipboardManager::instance().setText(selectedText(text, cursor, anchor));
      if (copied && event.type == KeyCut) {
        replace({});
      }
    }

    return true;
  case KeyPaste:
    if (!readOnly) {
      if (auto value = ClipboardManager::instance().text(); value && !value->empty()) {
        replace(*value);
      }
    }

    return true;
  case TextInput:
    if (!readOnly && !event.text.empty()) {
      replace(event.text);
    }

    return !readOnly;
  case KeyBackspace:
  case KeyDelete:
    if (readOnly) {
      return false;
    }

    if (anchor == cursor) {
      anchor = advanceText(text, cursor, event.type == KeyDelete);
    }

    if (anchor != cursor) {
      replace({});
    }

    return true;
  default:
    return false;
  }
}
} // namespace glacier::detail

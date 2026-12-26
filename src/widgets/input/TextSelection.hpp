#ifndef GLACIER_TEXT_SELECTION_HPP
#define GLACIER_TEXT_SELECTION_HPP

#include <cstddef>

#include "glacier/core/ClipboardManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <string_view>

namespace glacier::detail {
// Selection endpoints are UTF-8 byte offsets, always on code point boundaries.
inline size_t advanceText(std::string_view text, size_t pos, bool right) {
  while (true) {
    if (right && pos < text.size()) {
      ++pos;
    } else if (!right && pos != 0) {
      --pos;
    } else {
      break;
    }

    if (pos >= text.size() || (static_cast<unsigned char>(text.at(pos)) & 0xc0U) != 0x80U) {
      break;
    }
  }

  return pos;
}

inline std::string_view selectedText(std::string_view text, size_t cursor, size_t anchor) {
  const auto [first, last] = std::minmax(cursor, anchor);
  return text.substr(first, last - first);
}

// Resolve Shift+Delete inside the focused editor only. With no selection the
// editor keeps its normal forward-delete behavior and clipboard contents.
inline render::InputEventType textKey(const render::InputEvent& event, bool selected) noexcept {
  using enum render::InputEventType;
  return event.type == KeyDelete && event.shift && selected ? KeyCut : event.type;
}

// Keep keyboard selection and clipboard behavior identical in all editors.
// Each owner performs its own replacement and emits one change notification.
inline bool editText(const render::InputEvent& event, std::string_view text, size_t& cursor, size_t& anchor, bool readOnly, auto replace) {
  using enum render::InputEventType;
  const auto key = textKey(event, cursor != anchor);
  switch (key) {
  case KeySelectAll:
    anchor = 0;
    cursor = text.size();
    return true;
  case KeyLeft:
  case KeyRight: {
    const bool right = key == KeyRight;
    if (!event.shift && cursor != anchor) {
      cursor = right ? util::max(cursor, anchor) : util::min(cursor, anchor);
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
    if (cursor != anchor && (key == KeyCopy || !readOnly)) {
      const bool copied = ClipboardManager::instance().setText(selectedText(text, cursor, anchor));
      if (copied && key == KeyCut) {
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
      anchor = advanceText(text, cursor, key == KeyDelete);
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

#endif

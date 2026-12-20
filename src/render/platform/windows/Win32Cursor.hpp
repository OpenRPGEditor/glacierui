#pragma once

#include "glacier/core/Cursor.hpp"
#include <windows.h>

namespace glacier::render {
class Win32Cursor {
public:
  void apply(HWND window, Cursor::Shape shape);
  void refresh() const;

private:
  HCURSOR m_cursor{};
};
} // namespace glacier::render

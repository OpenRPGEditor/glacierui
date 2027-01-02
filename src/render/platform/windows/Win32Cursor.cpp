#include "Win32Cursor.hpp"
#include <array>

namespace glacier::render {
void Win32Cursor::apply(HWND window, Cursor::Shape shape) {
  static const std::array skTypes{IDC_ARROW, IDC_IBEAM, IDC_HAND, IDC_CROSS, IDC_SIZEALL, IDC_SIZEWE, IDC_SIZENS, IDC_SIZENWSE, IDC_SIZENESW, IDC_NO, IDC_WAIT, IDC_APPSTARTING};
  const auto index = static_cast<size_t>(shape);
  const auto cursor = LoadCursor(nullptr, index < skTypes.size() ? skTypes[index] : IDC_ARROW);
  if (cursor == m_cursor) {
    return;
  }

  m_cursor = cursor;
  POINT point{};
  RECT client{};
  if (GetCursorPos(&point) && WindowFromPoint(point) == window && ScreenToClient(window, &point) && GetClientRect(window, &client) && PtInRect(&client, point)) {
    refresh();
  }
}

void Win32Cursor::refresh() const {
  SetCursor(m_cursor ? m_cursor : LoadCursor(nullptr, IDC_ARROW));
}
} // namespace glacier::render

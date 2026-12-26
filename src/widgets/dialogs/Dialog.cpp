#include "glacier/widgets/dialogs/Dialog.hpp"

namespace glacier {
void Dialog::layoutIn(Rect area, Size desired) {
  const auto g = geometry();
  const float width = util::min(desired.width, area.width);
  const float height = util::min(desired.height, area.height);
  const float x = m_positioned ? g.x : area.x + (area.width - width) / 2;
  const float y = m_positioned ? g.y : area.y + (area.height - height) / 2;
  setGeometry({util::clamp(x, area.x, area.right() - width), util::clamp(y, area.y, area.bottom() - height), width, height});
}

bool Dialog::handleMove(const render::InputEvent& e, Rect area) {
  using enum render::InputEventType;
  if (!m_dragging && handleTitleBar(e)) {
    return true;
  }

  if (!isOpen() || !m_movable) {
    m_dragging = false;
    return false;
  }

  const auto g = geometry();
  if (e.type == MouseDown && e.button == 1 && Rect{g.x, g.y, g.width, TITLE_BAR_HEIGHT}.contains({e.x, e.y})) {
    m_dragging = true;
    m_offset = {e.x - g.x, e.y - g.y};
    return true;
  }

  if (!m_dragging) {
    return false;
  }

  if (e.type == FocusLost || e.type == KeyEscape || (e.type == MouseMove && e.leftButtonHeld == false)) {
    m_dragging = false;
    return true;
  }

  if (e.type == MouseMove || (e.type == MouseUp && e.button == 1)) {
    m_positioned = true;
    m_dragging = e.type != MouseUp;
    setGeometry({e.x - m_offset.x, e.y - m_offset.y, g.width, g.height});
    layoutIn(area, {g.width, g.height});
    return true;
  }

  return false;
}
} // namespace glacier

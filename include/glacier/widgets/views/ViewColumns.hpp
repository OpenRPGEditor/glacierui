#pragma once

#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/GripStyle.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cmath>
#include <vector>

namespace glacier::detail {
class ViewColumns {
public:
  void setWidth(int column, float value) {
    if (!std::isfinite(value))
      return;
    ensure(column).width = util::max(0.f, value);
  }
  void setAlignment(int column, Alignment alignment) { ensure(column).alignment = alignment == Alignment::Stretch ? Alignment::Leading : alignment; }
  Alignment alignment(int column) const noexcept { return column >= 0 && column < int(m_columns.size()) ? m_columns[column].alignment : Alignment::Leading; }
  float width(int column, int count, float available) const noexcept {
    if (column < 0 || column >= count || available <= 0)
      return 0;
    float fixed = 0;
    int flexible = count;
    for (int i = 0; i < count && i < int(m_columns.size()); ++i) {
      if (m_columns[i].width > 0) {
        fixed += m_columns[i].width;
        --flexible;
      }
    }
    // Preserve a usable strip for stretch columns even in a narrow dock.
    const float limit = available - flexible * util::min(24.f, available / count);
    if (column < int(m_columns.size()) && m_columns[column].width > 0)
      return m_columns[column].width * util::min(1.f, limit / fixed);
    return (available - util::min(limit, fixed)) / util::max(1, flexible);
  }
  void setResizable(bool on) {
    m_enabled = on;
    cancel();
  }
  bool resizable() const { return m_enabled; }
  void paintDivider(render::Renderer& renderer, const Theme& theme, int column, float x, Rect bounds, Color border) {
    auto& fade = ensure(column).fade;
    const auto grip = GripStyle::sample(renderer, theme, fade, m_hover == column, m_drag == column, border);
    const float pixel = renderer.pixelSize();
    const float width = std::round((3 + grip.hover + 2 * grip.held) / pixel) * pixel;
    const float left = std::round((x - width * .5f) / pixel) * pixel;
    grip.paint(renderer, {left, bounds.y, width, bounds.height}, true);
    if (m_drag == column || m_hover == column)
      renderer.requestCursor(Cursor::Shape::ResizeHorizontal);
  }
  void cancel() { m_drag = m_hover = m_fit = -1; }
  template <class Measure>
  void fit(Measure measure) {
    if (m_fit < 0)
      return;
    const int column = m_fit;
    m_fit = -1;
    resize(column, measure(column));
  }
  bool handle(Rect header, int count, const render::InputEvent& event) {
    using enum render::InputEventType;
    if (!m_enabled || header.height <= 0 || count < 2 || event.type == FocusLost || event.type == KeyEscape) {
      cancel();
      return false;
    }
    if (event.type == MouseLeave)
      m_hover = -1;
    if (m_drag >= 0 && (event.type == MouseMove || event.type == MouseUp)) {
      resize(m_drag, m_startWidth + event.x - m_press);
      if (event.type == MouseUp)
        m_drag = -1;
      return true;
    }
    if (event.type != MouseMove && event.type != MouseDown)
      return false;
    m_hover = -1;
    if (!header.contains({event.x, event.y}))
      return false;
    float x = header.x;
    for (int i = 0; i + 1 < count; ++i) {
      const float left = width(i, count, header.width);
      x += left;
      if (std::abs(event.x - x) > 4)
        continue;
      m_hover = i;
      if (event.type == MouseDown && event.button == 1) {
        m_pair = left + width(i + 1, count, header.width);
        // Keep one stretch column when the last flexible pair is resized.
        int flexible = 0;
        for (int j = 0; j < count; ++j)
          if (j >= int(m_columns.size()) || !m_columns[j].width)
            ++flexible;
        const bool flexLeft = !ensure(i).width;
        const bool flexRight = !ensure(i + 1).width;
        m_stretch = flexible && flexible == int(flexLeft) + int(flexRight) ? (flexRight ? i + 1 : i) : -1;
        m_press = event.x;
        m_startWidth = left;
        if (event.clicks >= 2)
          m_fit = i;
        else
          m_drag = i;
        return true;
      }
      break;
    }
    return false;
  }

private:
  struct Column {
    Transition<float> fade;
    float width{};
    Alignment alignment = Alignment::Leading;
  };
  Column& ensure(int i) {
    if (i >= int(m_columns.size()))
      m_columns.resize(i + 1);
    return m_columns[i];
  }
  void resize(int column, float requested) {
    if (m_pair <= 0)
      return;
    const float minimum = util::min(24.f, m_pair * .5f);
    const float value = util::clamp(requested, minimum, m_pair - minimum);
    setWidth(column, m_stretch == column ? 0.f : value);
    setWidth(column + 1, m_stretch == column + 1 ? 0.f : m_pair - value);
  }
  std::vector<Column> m_columns;
  bool m_enabled{};
  int m_drag{-1}, m_hover{-1}, m_fit{-1};
  int m_stretch{-1};
  float m_pair{}, m_press{}, m_startWidth{};
};
} // namespace glacier::detail

#pragma once

#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/GripStyle.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace glacier {
enum class ColumnResizeArea : std::uint8_t {
  FullHeight,
  HeaderOnly,
};

namespace detail {
inline ColumnResizeArea& columnResizeDefault() noexcept {
  static auto area = ColumnResizeArea::FullHeight;
  return area;
}

class ViewColumns {
public:
  void setWidth(int column, float value) {
    if (!std::isfinite(value)) {
      return;
    }

    ensure(column).width = util::max(0.f, value);
  }

  void setAlignment(int column, Alignment alignment) {
    ensure(column).alignment = alignment == Alignment::Stretch ? Alignment::Leading : alignment;
  }

  [[nodiscard]] Alignment alignment(int column) const noexcept {
    return column >= 0 && column < int(m_columns.size()) ? m_columns[column].alignment : Alignment::Leading;
  }

  [[nodiscard]] float width(int column, int count, float available) const noexcept {
    if (column < 0 || column >= count || available <= 0) {
      return 0;
    }

    float fixed = 0;
    int flexible = count;
    for (int i = 0; i < count && i < int(m_columns.size()); ++i) {
      if (m_columns[i].width > 0) {
        fixed += m_columns[i].width;
        --flexible;
      }
    }

    // Preserve a usable strip for stretch columns even in a narrow dock.
    const float limit = available - static_cast<float>(flexible) * util::min(24.f, available / static_cast<float>(count));
    if (column < int(m_columns.size()) && m_columns[column].width > 0) {
      return m_columns[column].width * util::min(1.f, limit / fixed);
    }

    return (available - util::min(limit, fixed)) / static_cast<float>(util::max(1, flexible));
  }

  void setResizable(bool on) {
    m_enabled = on;
    cancel();
  }

  [[nodiscard]] bool resizable() const {
    return m_enabled;
  }

  void setResizeArea(std::optional<ColumnResizeArea> area) {
    if (m_area != area) {
      m_area = area;
      cancel();
    }
  }

  [[nodiscard]] ColumnResizeArea resizeArea() const {
    return m_area.value_or(columnResizeDefault());
  }

  void paintDivider(render::Renderer& renderer, const Theme& theme, int column, float x, Rect bounds, Color border) {
    auto& fade = ensure(column).fade;
    const auto grip = GripStyle::sample(renderer, theme, fade, m_hover == column, m_drag == column, border);
    grip.paint(renderer, {x - 4, bounds.y, 8, bounds.height}, true);
    if (m_drag == column || m_hover == column) {
      renderer.requestCursor(Cursor::Shape::ResizeHorizontal);
    }
  }

  void cancel() {
    m_drag = m_hover = m_fit = -1;
  }

  template <class Measure>
  void fit(Measure measure) {
    if (m_fit < 0) {
      return;
    }

    const int column = m_fit;
    m_fit = -1;
    resize(column, measure(column));
  }

  bool handle(Rect bounds, float headerHeight, int count, const render::InputEvent& event) {
    using enum render::InputEventType;
    if (resizeArea() == ColumnResizeArea::HeaderOnly) {
      bounds.height = util::min(bounds.height, headerHeight);
    }

    if (!m_enabled || bounds.height <= 0 || bounds.width <= 0 || count < 2 || event.type == FocusLost || event.type == KeyEscape) {
      cancel();
      return false;
    }

    if (event.type == MouseLeave) {
      m_hover = -1;
    }

    if (m_drag >= count - 1 || (event.type == MouseMove && event.leftButtonHeld == false)) {
      m_drag = -1;
    }

    const Vec2 point{event.x, event.y};
    if (m_drag >= 0 && (event.type == MouseMove || (event.type == MouseUp && event.button == 1))) {
      resize(m_drag, m_startWidth + event.x - m_press);
      if (event.type == MouseUp) {
        m_drag = -1;
        m_hover = dividerAt(bounds, count, point);
      }

      return true;
    }

    if (event.type != MouseMove && event.type != MouseDown) {
      return false;
    }

    m_hover = dividerAt(bounds, count, point);
    if (m_hover < 0 || event.type != MouseDown || event.button != 1) {
      return false;
    }

    const int column = m_hover;
    m_startWidth = width(column, count, bounds.width);
    m_pair = m_startWidth + width(column + 1, count, bounds.width);
    // Keep one stretch column when the last flexible pair is resized.
    int flexible = 0;
    for (int i = 0; i < count; ++i) {
      if (i >= int(m_columns.size()) || m_columns[i].width == 0.f) {
        ++flexible;
      }
    }

    const bool flexLeft = ensure(column).width == 0.f;
    const bool flexRight = ensure(column + 1).width == 0.f;
    m_stretch = -1;
    if (flexible > 0 && flexible == static_cast<int>(flexLeft) + static_cast<int>(flexRight)) {
      m_stretch = flexRight ? column + 1 : column;
    }

    m_press = point.x;
    if (event.clicks >= 2) {
      m_fit = column;
    } else {
      m_drag = column;
    }

    return true;
  }

  [[nodiscard]] bool overDivider(Rect bounds, int count, Vec2 point) const {
    return m_enabled && dividerAt(bounds, count, point) >= 0;
  }

private:
  [[nodiscard]] int dividerAt(Rect bounds, int count, Vec2 point) const {
    if (!bounds.contains(point)) {
      return -1;
    }

    float x = bounds.x;
    for (int i = 0; i + 1 < count; ++i) {
      x += width(i, count, bounds.width);
      if (std::abs(point.x - x) <= 4) {
        return i;
      }
    }

    return -1;
  }

  std::optional<ColumnResizeArea> m_area;

  struct Column {
    Transition<float> fade;
    float width{};
    Alignment alignment = Alignment::Leading;
  };

  Column& ensure(int i) {
    if (i >= int(m_columns.size())) {
      m_columns.resize(i + 1);
    }

    return m_columns[i];
  }

  void resize(int column, float requested) {
    if (m_pair <= 0) {
      return;
    }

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
} // namespace detail

inline void setDefaultColumnResizeArea(ColumnResizeArea area) noexcept {
  detail::columnResizeDefault() = area;
}

[[nodiscard]] inline ColumnResizeArea defaultColumnResizeArea() noexcept {
  return detail::columnResizeDefault();
}
} // namespace glacier

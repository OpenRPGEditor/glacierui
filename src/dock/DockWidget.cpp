#include "glacier/dock/DockWidget.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier::dock {

DockWidget::DockWidget(std::string title, Widget* parent)
: Widget(parent, title)
, m_title(std::move(title)) {}

void DockWidget::setArea(DockArea area) {
  if (m_area == area) {
    return;
  }

  const bool wasFloating = isFloating();
  m_area = area;
  m_minimized = false;
  m_hoverMinimize = false;
  dockLocationChanged.emit(m_area);
  if (wasFloating != isFloating()) {
    floatingChanged.emit(isFloating());
  }
}

Rect DockWidget::headerRect(const Rect& bounds) const noexcept {
  const auto [header, body] = util::rectSplitVertical(bounds, skHeaderHeight, 0.0f);
  (void)body;
  return header;
}

Rect DockWidget::minimizeButtonRect(const Rect& bounds) const noexcept {
  const auto header = headerRect(bounds);
  if (!isFloating() || header.width < 72.f) {
    return {};
  }

  return {header.right() - 48.f, header.y, 24.f, header.height};
}

void DockWidget::setContentMargins(Margins margins) noexcept {
  m_contentMargins = {.left = util::max(0.0F, margins.left), .top = util::max(0.0F, margins.top), .right = util::max(0.0F, margins.right), .bottom = util::max(0.0F, margins.bottom)};
}

Rect DockWidget::contentRectFor(const Rect& bounds) const noexcept {
  const auto [header, body] = util::rectSplitVertical(bounds, skHeaderHeight, 0.0f);
  (void)header;
  return util::rectInset(body, m_contentMargins);
}

void DockWidget::renderInBounds(render::Renderer& renderer, const Theme& theme, const Rect& bounds, bool drawWindowFrame) {
  if (!isVisible() || isMinimized()) {
    return;
  }

  if (drawWindowFrame) {
    if (isFloating()) {
      renderer.drawDropShadow(bounds, theme.metrics.cornerRadius);
    }

    renderer.drawRect(bounds, theme.palette.surface, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  } else {
    renderer.drawRectFilled(bounds, theme.palette.surface, 0.0f);
  }

  const Rect header = headerRect(bounds);
  renderer.drawTitleBar(header, drawWindowFrame ? theme.metrics.cornerRadius : 0.f);
  const Size titleSize = renderer.measureText(m_title);
  const bool canToggle = header.width >= 72.f && (isFloating() || areaAllowed(m_allowedAreas, DockArea::Floating));
  const auto minimize = minimizeButtonRect(bounds);
  const float reserved = canToggle ? 24.f + minimize.width : 0.f;
  renderer.pushClipRect({header.x, header.y, header.width - reserved, header.height});
  const Vec2 titlePos{
      header.x + 8.0f,
      util::centerTextInRect(header, titleSize, 0.0f, 0.0f).y,
  };

  renderer.drawText(titlePos, m_title, theme.palette.titleText.value_or(theme.palette.textPrimary));
  renderer.popClipRect();

  if (minimize.width > 0) {
    if (m_hoverMinimize) {
      renderer.drawRectFilled(minimize.inset(Margins::uniform(2)), theme.palette.surfaceHover, 3.f);
    }

    const auto center = util::rectCenter(minimize);
    renderer.drawLine(center + Vec2{-5, 3}, center + Vec2{5, 3}, m_hoverMinimize ? theme.palette.accent : theme.palette.titleText.value_or(theme.palette.textPrimary), 1.5f);
  }

  if (canToggle) {
    const Rect icon{header.right() - 18.f, header.y + 7.f, 11.f, 10.f};
    if (isFloating()) {
      renderer.drawRectBorder(icon, theme.palette.textPrimary, 1.f);
      renderer.drawRectFilled({icon.x, icon.y, 4.f, icon.height}, theme.palette.accent);
    } else {
      renderer.drawRectBorder({icon.x + 2.f, icon.y - 2.f, icon.width, icon.height}, theme.palette.textSecondary, 1.f);
      renderer.drawRect(icon, theme.palette.surfaceHover, theme.palette.textPrimary, 0.f, 1.f);
    }
  }

  if (m_content) {
    const Rect contentRect = contentRectFor(bounds);
    renderer.pushClipRect(contentRect);
    m_content->setGeometry(contentRect);
    m_content->render(renderer, theme);
    renderer.popClipRect();
  }
}

void DockWidget::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible() || isMinimized()) {
    return;
  }

  const Rect bounds = isFloating() ? m_floatingBounds : geometry();
  renderInBounds(renderer, theme, bounds, true);
}

} // namespace glacier::dock

#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

namespace {

constexpr float kTabPaddingX = 28.0f;
constexpr float kTabSpacing = 3.0f;
constexpr float kAccentBarH = 2.0f;

} // namespace

TabWidget::TabWidget(Widget* parent)
: Widget(parent) {
  SizePolicy policy(SizePolicy::Expanding, SizePolicy::Expanding, SizePolicy::ControlType::TabWidget);
  setSizePolicy(policy);
}

int TabWidget::addTab(Widget* page, std::string title) {
  if (!page) {
    return -1;
  }
  m_tabs.push_back(Tab{page, std::move(title)});
  const int index = static_cast<int>(m_tabs.size()) - 1;
  page->setVisible(index == m_currentIndex);
  updateGeometry();
  return index;
}

void TabWidget::setCurrentIndex(int index) {
  if (m_tabs.empty()) {
    return;
  }
  const int clamped = util::clamp(index, 0, static_cast<int>(m_tabs.size()) - 1);
  if (clamped != m_currentIndex) {
    m_currentIndex = clamped;
    for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
      if (m_tabs[static_cast<std::size_t>(i)].page) {
        m_tabs[static_cast<std::size_t>(i)].page->setVisible(i == m_currentIndex);
      }
    }
    currentChanged.emit(m_currentIndex);
  }
}

Rect TabWidget::tabRect(int index) const noexcept {
  if (index < 0 || static_cast<std::size_t>(index) >= m_tabs.size()) {
    return {};
  }
  const float maxTotalW = util::max(1.0f, geometry().width);
  float naturalSum = 0.0f;
  for (std::size_t i = 0; i < m_tabs.size(); ++i) {
    naturalSum += util::max(72.0f, measureDefaultText(m_tabs[i].title).width + kTabPaddingX);
    if (i > 0) {
      naturalSum += kTabSpacing;
    }
  }
  const float scale = (naturalSum > maxTotalW) ? (maxTotalW / naturalSum) : 1.0f;

  float cursorX = geometry().x;
  for (int i = 0; i <= index; ++i) {
    const float w = util::max(72.0f, measureDefaultText(m_tabs[static_cast<std::size_t>(i)].title).width + kTabPaddingX) * scale;
    if (i == index) {
      return {cursorX, geometry().y, w, kTabBarHeight};
    }
    cursorX += w + kTabSpacing * scale;
  }
  return {};
}

int TabWidget::tabAt(const Vec2& pos) const noexcept {
  for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
    if (util::rectContainsPoint(tabRect(i), pos)) {
      return i;
    }
  }
  return -1;
}

Size TabWidget::sizeHint() const {
  Size maxPage{160.0f, 80.0f};
  float tabBarWidth = 0.0f;
  for (std::size_t i = 0; i < m_tabs.size(); ++i) {
    tabBarWidth += util::max(72.0f, measureDefaultText(m_tabs[i].title).width + kTabPaddingX);
    if (i > 0) {
      tabBarWidth += kTabSpacing;
    }
    if (m_tabs[i].page) {
      maxPage = maxPage.expandedTo(m_tabs[i].page->sizeHint());
    }
  }
  return Size{util::max(maxPage.width + 2 * StyleMetrics{}.framePaddingY, tabBarWidth), maxPage.height + kTabBarHeight + 2 * StyleMetrics{}.framePaddingY}
      .expandedTo(minimumSize())
      .boundedTo(maximumSize());
}

void TabWidget::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }
  const Rect& g = geometry();
  const auto [tabBarRect, paneRect] = util::rectSplitVertical(g, kTabBarHeight, 0.0f);
  const float paneY = tabBarRect.bottom();

  // Keep the pane's left edge straight when it continues the selected tab.
  const float overlap = theme.metrics.borderWidth + renderer.pixelSize();
  const float join = util::min(theme.metrics.cornerRadius + overlap, g.width * .5f);
  if (m_currentIndex == 0 && !m_tabs.empty()) {
    renderer.pushClipRect({g.x - overlap, paneY, join + overlap, paneRect.height + overlap});
    renderer.drawRect({g.x, paneY - join, g.width, paneRect.height + join}, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
    renderer.popClipRect();
    renderer.pushClipRect({g.x + join, paneY, g.width - join + overlap, paneRect.height + overlap});
  }
  renderer.drawRect(paneRect, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  if (m_currentIndex == 0 && !m_tabs.empty()) {
    renderer.popClipRect();
  }

  const auto& palette = theme.palette;
  const float radius = theme.metrics.cornerRadius;
  const float stroke = theme.metrics.borderWidth;
  renderer.pushClipRect(tabBarRect);
  for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
    const Rect r = tabRect(i);
    const bool selected = i == m_currentIndex;
    // Hide the lower arcs below the pane edge. Both states share one silhouette.
    const Rect cap{r.x, r.y, r.width, r.height + join};
    if (selected) {
      const auto crest = util::colorLerp(palette.windowBg, palette.textPrimary, .16f);
      renderer.drawRectFilled(cap, palette.windowBg, radius);
      renderer.drawVerticalGradient(r, crest, palette.windowBg, radius);
    } else {
      renderer.drawRectFilled(cap, palette.surface, radius);
    }
    renderer.drawRectBorder(cap, palette.border, stroke, radius);
    const auto& title = m_tabs[static_cast<std::size_t>(i)].title;
    const auto pos = util::centerTextInRect(r, renderer.measureText(title), 6.f, 2.f);
    renderer.pushClipRect(r);
    renderer.drawText(pos, title, selected ? palette.textPrimary : palette.textSecondary);
    renderer.popClipRect();
  }
  renderer.popClipRect();

  if (m_currentIndex >= 0 && static_cast<std::size_t>(m_currentIndex) < m_tabs.size()) {
    const Rect r = tabRect(m_currentIndex);
    renderer.drawRectFilled({r.x + stroke, paneY, util::max(0.f, r.width - 2 * stroke), overlap}, palette.windowBg);
    if (isFocused()) {
      renderer.drawRectBorder(util::rectInset(r, Margins::uniform(3)), theme.palette.accent, 1, radius);
    }
    const float duration = m_previousWidth == g.width ? renderer.transitionMs() : 0.f;
    m_previousWidth = g.width;
    const auto indicator = m_indicator.sample({r.x - g.x, r.width}, renderer.frameTime(), duration, util::lerpVec2);
    renderer.pushClipRect(tabBarRect);
    renderer.drawRectFilled({g.x + indicator.x + radius, r.y + 1.f, util::max(0.f, indicator.y - 2 * radius), kAccentBarH}, theme.palette.accent, 1.f);
    renderer.popClipRect();

    Widget* active = m_tabs[static_cast<std::size_t>(m_currentIndex)].page;
    if (active) {
      const Rect pageRect = util::rectInset(paneRect, Margins::uniform(theme.metrics.framePaddingY));
      renderer.pushClipRect(pageRect);
      active->setGeometry(pageRect);
      active->render(renderer, theme);
      renderer.popClipRect();
    }
  }
}

} // namespace glacier

#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace glacier {

namespace {

constexpr float gkTabPaddingX = 28.0F;
constexpr float gkTabSpacing = 3.0F;
constexpr float gkArrowWidth = 24.F;
constexpr float gkAddWidth = 30.F;
constexpr float gkCloseSize = 20.F;
constexpr int gkMouseBack = 4;
constexpr int gkMouseForward = 5;
constexpr float gkButtonInset = 4.F;
constexpr float gkButtonPadding = 12.F;
constexpr float gkMinimumButtonWidth = 24.F;
constexpr float gkMaxBarButtonShare = .25F;
constexpr float gkAccentBarHeight = 2.0F;

} // namespace

TabWidget::TabWidget(Widget* parent)
: Widget(parent) {
  SizePolicy policy(SizePolicy::Expanding, SizePolicy::Expanding, SizePolicy::ControlType::TabWidget);
  setSizePolicy(policy);
}

int TabWidget::addTab(Widget* page, std::string title) {
  return page ? append(page, std::move(title)) : -1;
}

int TabWidget::addTab(std::string title) {
  return append(nullptr, std::move(title));
}

int TabWidget::addNamedTab(std::string key, std::string title) {
  if (key.empty() || indexOfKey(key) >= 0) {
    return -1;
  }

  return append(nullptr, std::move(title), std::move(key));
}

std::string_view TabWidget::tabKey(int index) const noexcept {
  return valid(index) ? std::string_view(m_tabs.at(static_cast<std::size_t>(index)).key) : std::string_view{};
}

int TabWidget::indexOfKey(std::string_view key) const noexcept {
  if (!key.empty()) {
    for (int index = 0; index < count(); ++index) {
      if (tabKey(index) == key) {
        return index;
      }
    }
  }

  return -1;
}

int TabWidget::append(Widget* page, std::string title, std::string key) {
  const int index = count();
  m_tabs.push_back({.page = page, .title = std::move(title), .key = std::move(key)});
  if (index == 0) {
    m_currentIndex = 0;
  }

  if (page) {
    page->setVisible(index == m_currentIndex);
  }

  updateTabs();
  return index;
}

Widget* TabWidget::page(int index) const noexcept {
  return valid(index) ? m_tabs[index].page : nullptr;
}

std::string_view TabWidget::tabText(int index) const noexcept {
  return valid(index) ? std::string_view(m_tabs[index].title) : std::string_view{};
}

void TabWidget::removeTab(int index) {
  if (!valid(index)) {
    return;
  }

  const int previous = m_currentIndex;
  if (auto* removed = page(index)) {
    removed->setVisible(false);
  }

  m_tabs.erase(m_tabs.begin() + index);
  if (index < previous || previous >= count()) {
    --m_currentIndex;
  }

  if (auto* current = page(m_currentIndex)) {
    current->setVisible(true);
  }

  updateTabs();
  if (index <= previous) {
    currentChanged.emit(m_currentIndex);
  }
}

void TabWidget::moveTab(int from, int to) {
  if (!valid(from) || !valid(to) || from == to) {
    return;
  }

  const int previous = m_currentIndex;
  auto moved = std::move(m_tabs[from]);
  m_tabs.erase(m_tabs.begin() + from);
  m_tabs.insert(m_tabs.begin() + to, std::move(moved));
  if (previous == from) {
    m_currentIndex = to;
  } else if (from < previous && previous <= to) {
    --m_currentIndex;
  } else if (to <= previous && previous < from) {
    ++m_currentIndex;
  }

  updateTabs();
  const int current = m_currentIndex;
  tabMoved.emit(from, to);
  if (current != previous && current == m_currentIndex) {
    currentChanged.emit(current);
  }
}

void TabWidget::setTabText(int index, std::string title) {
  if (valid(index) && m_tabs[index].title != title) {
    m_tabs[index].title = std::move(title);
    updateTabs();
  }
}

void TabWidget::setCurrentIndex(int index) {
  if (m_tabs.empty()) {
    return;
  }

  const int next = util::clamp(index, 0, count() - 1);
  const int old = m_currentIndex;
  m_currentIndex = next;
  revealCurrent();
  if (old == next) {
    return;
  }

  if (auto* previous = page(old)) {
    previous->setVisible(false);
  }

  if (auto* current = page(next)) {
    current->setVisible(true);
  }

  currentChanged.emit(next);
}

void TabWidget::setMovable(bool movable) {
  if (m_movable == movable) {
    return;
  }

  m_movable = movable;
  updateTabs();
}

void TabWidget::setScrollButtonsVisible(bool visible) {
  if (m_scrollButtons != visible) {
    m_scrollButtons = visible;
    updateTabs();
  }
}

void TabWidget::setAddButtonVisible(bool visible) {
  if (m_addButton != visible) {
    m_addButton = visible;
    updateTabs();
  }
}

void TabWidget::setButton(Button& button, std::string text) {
  if (button.text != text) {
    button.text = std::move(text);
    button.width = button.text.empty() ? 0.F : util::max(gkMinimumButtonWidth, measureDefaultText(button.text).width + gkButtonPadding);
    updateTabs();
  }
}

void TabWidget::setTabButton(int index, Side side, std::string text) {
  if (valid(index)) {
    auto& buttons = m_tabs.at(static_cast<std::size_t>(index)).buttons;
    setButton(side == Side::Leading ? buttons.leading : buttons.trailing, std::move(text));
  }
}

void TabWidget::setBarButton(Side side, std::string text) {
  setButton(side == Side::Leading ? m_barButtons.leading : m_barButtons.trailing, std::move(text));
}

std::string_view TabWidget::tabButtonText(int index, Side side) const noexcept {
  if (!valid(index)) {
    return {};
  }

  const auto& buttons = m_tabs.at(static_cast<std::size_t>(index)).buttons;
  return side == Side::Leading ? buttons.leading.text : buttons.trailing.text;
}

std::string_view TabWidget::barButtonText(Side side) const noexcept {
  return side == Side::Leading ? m_barButtons.leading.text : m_barButtons.trailing.text;
}

Rect TabWidget::tabButtonRect(int index, Side side) const noexcept {
  if (tabButtonText(index, side).empty()) {
    return {};
  }

  const auto& buttons = m_tabs.at(static_cast<std::size_t>(index)).buttons;
  const auto bounds = tabRect(index);
  const bool leading = side == Side::Leading;
  const float width = leading ? buttons.leading.width : buttons.trailing.width;
  const float end = bounds.right() - gkButtonInset - (isTabClosable(index) ? gkCloseSize + gkButtonInset : 0.F);
  const float left = leading ? bounds.x + gkButtonInset : end - width;
  return glacier::visualRect({.x = left, .y = bounds.y + gkButtonInset, .width = width, .height = bounds.height - (2 * gkButtonInset)}, bounds, isRightToLeft());
}

Rect TabWidget::barButtonRect(Side side) const noexcept {
  const auto bounds = geometry();
  const bool leading = side == Side::Leading;
  const float width = util::min(bounds.width * gkMaxBarButtonShare, leading ? m_barButtons.leading.width : m_barButtons.trailing.width);
  if (width <= 0) {
    return {};
  }

  return visualRect({.x = leading ? bounds.x : bounds.right() - width, .y = bounds.y, .width = width, .height = skTabBarHeight});
}

Rect TabWidget::innerBar() const noexcept {
  const auto bounds = geometry();
  const float leading = barButtonRect(Side::Leading).width;
  const float trailing = barButtonRect(Side::Trailing).width;
  return {.x = bounds.x + leading, .y = bounds.y, .width = bounds.width - leading - trailing, .height = skTabBarHeight};
}

void TabWidget::setTabsClosable(bool closable) {
  if (m_closable == closable) {
    return;
  }

  m_closable = closable;
  updateTabs();
}

void TabWidget::setTabClosable(int index, bool closable) {
  if (valid(index) && m_tabs[index].closable != closable) {
    m_tabs[index].closable = closable;
    updateTabs();
  }
}

bool TabWidget::isTabClosable(int index) const noexcept {
  return valid(index) && m_tabs[index].closable.value_or(m_closable);
}

void TabWidget::setGeometry(const Rect& rect) {
  const auto width = geometry().width;
  Widget::setGeometry(rect);
  if (width != geometry().width) {
    revealCurrent();
  }
}

void TabWidget::updateTabs() {
  m_pressedClose = m_drag = m_target = -1;
  m_pressedSide.reset();
  m_pressedAdd = false;
  m_totalWidth = 0;
  m_overflow = m_movable || m_scrollButtons;
  for (int i = 0; i < count(); ++i) {
    auto& tab = m_tabs[i];
    const bool close = isTabClosable(i);
    m_overflow |= close || tab.buttons.width() > 0;
    if (i) {
      m_totalWidth += gkTabSpacing;
    }

    tab.offset = m_totalWidth;
    tab.width = util::max(72.F, measureDefaultText(tab.title).width + gkTabPaddingX + (close ? gkCloseSize : 0.F)) + tab.buttons.width();
    m_totalWidth += tab.width;
  }

  revealCurrent();
  updateGeometry();
}

Rect TabWidget::addButtonRect() const noexcept {
  if (!m_addButton) {
    return {};
  }

  const auto inner = innerBar();
  const float width = util::min(gkAddWidth, inner.width * .4F);
  return visualRect({.x = inner.right() - width, .y = inner.y, .width = width, .height = skTabBarHeight});
}

Rect TabWidget::scrollButtonRect(bool right) const noexcept {
  if (!m_scrollButtons) {
    return {};
  }

  const auto inner = innerBar();
  const float available = inner.width - addButtonRect().width;
  const float width = util::min(gkArrowWidth, available * .25F);
  const bool forward = right != isRightToLeft();
  return visualRect({.x = inner.x + available - (forward ? width : 2 * width), .y = inner.y, .width = width, .height = skTabBarHeight});
}

Rect TabWidget::strip() const noexcept {
  const auto inner = innerBar();
  const float controls = addButtonRect().width + 2 * scrollButtonRect(false).width;
  return visualRect({.x = inner.x, .y = inner.y, .width = util::max(0.F, inner.width - controls), .height = skTabBarHeight});
}

void TabWidget::revealCurrent() {
  const auto width = strip().width;
  if (!valid(m_currentIndex) || !m_overflow || m_totalWidth <= width) {
    m_scroll = 0;
    return;
  }

  const auto& tab = m_tabs[m_currentIndex];
  m_scroll = util::clamp(m_scroll, tab.offset + util::min(tab.width, width) - width, tab.offset);
  m_scroll = util::clamp(m_scroll, 0.f, m_totalWidth - width);
}

Rect TabWidget::tabRect(int index) const noexcept {
  if (!valid(index)) {
    return {};
  }

  const auto inner = innerBar();
  const float scale = m_overflow ? 1.f : util::min(1.f, util::max(1.f, strip().width) / m_totalWidth);
  const auto& tab = m_tabs[index];
  return visualRect({.x = inner.x + (tab.offset * scale) - m_scroll, .y = inner.y, .width = tab.width * scale, .height = skTabBarHeight});
}

Rect TabWidget::tabCloseRect(int index) const noexcept {
  if (!isTabClosable(index)) {
    return {};
  }

  const auto r = tabRect(index);
  return glacier::visualRect({.x = r.right() - gkCloseSize - 5, .y = r.y + ((r.height - gkCloseSize) * .5F), .width = gkCloseSize, .height = gkCloseSize}, r, isRightToLeft());
}

int TabWidget::tabAt(const Vec2& pos) const noexcept {
  if (strip().contains(pos)) {
    for (int i = 0; i < count(); ++i) {
      if (tabRect(i).contains(pos)) {
        return i;
      }
    }
  }

  return -1;
}

bool TabWidget::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  const auto kind = event.type;
  if (kind == FocusLost || kind == MouseLeave || kind == KeyEscape || !isVisible() || !isEnabled()) {
    const bool active = m_pressedSide || m_pressedAdd || m_pressedClose >= 0 || m_drag >= 0;
    m_pressedSide.reset();
    m_pressedAdd = false;
    m_pressedClose = m_drag = m_target = -1;
    m_pointer = {-1, -1};
    if (kind == FocusLost) {
      setFocused(false);
    }

    return active && kind == KeyEscape;
  }

  const auto g = geometry();
  const auto bounds = strip();
  const bool overflow = m_overflow && m_totalWidth > bounds.width;
  const Rect bar{g.x, g.y, g.width, skTabBarHeight};
  const auto scroll = [&](float amount) {
    m_scroll = util::clamp(m_scroll + amount, 0.f, m_totalWidth - bounds.width);
  };

  if (kind == MouseWheel && overflow && bar.contains(m_pointer)) {
    scroll(-event.y * 72.f);
    return true;
  }

  const Vec2 pos{event.x, event.y};
  if (kind == MouseDown || kind == MouseUp || kind == MouseMove) {
    m_pointer = pos;
  }

  if (kind == MouseDown) {
    if (m_mouseNavigation && bar.contains(pos) && !m_tabs.empty() && (event.button == gkMouseBack || event.button == gkMouseForward)) {
      setCurrentIndex(m_currentIndex + (event.button == gkMouseBack ? -1 : 1));
      return true;
    }

    if (event.button != 1) {
      return false;
    }

    m_pressedClose = m_drag = m_target = -1;
    m_pressedSide.reset();
    m_pressedAdd = false;
    m_pressX = pos.x;
    setFocused(bar.contains(pos));
    if (!isFocused()) {
      return false;
    }

    for (const auto side : {Side::Leading, Side::Trailing}) {
      if (!barButtonText(side).empty() && barButtonRect(side).contains(pos)) {
        m_pressedSide = side;
        m_pressedTab = -1;
        return true;
      }
    }

    if (m_addButton && addButtonRect().contains(pos)) {
      m_pressedAdd = true;
      return true;
    }

    if (m_scrollButtons && !bounds.contains(pos)) {
      if (overflow) {
        const bool forward = scrollButtonRect(!isRightToLeft()).contains(pos);
        scroll(forward ? 72.F : -72.F);
      }

      return true;
    }

    const int index = tabAt(pos);
    if (!valid(index)) {
      return false;
    }

    for (const auto side : {Side::Leading, Side::Trailing}) {
      if (!tabButtonText(index, side).empty() && tabButtonRect(index, side).contains(pos)) {
        m_pressedSide = side;
        m_pressedTab = index;
        return true;
      }
    }

    if (isTabClosable(index) && tabCloseRect(index).contains(pos)) {
      m_pressedClose = index;
    } else {
      m_drag = m_movable ? index : -1;
      setCurrentIndex(index);
    }

    return true;
  }

  const bool dragged = std::abs(pos.x - m_pressX) >= 4.f;
  if (kind == MouseMove) {
    if (event.leftButtonHeld == false) {
      m_pressedClose = m_drag = m_target = -1;
      m_pressedSide.reset();
      m_pressedAdd = false;
    }

    if (m_drag >= 0) {
      if (!dragged) {
        m_target = -1;
        return true;
      }

      if (overflow && bar.contains(pos) && (pos.x < bounds.x + 10 || pos.x >= bounds.right() - 10)) {
        const bool left = pos.x < bounds.x + 10;
        scroll(left == isRightToLeft() ? 12.F : -12.F);
      }

      m_target = tabAt(pos);
      return true;
    }

    return m_pressedSide || m_pressedAdd || m_pressedClose >= 0;
  }

  if (kind == MouseUp && event.button == 1) {
    if (m_pressedSide) {
      const auto side = *m_pressedSide;
      m_pressedSide.reset();
      if (m_pressedTab < 0) {
        if (barButtonRect(side).contains(pos)) {
          barButtonClicked.emit(side);
        }
      } else if (tabAt(pos) == m_pressedTab && tabButtonRect(m_pressedTab, side).contains(pos)) {
        tabButtonClicked.emit(m_pressedTab, side);
      }

      return true;
    }

    if (m_pressedAdd) {
      m_pressedAdd = false;
      if (addButtonRect().contains(pos)) {
        tabAddRequested.emit();
      }

      return true;
    }

    const int index = tabAt(pos);
    const int close = m_pressedClose;
    const int drag = m_drag;
    m_pressedClose = m_drag = m_target = -1;
    if (close >= 0 && close == index && isTabClosable(close) && tabCloseRect(close).contains(pos)) {
      tabCloseRequested.emit(close);
    } else if (dragged && drag >= 0 && index >= 0) {
      moveTab(drag, index);
    }

    return close >= 0 || drag >= 0;
  }

  if (!isFocused() || m_tabs.empty()) {
    return false;
  }

  if (kind == KeyDelete && event.control && isTabClosable(m_currentIndex)) {
    tabCloseRequested.emit(m_currentIndex);
    return true;
  }

  if (kind != KeyLeft && kind != KeyRight && kind != KeyHome && kind != KeyEnd) {
    return false;
  }

  const int step = (kind == KeyLeft) == isRightToLeft() ? 1 : -1;
  int next = m_currentIndex + step;
  if (kind == KeyHome) {
    next = 0;
  } else if (kind == KeyEnd) {
    next = count() - 1;
  }

  if (event.control && m_movable) {
    moveTab(m_currentIndex, next);
  } else {
    setCurrentIndex(next);
  }

  return true;
}

Size TabWidget::sizeHint() const {
  Size maxPage{160.f, 80.f};
  for (const auto& tab : m_tabs) {
    if (tab.page) {
      maxPage = maxPage.expandedTo(tab.page->sizeHint());
    }
  }

  const float buttons = m_barButtons.width() + (m_addButton ? gkAddWidth : 0.F) + (m_scrollButtons ? 2 * gkArrowWidth : 0.F);
  return Size{util::max(maxPage.width + 2 * StyleMetrics{}.framePaddingY, m_totalWidth + buttons), maxPage.height + skTabBarHeight + 2 * StyleMetrics{}.framePaddingY}
      .expandedTo(minimumSize())
      .boundedTo(maximumSize());
}

void TabWidget::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  const Rect& g = geometry();
  const auto [tabBarRect, paneRect] = util::rectSplitVertical(g, skTabBarHeight, 0.0f);
  const float paneY = tabBarRect.bottom();

  // Keep the pane's leading edge straight when it continues the selected tab.
  const float overlap = theme.metrics.borderWidth + renderer.pixelSize();
  const float join = util::min(theme.metrics.cornerRadius + overlap, g.width * .5f);
  if (m_currentIndex == 0 && !m_tabs.empty() && m_barButtons.leading.text.empty()) {
    renderer.pushClipRect(visualRect({.x = g.x - overlap, .y = paneY, .width = join + overlap, .height = paneRect.height + overlap}));
    renderer.drawRect({g.x, paneY - join, g.width, paneRect.height + join}, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
    renderer.popClipRect();
    renderer.pushClipRect(visualRect({.x = g.x + join, .y = paneY, .width = g.width - join + overlap, .height = paneRect.height + overlap}));
  }

  renderer.drawRect(paneRect, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  if (m_currentIndex == 0 && !m_tabs.empty() && m_barButtons.leading.text.empty()) {
    renderer.popClipRect();
  }

  const auto& palette = theme.palette;
  const auto bar = strip();
  const bool rtl = isRightToLeft();
  const float radius = theme.metrics.cornerRadius;
  const float stroke = theme.metrics.borderWidth;
  const auto drawButton = [&](int index, Side side, Rect rect, std::string_view text) {
    if (rect.width <= 0) {
      return;
    }

    const bool hovered = isEnabled() && rect.contains(m_pointer) && (index < 0 || bar.contains(m_pointer));
    const bool pressed = m_pressedTab == index && m_pressedSide == side;
    const auto highlight = pressed ? palette.surfaceActive : palette.surfaceHover;
    const auto fill = hovered ? highlight : palette.surface;
    renderer.pushClipRect(rect);
    renderer.drawRect(rect, fill, palette.border, radius, stroke);
    renderer.drawCenteredText(rect, text, isEnabled() ? palette.textPrimary : palette.textDisabled);
    renderer.popClipRect();
  };

  for (const auto side : {Side::Leading, Side::Trailing}) {
    drawButton(-1, side, barButtonRect(side), barButtonText(side));
  }

  renderer.pushClipRect(bar);
  for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
    const Rect r = tabRect(i);
    if (r.right() <= bar.x || r.x >= bar.right()) {
      continue;
    }

    const bool selected = i == m_currentIndex;
    // Hide the lower arcs below the pane edge. Both states share one silhouette.
    const Rect cap{r.x, r.y, r.width, r.height + join};
    if (selected) {
      renderer.drawRectFilled(cap, palette.windowBg, radius);
      const auto crest = util::colorLerp(palette.windowBg, palette.textPrimary, .16f * util::clamp(theme.metrics.headerGradientStrength, 0.f, 1.f));
      renderer.drawVerticalGradient(r, crest, palette.windowBg, radius);
    } else {
      renderer.drawRectFilled(cap, palette.surface, radius);
    }

    renderer.drawRectBorder(cap, palette.border, stroke, radius);
    const auto& title = m_tabs[static_cast<std::size_t>(i)].title;
    Rect caption = r;
    if (isTabClosable(i)) {
      const auto close = tabCloseRect(i);
      caption.x = rtl ? close.right() : r.x;
      caption.width = (rtl ? r.right() : close.x) - caption.x;
      const bool hover = close.contains(m_pointer) && bar.contains(m_pointer);
      if (hover) {
        renderer.drawRectFilled(close, m_pressedClose == i ? palette.surfaceActive : palette.surfaceHover, 4);
      }

      const auto cross = close.inset(Margins::uniform(6));
      const auto color = hover ? palette.textPrimary : palette.textSecondary;
      renderer.drawLine(cross.pos(), {cross.right(), cross.bottom()}, color);
      renderer.drawLine({cross.right(), cross.y}, {cross.x, cross.bottom()}, color);
    }

    for (const auto side : {Side::Leading, Side::Trailing}) {
      const auto button = tabButtonRect(i, side);
      if (button.width <= 0) {
        continue;
      }

      drawButton(i, side, button, tabButtonText(i, side));
      if ((side == Side::Leading) != rtl) {
        caption.width = caption.right() - button.right();
        caption.x = button.right();
      } else {
        caption.width = button.x - caption.x;
      }
    }

    renderer.pushClipRect(caption);
    const auto size = renderer.measureText(title);
    const auto origin = util::centerTextInRect(caption, size, 6.F, 2.F);
    const auto text = glacier::visualRect({.x = origin.x, .y = origin.y, .width = size.width, .height = size.height}, caption, rtl);
    renderer.drawText(text.pos(), title, selected ? palette.textPrimary : palette.textSecondary);
    renderer.popClipRect();
  }

  if (m_target >= 0 && m_target != m_drag) {
    const auto target = tabRect(m_target);
    const bool right = (m_target > m_drag) != rtl;
    renderer.drawRectFilled({.x = right ? target.right() - 3 : target.x, .y = target.y + 2, .width = 3, .height = target.height - 4}, palette.accent, 1);
  }

  renderer.popClipRect();
  if (m_addButton) {
    const Rect button = addButtonRect();
    const bool hover = button.contains(m_pointer);
    renderer.drawRectFilled(button, hover ? (m_pressedAdd ? palette.surfaceActive : palette.surfaceHover) : palette.surface, radius);
    const auto color = isEnabled() ? palette.textPrimary : palette.textDisabled;
    const Vec2 center{button.x + button.width * .5f, button.y + button.height * .5f};
    const float length = util::min(6.f, button.width * .3f);
    renderer.drawLine(center - Vec2{length, 0}, center + Vec2{length, 0}, color, 2);
    renderer.drawLine(center - Vec2{0, length}, center + Vec2{0, length}, color, 2);
  }

  if (m_scrollButtons) {
    for (int direction : {-1, 1}) {
      const Rect button = scrollButtonRect(direction > 0);
      const bool forward = (direction > 0) != rtl;
      const bool enabled = forward ? m_scroll < m_totalWidth - bar.width : m_scroll > 0;
      renderer.drawRectFilled(button, enabled && button.contains(m_pointer) ? palette.surfaceHover : palette.surface, radius);
      const Vec2 middle{button.x + button.width * .5f, button.y + button.height * .5f};
      for (float dy : {-5.f, 5.f}) {
        renderer.drawLine(middle + Vec2{direction * 2.f, 0}, middle + Vec2{-direction * 2.f, dy}, enabled ? palette.textPrimary : palette.textDisabled);
      }
    }
  }

  if (m_currentIndex >= 0 && static_cast<std::size_t>(m_currentIndex) < m_tabs.size()) {
    const Rect r = tabRect(m_currentIndex);
    renderer.pushClipRect({bar.x, bar.y, bar.width, bar.height + overlap});
    renderer.drawRectFilled({r.x + stroke, paneY, util::max(0.f, r.width - 2 * stroke), overlap}, palette.windowBg);
    if (isFocused()) {
      renderer.drawRectBorder(util::rectInset(r, Margins::uniform(3)), theme.palette.accent, 1, radius);
    }

    renderer.popClipRect();
    const float duration = m_previousWidth == g.width ? renderer.transitionMs() : 0.f;
    m_previousWidth = g.width;
    // Keep the animation in layout coordinates across direction changes.
    const auto indicator = m_indicator.sample({.x = visualRect(r).x - g.x, .y = r.width}, renderer.frameTime(), duration, util::lerpVec2);
    renderer.pushClipRect(bar);
    renderer.drawRectFilled(visualRect({.x = g.x + indicator.x + radius, .y = r.y + 1.F, .width = util::max(0.F, indicator.y - (2 * radius)), .height = gkAccentBarHeight}), theme.palette.accent, 1.F);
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

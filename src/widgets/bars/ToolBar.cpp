#include "glacier/widgets/bars/ToolBar.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/bars/ToolBarManager.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/GripStyle.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace glacier {

namespace {
constexpr std::array gkEdges{ToolBar::Area::Top, ToolBar::Area::Bottom, ToolBar::Area::Left, ToolBar::Area::Right};
}

void ToolBar::setAllowedAreas(std::initializer_list<Area> areas) {
  unsigned mask = 0;
  for (auto area : areas) {
    mask |= static_cast<unsigned>(area);
  }

  m_allowed = static_cast<Area>(mask & 15u);
  if (!dock::areaAllowed(m_allowed, m_area)) {
    for (const auto edge : gkEdges) {
      if (dock::areaAllowed(m_allowed, edge)) {
        setDockArea(edge);
        break;
      }
    }
  }
}

bool ToolBar::setDockArea(Area area) {
  if (!dock::areaAllowed(m_allowed, area) || std::ranges::find(gkEdges, area) == gkEdges.end()) {
    return false;
  }

  if (m_manager && area == m_target) {
    m_manager->commit(*this);
  }

  m_area = area;
  if (m_workspace.width > 0) {
    m_docked = strip(area);
  }

  redock();
  Widget::setGeometry(m_docked);
  if (m_manager) {
    (void)m_manager->layoutIn(m_workspace);
  }

  return true;
}

bool ToolBar::vertical() const {
  const auto side = m_paintPreview ? m_target : isFloating() ? Area::None : m_area;
  return side == Area::Left || side == Area::Right;
}

Rect ToolBar::strip(Area area) const {
  const auto& w = m_workspace;
  if (w.width <= 0) {
    return area == m_area ? m_docked : Rect{};
  }

  const float height = util::min(m_buttonSize + 6.f, w.height);
  if (area == Area::Top || area == Area::Bottom) {
    return {w.x, area == Area::Top ? w.y : w.bottom() - height, w.width, height};
  }

  float width = m_buttonSize + 6.f;
  for (auto* item : m_items) {
    if (item && item->icon().isNull()) {
      width = util::max(width, measureDefaultText(parseAccelerator(item->text()).displayText).width + 22.f);
    }
  }

  width = util::min(width, w.width);
  return {area == Area::Left ? w.x : w.right() - width, w.y, width, w.height};
}

Rect ToolBar::layoutIn(Rect workspace) {
  m_workspace = workspace;
  auto bar = strip(m_area);
  setGeometry(bar);
  if (isFloating() || !isVisible()) {
    return workspace;
  }

  if (vertical()) {
    workspace.width -= bar.width;
    if (m_area == Area::Left) {
      workspace.x += bar.width;
    }
  } else {
    workspace.height -= bar.height;
    if (m_area == Area::Top) {
      workspace.y += bar.height;
    }
  }

  return workspace;
}

void ToolBar::setButtonSize(float size) noexcept {
  const float next = util::clamp(size, 20.f, 64.f);
  if (m_buttonSize == next) {
    return;
  }

  m_buttonSize = next;
  if (m_window) {
    const auto& metrics = m_window->displayMetrics();
    const float scale = metrics.effectiveRenderScale().x / metrics.framebufferScale().x;
    m_window->resize(unsigned(std::ceil((sizeHint().width + 24.f) * scale)), unsigned(std::ceil(sizeHint().height * scale)));
  }
}

float ToolBar::buttonWidth(const Action& action) const {
  const auto text = parseAccelerator(action.text()).displayText;
  if (!action.icon().isNull() && (m_iconOnly || text.empty())) {
    return m_buttonSize;
  }

  return PushButton::contentSize(text, action.icon(), iconSize()).width + 16.f;
}

Size ToolBar::sizeHint() const {
#if GLACIER_DEV_LAYOUTS
  if (!m_bounds.empty()) {
    Size extent{80, m_buttonSize + 6};
    for (const auto& rect : m_bounds) {
      extent = extent.expandedTo({rect.right() + 8, rect.bottom() + 3});
    }

    return extent;
  }
#endif
  float width = m_movable ? 20.f : 10.f;
  for (auto* action : m_items) {
    width += action ? buttonWidth(*action) + 6.f : 12.f;
  }

  return {util::max(80.f, width), m_buttonSize + 6.f};
}

void ToolBar::setGeometry(const Rect& rect) {
  m_docked = rect;
  if (!isFloating()) {
    Widget::setGeometry(rect);
  }
}

void ToolBar::updateFloatingGeometry() {
  const auto& metrics = m_window->displayMetrics();
  Widget::setGeometry({0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()});
  m_window->setMoveRegion({0, 0, 16.f, geometry().height});
}

bool ToolBar::floatAt(render::Renderer& renderer, Vec2 position) {
  if (!renderer.isValid() || !m_movable || isFloating()) {
    return false;
  }

  auto size = sizeHint();
  auto& main = renderer.window();
  const auto& metrics = main.displayMetrics();
  const float scale = metrics.effectiveRenderScale().x / metrics.framebufferScale().x;
  render::RenderWindowDesc desc;
  desc.title = objectName();
  desc.bordered = false;
  desc.width = static_cast<unsigned>(std::ceil((size.width + 24.f) * scale));
  desc.height = static_cast<unsigned>(std::ceil(size.height * scale));
  desc.hasPosition = true;
  desc.x = static_cast<int>(position.x);
  desc.y = static_cast<int>(position.y);
  desc.userScale = main.userScale();
  auto window = renderer.device().createWindow(desc);
  if (!window || !window->isOpen()) {
    return false;
  }

  m_window = std::move(window);
  m_dragging = false;
  clearHover();
  updateFloatingGeometry();
  floatingChanged.emit(true);
  return true;
}

void ToolBar::redock() {
  cancelDrag();
  if (!m_window) {
    return;
  }

  m_window->close();
  m_window.reset();
  clearHover();
  Widget::setGeometry(m_docked);
  floatingChanged.emit(false);
}

void ToolBar::cancelDrag() {
  m_dragging = false;
  m_preview = {};
  m_target = Area::None;
}

void ToolBar::previewAt(Vec2 pos) {
  if (m_preview.width == 0 && util::lengthSqr(pos - m_press) < 25.f) {
    return;
  }

  m_target = Area::None;
  if (m_manager && m_manager->preview(*this, pos)) {
    return;
  }

  if (!m_manager) {
    for (const auto edge : gkEdges) {
      if (!dock::areaAllowed(m_allowed, edge)) {
        continue;
      }

      const auto bar = strip(edge);
      if (bar.width <= 0 || bar.height <= 0 || !bar.contains(pos)) {
        continue;
      }

      if (edge == Area::Left && pos.x > bar.x + 32 && (isFloating() || m_area != edge)) {
        continue;
      }

      if (edge == Area::Right && pos.x < bar.right() - 32 && (isFloating() || m_area != edge)) {
        continue;
      }

      m_target = edge;
      m_preview = bar;
      return;
    }
  }

  auto size = sizeHint();
  m_preview = {pos.x - m_offset.x, pos.y - m_offset.y, size.width, size.height};
}

void ToolBar::releaseDrag(render::Renderer& renderer) {
  if (m_target != Area::None) {
    setDockArea(m_target);
  } else if (m_preview.width > 0) {
    const Vec2 pos = m_origin + Vec2{m_preview.x / m_units.x, m_preview.y / m_units.y};
    if (m_window) {
      m_window->setPosition(static_cast<int>(pos.x), static_cast<int>(pos.y));
    } else {
      floatAt(renderer, pos);
    }
  }

  cancelDrag();
}

bool ToolBar::handleEvent(render::Renderer& renderer, const render::InputEvent& e) {
  using enum render::InputEventType;
  if (!m_movable || !isVisible() || !isEnabled()) {
    return false;
  }

  const Vec2 pos{e.x, e.y};
  if (!m_window && e.type == MouseDown && e.button == 1 && geometry().contains(pos) && (vertical() ? pos.y < geometry().y + 16 : pos.x < geometry().x + 16)) {
    m_press = pos;
    m_offset = pos - Vec2{geometry().x, geometry().y};
    if (vertical()) {
      m_offset = {m_offset.y, 16.f};
    }

    m_dragging = true;
    if (e.clicks >= 2) {
      m_preview = {pos.x, pos.y + 24, sizeHint().width, sizeHint().height};
      releaseDrag(renderer);
    }

    return true;
  }

  // The main window can receive a hover before the floating window
  // drains its release event. Only the drag owner can cancel on hover.
  if (m_window && e.type == MouseMove && e.leftButtonHeld == false) {
    return false;
  }

  if (!m_dragging) {
    return false;
  }

  if (e.type == KeyEscape || (e.type == MouseMove && e.leftButtonHeld == false)) {
    cancelDrag();
    return true;
  }

  if (e.type == MouseMove) {
    previewAt(pos);
    return true;
  }

  if (e.type == MouseUp && e.button == 1) {
    if (!m_window && !m_preview.width) {
      previewAt(pos);
    }

    releaseDrag(renderer);
    return true;
  }

  return false;
}

void ToolBar::pollFloatingEvents() {
  using enum render::InputEventType;
  render::InputEvent e;
  while (m_window && m_window->pollEvent(e)) {
    if (e.type == Quit || (e.type == MouseDown && e.button == 1 && ((e.x < 16 && e.clicks >= 2) || e.x >= geometry().right() - 24.f))) {
      redock();
      return;
    }

    if (e.type == Resize || e.type == DpiChanged) {
      updateFloatingGeometry();
    }

    const auto& dm = m_window->displayMetrics();
    const auto scale = dm.effectiveRenderScale();
    Vec2 pos{e.x, e.y};
    const auto point = util::mul(m_window->position() - m_origin + dm.pixelToLogical(Vec2{pos.x * scale.x, pos.y * scale.y}), m_units);
    if (e.type == MouseDown && e.button == 1 && pos.x < 16) {
      m_press = point;
      m_offset = pos;
      m_dragging = true;
      continue;
    }

    if (m_dragging) {
      if (e.type == KeyEscape || (e.type == MouseMove && e.leftButtonHeld == false)) {
        cancelDrag();
        continue;
      }

      if (e.type == MouseMove) {
        if (dm.platform != render::PlatformKind::Wayland) {
          previewAt(point);
        }
      }

      if (e.type == MouseUp && e.button == 1) {
        if (m_target != Area::None) {
          setDockArea(m_target);
          return;
        }

        if (m_preview.width > 0) {
          m_window->setPosition(static_cast<int>(m_origin.x + m_preview.x / m_units.x), static_cast<int>(m_origin.y + m_preview.y / m_units.y));
        }

        cancelDrag();
      }

      continue;
    }

    if (e.type == MouseMove) {
      handleMouseMove(pos);
    }

    if (e.type == MouseDown && e.button == 1) {
      handleClick(pos);
    }
  }

  if (m_window && !m_window->isOpen()) {
    redock();
  }
}

void ToolBar::renderPreview(render::Renderer& renderer, const Theme& theme) {
  if (!m_dragging || m_preview.width <= 0) {
    return;
  }

  const auto old = geometry();
  Widget::setGeometry(m_preview);
  renderer.beginLayer();
  m_paintPreview = true;
  paint(renderer, theme);
  m_paintPreview = false;
  renderer.endLayer(.6f);
  Widget::setGeometry(old);
  renderer.drawRectBorder(m_preview, theme.palette.accent, 2.f, 3.f);
}

void ToolBar::render(render::Renderer& renderer, const Theme& theme) {
  auto& main = renderer.window();
  m_origin = main.position();
  const auto& dm = main.displayMetrics();
  const auto scale = dm.effectiveRenderScale();
  const auto fb = dm.framebufferScale();
  m_units = {fb.x / scale.x, fb.y / scale.y};
  if (!isFloating()) {
    Widget::render(renderer, theme);
  }
}

void ToolBar::renderFloating(render::Renderer& renderer, const Theme& theme, bool present) {
  if (!m_window || !m_window->isOpen()) {
    return;
  }

  updateFloatingGeometry();
  renderer.beginFrame(*m_window, theme);
  Widget::render(renderer, theme);
  renderer.endFrame(*m_window, present);
}

#if GLACIER_DEV_LAYOUTS
Rect ToolBar::localBounds(const Action& action) const {
  float cursor = m_movable ? 18.f : 8.f;
  for (auto* item : m_items) {
    auto r = nextItem(cursor, item);
    if (item == &action) {
      return {r.x - geometry().x, r.y - geometry().y, r.width, r.height};
    }
  }

  return {};
}
#endif

Rect ToolBar::nextItem(float& cursor, const Action* action) const {
  const auto& g = geometry();
  if (!action) {
    const float at = cursor + 4;
    cursor += 12;
    return vertical() ? Rect{g.x + 5, g.y + at, g.width - 10, 1} : Rect{g.x + at, g.y + 5, 1, g.height - 10};
  }

  if (vertical()) {
    const Rect r{g.x + 3, g.y + cursor, g.width - 6, m_buttonSize};
    cursor += m_buttonSize + 6.f;
    return r;
  }

  const float width = buttonWidth(*action);
  const Rect r{g.x + cursor, g.y + 3, width, g.height - 6};
  cursor += width + 6;
#if GLACIER_DEV_LAYOUTS
  if (!m_bounds.empty()) {
    const auto index = size_t(std::ranges::find(m_items, action) - m_items.begin());
    if (index < m_bounds.size()) {
      auto custom = m_bounds[index];
      custom.x += g.x;
      custom.y += g.y;
      return custom;
    }
  }
#endif
  return r;
}

int ToolBar::itemAt(Vec2 pos) const {
  if (!isVisible() || !isEnabled() || !geometry().contains(pos)) {
    return -1;
  }

  float cursor = m_movable ? 18.f : 8.f;
  for (size_t i = 0; i < m_items.size(); ++i) {
    if (nextItem(cursor, m_items[i]).contains(pos) && m_items[i]) {
      return static_cast<int>(i);
    }
  }

  return -1;
}

bool ToolBar::handleMouseMove(const Vec2& pos) {
  m_hoveredIndex = itemAt(pos);
  setHovered(isEnabled() && isVisible() && geometry().contains(pos));
  m_gripHovered = isHovered() && (vertical() ? pos.y < geometry().y + 16 : pos.x < geometry().x + 16);
  return isHovered();
}

bool ToolBar::handleClick(const Vec2& pos) {
  int index = itemAt(pos);
  if (index < 0) {
    return false;
  }

  m_items[index]->trigger();
  return true;
}

void ToolBar::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  renderer.drawRect(g, theme.palette.surface, theme.palette.border, m_manager ? theme.metrics.cornerRadius : 0.f, theme.metrics.borderWidth);
  renderer.pushClipRect(g);
  if (isFloating() && !m_paintPreview) {
    const Rect icon{g.right() - 18.f, g.y + (g.height - 10.f) * .5f, 11.f, 10.f};
    renderer.drawRectBorder(icon, theme.palette.textPrimary, 1.f);
    renderer.drawRectFilled({icon.x, icon.y, 4.f, icon.height}, theme.palette.accent);
  }

  if (m_movable) {
    const auto grip = detail::GripStyle::sample(renderer, theme, m_gripFade, m_gripHovered, m_dragging, theme.palette.border);
    const auto strip = vertical() ? Rect{g.x + 4, g.y + 3, g.width - 8, 11} : Rect{g.x + 3, g.y + 4, 11, g.height - 8};
    renderer.drawRectBorderGradient(strip, util::colorLerp(grip.face, grip.mark, .26f), theme.palette.base, 1, 3);
    renderer.drawRectFilled(strip.inset(Margins::uniform(1)), util::colorLerp(theme.palette.surface, grip.face, .26f + .65f * grip.hover), 2);
    for (float y = -6; y <= 6; y += 4) {
      for (float x : {5.f, 9.f}) {
        renderer.drawRectFilled(vertical() ? Rect{g.x + g.width * .5f + y - 1, g.y + x, 2, 2} : Rect{g.x + x, g.y + g.height * .5f + y - 1, 2, 2}, grip.mark, 1);
      }
    }
  }

  float cursor = m_movable ? 18.f : 8.f;
  for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
    const Action* act = m_items[i];
    const auto btnRect = nextItem(cursor, act);
    if (!act) {
      renderer.drawRectFilled(btnRect, theme.palette.border);
      continue;
    }

    const bool hovered = (i == m_hoveredIndex && act->isEnabled());
    const Color fill = act->isChecked() ? theme.palette.surfaceActive : hovered ? theme.palette.surfaceHover : theme.palette.surface;
    const Color border = hovered ? theme.palette.accent : theme.palette.border;
    renderer.drawRect(btnRect, fill, border, theme.metrics.cornerRadius * .9f, 1.0f);
    const auto accel = parseAccelerator(act->text());
    const Color fg = act->isEnabled() ? theme.palette.textPrimary : theme.palette.textDisabled;
    PushButton::drawContent(renderer, btnRect, (vertical() || m_iconOnly) && !act->icon().isNull() ? std::string_view{} : accel.displayText, act->icon(), iconSize(), fg, act->isEnabled());
  }

  renderer.popClipRect();
}

} // namespace glacier

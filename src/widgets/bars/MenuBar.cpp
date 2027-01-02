#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/util/Utilities.hpp"

#include <cctype>
#include <utility>

namespace glacier {

namespace {

constexpr float gkItemHeight = 26.0F;
constexpr float gkMenuPadX = 12.0F;

float leadingWidth(const Menu& menu) {
  bool checks = false;
  bool icons = false;
  for (const auto* action : menu.actions()) {
    checks |= action->isCheckable();
    icons |= !action->icon().isNull();
  }

  return (checks ? 20.f : 0.f) + (icons ? 22.f : 0.f);
}

void drawIcon(render::Renderer& renderer, const Image& icon, Vec2 center, bool enabled) {
  const auto size = icon.fittedSize({16, 16});
  renderer.drawImage({center.x - size.width * .5f, center.y - size.height * .5f, size.width, size.height}, icon, enabled ? 1.f : .4f);
}

Rect underlineBounds(std::string_view text, int index, Vec2 origin) {
  const auto run = FontManager::current().shape(text);
  for (const auto& glyph : run.glyphs) {
    if (glyph.cluster == static_cast<unsigned>(index)) {
      return {origin.x, origin.y + run.ascent + 1.f, glyph.xAdvance, 1.5f};
    }

    origin.x += glyph.xAdvance;
  }

  return {};
}
} // namespace

ParsedAccelerator parseAccelerator(std::string_view raw) {
  ParsedAccelerator out{};
  out.displayText.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '&' && i + 1 < raw.size()) {
      if (raw[i + 1] == '&') {
        out.displayText.push_back('&');
        ++i;
      } else {
        if (out.key == '\0') {
          out.underlineIndex = static_cast<int>(out.displayText.size());
          out.key = static_cast<char>(std::tolower(static_cast<unsigned char>(raw[i + 1])));
        }

        out.displayText.push_back(raw[i + 1]);
        ++i;
      }
    } else {
      out.displayText.push_back(raw[i]);
    }
  }

  return out;
}

Menu::Menu(std::string title, Object* parent)
: Object(parent, title)
, m_title(std::move(title))
, m_accel(parseAccelerator(m_title)) {}

std::vector<Menu*> MenuBar::menus() const {
  std::vector<Menu*> list;
  for (const auto& child : children()) {
    if (auto* menu = dynamic_cast<Menu*>(child.get())) {
      list.push_back(menu);
    }
  }

  return list;
}

Rect MenuBar::menuHeaderRect(int index) const noexcept {
  const auto list = menus();
  if (index < 0 || static_cast<std::size_t>(index) >= list.size()) {
    return {};
  }

  float cursorX = geometry().x + 6.0f;
  for (int i = 0; i <= index; ++i) {
    const float w = measureDefaultText(list[static_cast<std::size_t>(i)]->displayTitle()).width + 20.0f;
    if (i == index) {
      return {cursorX, geometry().y + 1.0f, w, util::max(0.0f, geometry().height - 2.0f)};
    }

    cursorX += w + 2.0f;
  }

  return {};
}

Rect MenuBar::dropdownRect(int menuIndex) const noexcept {
  const auto list = menus();
  if (menuIndex < 0 || static_cast<std::size_t>(menuIndex) >= list.size()) {
    return {};
  }

  const Menu* menu = list[static_cast<std::size_t>(menuIndex)];
  if (!menu || menu->actions().empty()) {
    return {};
  }

  const float leading = leadingWidth(*menu);
  float maxW = 160.0f;
  for (const Action* act : menu->actions()) {
    if (!act) {
      continue;
    }

    const ParsedAccelerator accel = parseAccelerator(act->text());
    float rowW = measureDefaultText(accel.displayText).width + (gkMenuPadX * 2.0F);
    if (!act->shortcut().empty()) {
      rowW += measureDefaultText(act->shortcut()).width + 24.0f;
    }

    if (!act->decorationText().empty()) {
      rowW += measureDefaultText(act->decorationText()).width + 22;
    }

    if (!act->decorationIcon().isNull()) {
      rowW += 36;
    }

    maxW = util::max(maxW, rowW + leading + 6);
  }

  const Rect hdr = menuHeaderRect(menuIndex);
  const float height = (static_cast<float>(menu->actions().size()) * gkItemHeight) + 6.0F;
  return {.x = hdr.x, .y = geometry().bottom(), .width = maxW, .height = height};
}

Rect MenuBar::actionRect(int menuIndex, int actionIndex) const noexcept {
  const Rect dd = dropdownRect(menuIndex);
  if (dd.width <= 0.0f || actionIndex < 0) {
    return {};
  }

  const Rect inner = util::rectInset(dd, Margins{2.0f, 3.0f, 2.0f, 3.0f});
  return {.x = inner.x, .y = inner.y + (static_cast<float>(actionIndex) * gkItemHeight), .width = inner.width, .height = gkItemHeight};
}

bool MenuBar::canInteract() {
  if (isVisible() && isEnabled()) {
    return true;
  }

  closeMenus();
  clearHover();
  setHovered(false);
  return false;
}

bool MenuBar::handleMouseMove(const Vec2& pos) {
  if (!canInteract()) {
    return false;
  }

  const auto list = menus();
  m_hoveredMenuIndex = -1;
  m_hoveredActionIndex = -1;
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    if (util::rectContainsPoint(menuHeaderRect(i), pos)) {
      m_hoveredMenuIndex = i;
      if (m_openMenuIndex >= 0 && m_openMenuIndex != i) {
        m_openMenuIndex = i;
      }

      setHovered(true);
      return true;
    }
  }

  if (m_openMenuIndex >= 0 && static_cast<std::size_t>(m_openMenuIndex) < list.size()) {
    const Menu* openMenu = list[static_cast<std::size_t>(m_openMenuIndex)];
    for (int i = 0; i < static_cast<int>(openMenu->actions().size()); ++i) {
      if (util::rectContainsPoint(actionRect(m_openMenuIndex, i), pos)) {
        m_hoveredActionIndex = i;
        setHovered(true);
        return true;
      }
    }
  }

  const bool inBar = util::rectContainsPoint(geometry(), pos);
  setHovered(inBar);
  return inBar;
}

bool MenuBar::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!canInteract()) {
    return false;
  }

  const Vec2 point{event.x, event.y};
  const bool open = m_openMenuIndex >= 0;
  switch (event.type) {
  case FocusLost:
    closeMenus();
    clearHover();
    setHovered(false);
    return false;
  case MouseLeave:
    clearHover();
    setHovered(false);
    return open;
  case MouseMove:
    if (event.leftButtonHeld == false) {
      m_pointerDown = false;
    }

    // Keep move events available to active drags in the workspace when closed.
    handleMouseMove(point);
    return open;
  case MouseDown:
    if (event.button != 1) {
      return open;
    }

    if (!open && !geometry().contains(point)) {
      return false;
    }

    if (open && dropdownRect(m_openMenuIndex).contains(point)) {
      handleMouseMove(point);
    } else {
      handleClick(point);
    }

    m_pointerDown = true;
    return true;
  case MouseUp:
    if (event.button != 1 || !std::exchange(m_pointerDown, false)) {
      return open;
    }

    if (open && dropdownRect(m_openMenuIndex).contains(point)) {
      handleClick(point);
    } else if (open && !geometry().contains(point)) {
      closeMenus();
    }

    return true;
  case MouseWheel:
    return open;
  default:
    return handleKey(event);
  }
}

bool MenuBar::handleClick(const Vec2& pos) {
  if (!canInteract()) {
    return false;
  }

  const auto list = menus();
  // Check top-level headers first
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    if (util::rectContainsPoint(menuHeaderRect(i), pos)) {
      m_openMenuIndex = (m_openMenuIndex == i) ? -1 : i;
      m_hoveredActionIndex = -1;
      return true;
    }
  }

  // Check open dropdown items
  if (m_openMenuIndex >= 0 && static_cast<std::size_t>(m_openMenuIndex) < list.size()) {
    const Menu* openMenu = list[static_cast<std::size_t>(m_openMenuIndex)];
    for (int i = 0; i < static_cast<int>(openMenu->actions().size()); ++i) {
      if (util::rectContainsPoint(actionRect(m_openMenuIndex, i), pos)) {
        Action* act = openMenu->actions()[static_cast<std::size_t>(i)];
        if (act && act->isEnabled()) {
          closeMenus();
          act->trigger();
        }

        return true;
      }
    }

    if (!dropdownRect(m_openMenuIndex).contains(pos)) {
      closeMenus();
    }

    return true;
  }

  return false;
}

bool MenuBar::handleAccelerator(char key) {
  if (!canInteract()) {
    return false;
  }

  const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(key)));
  const auto list = menus();
  // If a menu is already open, match action accelerators inside it first.
  if (m_openMenuIndex >= 0 && static_cast<std::size_t>(m_openMenuIndex) < list.size()) {
    const Menu* openMenu = list[static_cast<std::size_t>(m_openMenuIndex)];
    for (Action* act : openMenu->actions()) {
      if (!act || !act->isEnabled()) {
        continue;
      }

      const ParsedAccelerator accel = parseAccelerator(act->text());
      if (accel.key != '\0' && accel.key == lower) {
        closeMenus();
        act->trigger();
        return true;
      }
    }
  }

  // Otherwise match top-level menu header accelerators.
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    if (list[static_cast<std::size_t>(i)]->acceleratorKey() == lower) {
      m_openMenuIndex = i;
      m_hoveredActionIndex = -1;
      return true;
    }
  }

  return false;
}

void MenuBar::paint(render::Renderer& renderer, const Theme& theme) {
  renderer.drawRect(geometry(), theme.palette.surface, theme.palette.border, 0.0f, 1.0f);
  const auto list = menus();
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    const Rect r = menuHeaderRect(i);
    if (i == m_openMenuIndex) {
      renderer.drawRectFilled(r, theme.palette.surfaceActive, theme.metrics.cornerRadius * 0.6f);
    } else if (i == m_hoveredMenuIndex) {
      renderer.drawRectFilled(r, theme.palette.surfaceHover, theme.metrics.cornerRadius * 0.6f);
    }

    const Menu* menu = list[static_cast<std::size_t>(i)];
    const Size titleSize = renderer.measureText(menu->displayTitle());
    const Vec2 textPos = util::centerTextInRect(r, titleSize, 10.0f, 0.0f);
    renderer.drawText(textPos, menu->displayTitle(), i == m_openMenuIndex ? theme.palette.accent : theme.palette.textPrimary);
    if (menu->underlineIndex() >= 0 && renderer.window().isAltPressed()) {
      renderer.drawRectFilled(underlineBounds(menu->displayTitle(), menu->underlineIndex(), textPos), i == m_openMenuIndex ? theme.palette.accent : theme.palette.textSecondary, 0.0f);
    }
  }
}

void MenuBar::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  paint(renderer, theme);
}

void MenuBar::renderOpenPopup(render::Renderer& renderer, const Theme& theme) {
  if (!canInteract() || m_openMenuIndex < 0) {
    return;
  }

  const auto list = menus();
  if (static_cast<std::size_t>(m_openMenuIndex) >= list.size()) {
    return;
  }

  const Rect dd = dropdownRect(m_openMenuIndex);
  if (dd.width <= 0.0f) {
    return;
  }

  renderer.drawDropShadow(dd, theme.metrics.cornerRadius);
  renderer.drawRect(dd, theme.palette.surface, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);

  const Menu* openMenu = list[static_cast<std::size_t>(m_openMenuIndex)];
  const float leading = leadingWidth(*openMenu);
  for (int i = 0; i < static_cast<int>(openMenu->actions().size()); ++i) {
    const Action* act = openMenu->actions()[static_cast<std::size_t>(i)];
    if (!act) {
      continue;
    }

    const Rect row = actionRect(m_openMenuIndex, i);
    if (i == m_hoveredActionIndex && act->isEnabled()) {
      renderer.drawRectFilled(row, theme.palette.surfaceHover, theme.metrics.cornerRadius * 0.5f);
    }

    const ParsedAccelerator accel = parseAccelerator(act->text());
    const float cy = util::rectCenter(row).y;
    const auto marker = !act->isEnabled() ? theme.palette.textDisabled : act->isChecked() ? theme.palette.accent : theme.palette.border;
    if (act->isCheckable()) {
      Rect box{row.x + 7, cy - 7, 14, 14};
      renderer.drawRect(box, theme.palette.base, marker, act->isRadio() ? 7.f : 3.f, 1.f);
      if (act->isChecked()) {
        if (act->isRadio()) {
          renderer.drawRectFilled(util::rectInset(box, Margins::uniform(3.5f)), marker, 3.5f);
        } else {
          renderer.drawCheckmark(box, marker, 1.8f);
        }
      }
    }

    const float tx = row.x + gkMenuPadX - 2.F + leading;
    if (!act->icon().isNull()) {
      drawIcon(renderer, act->icon(), {tx - 14, cy}, act->isEnabled());
    }

    const Size labelSize = renderer.measureText(accel.displayText);
    const float ty = util::centerTextInRect(row, labelSize).y;
    const Color fg = act->isEnabled() ? theme.palette.textPrimary : theme.palette.textDisabled;
    renderer.drawText({tx, ty}, accel.displayText, fg);
    if (accel.underlineIndex >= 0 && renderer.window().isAltPressed()) {
      renderer.drawRectFilled(underlineBounds(accel.displayText, accel.underlineIndex, {tx, ty}), theme.palette.accent, 0.0f);
    }

    float right = row.right() - 10.f;
    if (!act->decorationIcon().isNull()) {
      drawIcon(renderer, act->decorationIcon(), {right - 8, cy}, act->isEnabled());
      right -= 26;
    }

    const auto muted = act->isEnabled() ? theme.palette.textSecondary : theme.palette.textDisabled;
    if (!act->decorationText().empty()) {
      right -= renderer.measureText(act->decorationText()).width;
      renderer.drawText({right, ty}, act->decorationText(), muted);
      right -= 14;
    }

    if (!act->shortcut().empty()) {
      const Size scSize = renderer.measureText(act->shortcut());
      renderer.drawText({right - scSize.width, ty}, act->shortcut(), muted);
    }
  }
}

} // namespace glacier

bool glacier::MenuBar::handleKey(const render::InputEvent& event) {
  if (!canInteract()) {
    return false;
  }

  using enum render::InputEventType;
  const auto key = event.type;
  if (key != KeyMenu && m_openMenuIndex < 0) {
    return false;
  }

  if (key == KeyEscape || (key == KeyMenu && m_openMenuIndex >= 0)) {
    closeMenus();
    clearHover();
    return true;
  }

  const auto headers = menus();
  const int count = static_cast<int>(headers.size());
  if (!count) {
    return false;
  }

  if (key == KeyMenu || key == KeyLeft || key == KeyRight) {
    m_openMenuIndex = key == KeyMenu ? 0 : (m_openMenuIndex + count + (key == KeyLeft ? -1 : 1)) % count;
    m_hoveredActionIndex = -1;
  } else if (key != KeyUp && key != KeyDown && key != KeyEnter && key != KeySpace) {
    return false;
  }

  if (m_openMenuIndex >= count) {
    closeMenus();
    return false;
  }

  const auto& actions = headers[m_openMenuIndex]->actions();
  const int n = static_cast<int>(actions.size());
  if (key == KeyEnter || key == KeySpace) {
    if (m_hoveredActionIndex >= 0 && m_hoveredActionIndex < n) {
      auto* action = actions[m_hoveredActionIndex];
      if (action && action->isEnabled()) {
        closeMenus();
        clearHover();
        action->trigger();
      }
    }

    return true;
  }

  int i = m_hoveredActionIndex < 0 && key == KeyUp ? 0 : m_hoveredActionIndex;
  for (int j = 0; j < n; ++j) {
    i = (i + n + (key == KeyUp ? -1 : 1)) % n;
    if (actions[i] && actions[i]->isEnabled()) {
      m_hoveredActionIndex = i;
      break;
    }
  }

  return true;
}

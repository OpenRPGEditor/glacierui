#include "glacier/widgets/input/ComboBox.hpp"
#include "../core/ControlArrows.hpp"
#include "../core/Indicators.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "render/PopupOwnerPriv.hpp"

#include <algorithm>
#include <utility>

namespace glacier {

ComboBox::ComboBox(Widget* parent)
: Widget(parent) {
  SizePolicy policy(SizePolicy::Expanding, SizePolicy::Fixed, SizePolicy::ControlType::ComboBox);
  setSizePolicy(policy);
}

void ComboBox::setEditable(bool editable) {
  if (m_editable == editable) {
    return;
  }

  m_editable = editable;
  if (!editable) {
    setCurrentIndex(m_currentIndex);
  }
}

Rect ComboBox::editorBounds() const noexcept {
  const auto bounds = geometry();
  return {bounds.x, bounds.y, util::max(0.F, bounds.width - skArrowWidth), bounds.height};
}

void ComboBox::commitEdit() {
  if (!m_editor) {
    return;
  }

  auto editor = std::move(m_editor);
  const auto text = editor->text();
  const auto found = std::ranges::find(m_items, text);
  if (found != m_items.end()) {
    setCurrentIndex(static_cast<int>(found - m_items.begin()));
    return;
  }

  m_customText = text;
  if (m_currentIndex != -1) {
    m_currentIndex = -1;
    currentIndexChanged.emit(-1);
  }
}

bool ComboBox::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!m_editable || !isEnabled() || !isVisible() || isPopupVisible()) {
    return false;
  }

  const auto type = event.type;
  if (type == FocusLost || type == KeyTab || type == KeyUp || type == KeyDown) {
    commitEdit();
    return false;
  }

  if (type == MouseDown && event.button == 1) {
    if (!editorBounds().contains({event.x, event.y})) {
      commitEdit();
      return false;
    }

    setFocused(true);
  }

  if (!isFocused()) {
    return false;
  }

  if (!m_editor) {
    if (type != TextInput && type != KeyPaste && type != KeySelectAll && type != KeyDelete && type != KeyBackspace && type != MouseDown) {
      return false;
    }

    m_editor = std::make_shared<LineEdit>(std::string(currentText()));
    m_editor->setFocused(true);
    m_editor->selectAll();
    m_editor->textChanged.connect([this](std::string_view text) {
      editTextChanged.emit(text);
    });
  }

  if (type == KeyEscape) {
    m_editor.reset();
    return true;
  }

  if (type == KeyEnter) {
    commitEdit();
    return true;
  }

  m_editor->setGeometry(editorBounds());

  // An edit listener may replace the item list before the text event returns.
  const auto editor = m_editor;
  return editor->handleEvent(event);
}

void ComboBox::addItem(std::string item) {
  m_items.push_back(std::move(item));
  if (m_currentIndex < 0 && !m_editable) {
    m_currentIndex = 0;
  }

  updateGeometry();
}

void ComboBox::setItems(std::vector<std::string> items) {
  hidePopup();
  m_editor.reset();
  m_customText.clear();
  m_items = std::move(items);
  m_currentIndex = m_items.empty() ? -1 : 0;
  updateGeometry();
}

void ComboBox::setCurrentIndex(int index) {
  m_editor.reset();
  m_customText.clear();
  if (m_items.empty()) {
    m_currentIndex = -1;
    return;
  }

  const int clamped = util::clamp(index, 0, static_cast<int>(m_items.size()) - 1);
  if (clamped != m_currentIndex) {
    m_currentIndex = clamped;
    currentIndexChanged.emit(m_currentIndex);
  }
}

std::string_view ComboBox::currentText() const noexcept {
  if (m_editor) {
    return m_editor->text();
  }

  if (m_currentIndex < 0 || static_cast<std::size_t>(m_currentIndex) >= m_items.size()) {
    return m_customText;
  }

  return m_items[static_cast<std::size_t>(m_currentIndex)];
}

Size ComboBox::sizeHint() const {
  float maxTextW = 0.0f;
  for (const auto& item : m_items) {
    maxTextW = util::max(maxTextW, measureDefaultText(item).width);
  }

  const float preferredW = util::max(maxTextW + 44.0f, 120.0f);
  const float preferredH = 28.0f;
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

namespace {
constexpr float gkRowHeight = 26.F;
}

void ComboBox::showPopup(render::Renderer& renderer) {
  if (isPopupVisible() || !isEnabled() || !isVisible() || m_items.empty()) {
    return;
  }

  const auto* source = render::detail::PopupScope::current(renderer.device());
  const auto& host = source != nullptr ? *source : renderer.window();
  const auto& dm = host.displayMetrics();
  const auto& g = geometry();
  m_rows = util::min(8, static_cast<int>(m_items.size()));
  const float below = dm.logicalViewportHeight() - g.bottom() - 2.f;
  const float above = g.y - 2.f;
  const bool flip = below < (gkRowHeight * static_cast<float>(m_rows)) + 4 && above > below;
  m_rows = util::clamp(static_cast<int>(((flip ? above : below) - 4) / gkRowHeight), 1, m_rows);
  const float height = (static_cast<float>(m_rows) * gkRowHeight) + 4.F;
  const float w = util::min(dm.logicalViewportWidth(), util::max(g.width, sizeHint().width));
  m_popupRect = {.x = util::clamp(g.x, 0.F, dm.logicalViewportWidth() - w), .y = flip ? g.y - height - 2 : g.bottom() + 2, .width = w, .height = height};
  m_highlight = m_currentIndex;
  m_first = util::max(0, m_highlight - m_rows + 1);
  setPressed(true);
  if (host.isNativeWindow() && dm.platform != render::PlatformKind::Headless) {
    const auto scale = dm.effectiveRenderScale();
    const auto fb = dm.framebufferScale();
    render::RenderWindowDesc desc;
    desc.title = tr("Choices");
    desc.x = static_cast<int>(util::round(m_popupRect.x * scale.x / fb.x));
    desc.y = static_cast<int>(util::round(m_popupRect.y * scale.y / fb.y));
    desc.width = static_cast<unsigned>(std::ceil(w * scale.x / fb.x));
    desc.height = static_cast<unsigned>(std::ceil(height * scale.y / fb.y));
    desc.userScale = dm.userScale;
    desc.vsync = false;
    desc.popupMenu = true;
    m_popup = renderer.device().createWindow(desc);
    if (m_popup && !m_popup->isOpen()) {
      m_popup.reset();
    }
  }
}

void ComboBox::hidePopup() {
  m_popup.reset();
  m_highlight = -1;
  setPressed(false);
}

bool ComboBox::popupInput(const render::InputEvent& e, bool native) {
  using enum render::InputEventType;
  if (!isPopupVisible()) {
    return false;
  }

  const auto dismiss = [this] {
    const auto owner = render::detail::PopupHost::ownerOf(m_popup.get());
    hidePopup();
    if (auto* window = render::detail::PopupHost::resolve(owner)) {
      window->requestFocus();
    }
  };

  if (e.type == KeyEscape && isEnabled() && isVisible()) {
    dismiss();
    return true;
  }

  if (!isVisible() || !isEnabled() || e.type == Quit || (native && e.type == FocusLost)) {
    hidePopup();
    return true;
  }

  if (!native && (e.type == Resize || e.type == DpiChanged || e.type == WindowMoved)) {
    hidePopup();
    return false;
  }

  const int last = static_cast<int>(m_items.size()) - 1;
  if (e.type == KeyHome) {
    m_highlight = 0;
  } else if (e.type == KeyEnd) {
    m_highlight = last;
  } else if (e.type == KeyInput && e.matches(Key::PageUp)) {
    m_highlight = util::max(0, m_highlight - m_rows);
  } else if (e.type == KeyInput && e.matches(Key::PageDown)) {
    m_highlight = util::min(last, m_highlight + m_rows);
  } else if (e.type == KeyDown || e.type == KeyUp) {
    m_highlight = util::clamp(m_highlight + (e.type == KeyDown ? 1 : -1), 0, last);
  }

  if (e.type == MouseWheel && e.y != 0) {
    m_highlight = util::clamp(m_highlight + (e.y < 0 ? 1 : -1), 0, last);
  }

  bool accept = e.type == KeyEnter;
  if (e.type == MouseMove || e.type == MouseDown) {
    const Vec2 point{e.x, e.y};
    if (!native && (m_popup || !m_popupRect.contains(point))) {
      if (e.type == MouseDown) {
        hidePopup();
      }

      return true;
    }

    const float y = e.y - (native ? 0.f : m_popupRect.y) - 2;
    const float x = e.x - (native ? 0.f : m_popupRect.x);
    if (y < 0 || y >= gkRowHeight * static_cast<float>(m_rows) || x < 0 || x >= m_popupRect.width) {
      if (e.type == MouseDown) {
        hidePopup();
      }

      return true;
    }

    m_highlight = m_first + static_cast<int>(y / gkRowHeight);
    accept = e.type == MouseDown && e.button == 1;
  }

  m_first = util::clamp(m_first, m_highlight - m_rows + 1, m_highlight);
  if (accept) {
    const int index = m_highlight;
    dismiss();
    setCurrentIndex(index);
  }

  return true;
}

bool ComboBox::handlePopupEvent(const render::InputEvent& event) {
  return popupInput(event, false);
}

void ComboBox::pollPopupEvents() {
  render::InputEvent event;
  while (m_popup && m_popup->pollEvent(event)) {
    popupInput(event, true);
  }

  if (m_popup && !m_popup->isOpen()) {
    hidePopup();
  }
}

void ComboBox::drawItems(render::Renderer& renderer, const Theme& theme, Rect bounds) {
  const auto& p = theme.palette;
  renderer.drawRect(bounds, p.surface, p.border, theme.metrics.cornerRadius);
  renderer.pushClipRect(bounds);
  for (int i = 0; i < m_rows; ++i) {
    const int index = m_first + i;
    const Rect row{.x = bounds.x + 2, .y = bounds.y + 2 + (static_cast<float>(i) * gkRowHeight), .width = bounds.width - 4, .height = gkRowHeight};
    if (index == m_highlight) {
      detail::rowHighlight(renderer, row, theme, true);
    }

    if (index == m_currentIndex) {
      renderer.drawCheckmark({row.x + 4, row.y + 5, 16, 16}, p.systemColors && index == m_highlight ? p.accentText : p.accent, 2.f);
    }

    const auto& label = m_items[index];
    renderer.drawText({row.x + 26, util::centerTextInRect(row, renderer.measureText(label)).y}, label, p.systemColors && index == m_highlight ? p.accentText : p.viewText.value_or(p.textPrimary));
  }

  renderer.popClipRect();
}

void ComboBox::renderPopup(render::Renderer& renderer, const Theme& theme, bool present) {
  if (m_popup && !m_popup->isOpen()) {
    hidePopup();
    return;
  }

  if (!isPopupVisible()) {
    return;
  }

  if (m_popup) {
    // A native popup has its own pass. Opening it while the parent is
    // recording would clear the parent draw list and replace its projection.
    if (auto* owner = renderer.recordingWindow()) {
      owner->schedule({render::RenderStage::AfterFrame, [this, popup = std::weak_ptr(m_popup), theme, present](render::Renderer& target, render::RenderWindow&) {
                         if (!popup.expired()) {
                           renderPopup(target, theme, present);
                         }
                       }});
      return;
    }

    const auto& dm = m_popup->displayMetrics();
    renderer.beginFrame(*m_popup, theme);
    drawItems(renderer, theme, {0, 0, dm.logicalViewportWidth(), dm.logicalViewportHeight()});
    renderer.endFrame(*m_popup, present);
  } else {
    renderer.drawDropShadow(m_popupRect, 3.f);
    drawItems(renderer, theme, m_popupRect);
  }
}

void ComboBox::paint(render::Renderer& renderer, const Theme& theme) {
  const WidgetState st = interactionState();
  const Color fill = (st == WidgetState::Active)     ? theme.palette.surfaceActive
                     : (st == WidgetState::Hover)    ? theme.palette.surfaceHover
                     : (st == WidgetState::Disabled) ? theme.palette.windowBg
                                                     : theme.palette.surface;
  const Color border = (st == WidgetState::Hover || st == WidgetState::Active) ? theme.palette.accent : theme.palette.border;
  const Color textCol = (st == WidgetState::Disabled) ? theme.palette.textDisabled : theme.palette.textPrimary;

  const Rect& g = geometry();
  const auto style = animatedStyle(renderer, theme, "ComboBox", {textCol, fill, border, theme.metrics.borderWidth, theme.metrics.cornerRadius});
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);

  const float textZoneW = util::max(0.0f, g.width - skArrowWidth);
  const auto [textZone, arrowZone] = util::rectSplitHorizontal(g, textZoneW, 0.0f);

  if (m_editor && isEnabled() && isFocused()) {
    m_editor->setGeometry(editorBounds());
    m_editor->render(renderer, theme);
  } else {
    const std::string_view text = currentText();
    const Rect textClip = util::rectInset(textZone, Margins{theme.metrics.framePaddingX, 1.0f, 2.0f, 1.0f});
    renderer.pushClipRect(textClip);
    const Size textSize = renderer.measureText(text);
    renderer.drawText({textClip.x, util::centerTextInRect(g, textSize).y}, text, style.foreground);
    renderer.popClipRect();
  }

  if (arrowZone.width >= 12.0f) {
    detail::drawArrow(renderer, arrowZone, detail::Arrow::Down, st == WidgetState::Hover ? theme.palette.accent : style.foreground);
  }
}

} // namespace glacier

#include "glacier/widgets/dialogs/Wizard.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <algorithm>

namespace glacier {
Wizard::Wizard(std::string title, Rect initialBounds, Widget* parent)
: Dialog(std::move(title), initialBounds, parent)
, m_desired(initialBounds.size()) {
  setOpen(false);
  m_back.clicked.connect([this] {
    back();
  });

  m_next.clicked.connect([this] {
    next();
  });

  m_cancel.clicked.connect([this] {
    reject();
  });

  finished.connect([this](DialogCode) {
    clearFocus();
  });

  layoutControls();
}

int Wizard::addPage(std::string title, Widget* widget, std::function<bool()> validate) {
  if (!widget || widget == this || std::ranges::find(m_pages, widget, &Page::widget) != m_pages.end()) {
    return -1;
  }

  const int index = count();
  m_pages.push_back({std::move(title), widget, std::move(validate), {}});
  widget->setVisible(false);
  if (m_index < 0) {
    setCurrentIndex(index);
  } else {
    layoutControls();
  }

  return index;
}

Widget* Wizard::page(int index) const noexcept {
  return index >= 0 && index < count() ? m_pages[index].widget : nullptr;
}

void Wizard::setPageTitle(int index, std::string title) {
  if (page(index)) {
    m_pages[index].title = std::move(title);
  }
}

void Wizard::setPageHandler(int index, std::function<bool(const render::InputEvent&)> handler) {
  if (page(index)) {
    m_pages[index].handler = std::move(handler);
  }
}

void Wizard::open() {
  if (m_pages.empty()) {
    return;
  }

  setOpen(true);
  m_buttons.refresh();
  if (m_index != 0) {
    setCurrentIndex(0);
  } else {
    layoutControls();
    focusFirst();
  }
}

bool Wizard::back() {
  if (!isOpen() || m_index <= 0) {
    return false;
  }

  setCurrentIndex(m_index - 1);
  return true;
}

bool Wizard::next() {
  if (!isOpen() || !page(m_index)) {
    return false;
  }

  const int index = m_index;
  const auto validate = m_pages[index].validate;
  if (validate && (!validate() || !isOpen() || m_index != index)) {
    return false;
  }

  if (index + 1 == count()) {
    accept();
  } else {
    setCurrentIndex(index + 1);
  }

  return true;
}

void Wizard::setCurrentIndex(int index) {
  auto* nextPage = page(index);
  if (!nextPage || m_index == index) {
    return;
  }

  clearFocus();
  if (auto* old = page(m_index)) {
    old->setVisible(false);
  }

  m_index = index;
  nextPage->setVisible(true);
  layoutControls();
  if (isOpen()) {
    focusFirst();
  }

  currentChanged.emit(index);
}

void Wizard::setGeometry(const Rect& rect) {
  Dialog::setGeometry(rect);
  layoutControls();
}

void Wizard::layoutIn(Rect viewport) {
  Dialog::layoutIn(viewport, m_desired);
}

void Wizard::layoutControls() {
  m_back.setText(tr("Back"));
  m_back.setEnabled(m_index > 0);
  m_next.setText(m_index + 1 == count() ? tr("Finish") : tr("Next"));
  m_next.setEnabled(m_index >= 0);
  m_cancel.setText(tr("Cancel"));
  const auto inner = contentsRect().inset(Margins::uniform(12));
  const float footer = util::min(inner.height, m_buttons.metrics().height);
  const float heading = util::min(32.f, inner.height - footer);
  m_heading = {inner.x, inner.y, inner.width, heading};
  m_body = inner.inset({0, heading + 6, 0, footer + 12});
  m_buttons.layout({inner.x, inner.bottom() - footer, inner.width, footer}, {&m_next, &m_cancel, nullptr}, {&m_back});
  if (auto* active = page(m_index); active && active->geometry() != m_body) {
    active->setGeometry(m_body);
  }
}

void Wizard::clearFocus() {
  if (auto* active = page(m_index)) {
    if (auto* form = dynamic_cast<JsonLayout*>(active)) {
      form->handleEvent({.type = render::InputEventType::FocusLost});
    }

    if (auto* current = FocusChain(*active).current()) {
      current->setFocused(false);
      current->setPressed(false);
    }
  }

  for (auto* button : {&m_back, &m_next, &m_cancel}) {
    button->setFocused(false);
    button->setPressed(false);
    button->setHovered(false);
  }
}

void Wizard::focusFirst() {
  clearFocus();
  if (auto* active = page(m_index); active && FocusChain(*active).handleEvent({.type = render::InputEventType::KeyTab})) {
    return;
  }

  m_next.setFocused(true);
}

void Wizard::tab(bool reverse) {
  auto* active = page(m_index);
  auto stops = FocusChain(*active).tabStops();
  for (auto* button : {&m_back, &m_next, &m_cancel}) {
    if (button->isEnabled() && button->isVisible() && button->tabStop().value_or(true)) {
      stops.push_back(button);
    }
  }

  if (stops.empty()) {
    return;
  }

  if (reverse) {
    std::ranges::reverse(stops);
  }

  auto it = std::ranges::find_if(stops, &Widget::isFocused);
  if (it == stops.end() || ++it == stops.end()) {
    it = stops.begin();
  }

  clearFocus();
  (*it)->setFocused(true);
}

bool Wizard::dispatchPage(const render::InputEvent& event) {
  using enum render::InputEventType;
  auto* active = page(m_index);
  const auto handler = m_pages[m_index].handler;
  if (handler) {
    return handler(event);
  }

  if (auto* form = dynamic_cast<JsonLayout*>(active)) {
    return form->handleEvent(event);
  }

  FocusChain focus(*active);
  if (focus.handleEvent(event)) {
    return true;
  }

  if (auto* button = dynamic_cast<AbstractButton*>(focus.current())) {
    if (event.type == MouseDown && event.button == 1) {
      button->setPressed(true);
    }

    if (event.type == MouseUp && event.button == 1 && button->isPressed()) {
      button->setPressed(false);
      if (button->geometry().contains({event.x, event.y})) {
        button->click();
      }

      return true;
    }
  }

  auto* edit = dynamic_cast<LineEdit*>(focus.current());
  if (!edit || edit->isReadOnly()) {
    return false;
  }

  auto value = std::string(edit->text());
  if (event.type == TextInput) {
    value += event.text;
  } else if (event.type == KeyBackspace && !value.empty()) {
    auto pos = value.size() - 1;
    while (pos && (static_cast<unsigned char>(value[pos]) & 0xc0) == 0x80) {
      --pos;
    }

    value.resize(pos);
  } else {
    return false;
  }

  edit->setText(std::move(value));
  return true;
}

void Wizard::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen() || !isVisible() || !isEnabled() || !page(m_index)) {
    return;
  }

  layoutIn(viewport);
  if (handleMove(event, viewport)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (event.type == KeyTab) {
    tab(event.shift);
    return;
  }

  if (event.type == FocusLost) {
    clearFocus();
    return;
  }

  const Vec2 point{event.x, event.y};
  for (auto* button : {&m_back, &m_next, &m_cancel}) {
    const bool hit = button->isVisible() && button->isEnabled() && button->geometry().contains(point);
    if (event.type == MouseMove || event.type == MouseLeave) {
      button->setHovered(event.type == MouseMove && hit);
      if (event.leftButtonHeld == false) {
        button->setPressed(false);
      }
    }

    if (event.type == MouseDown && event.button == 1 && hit) {
      clearFocus();
      button->setFocused(true);
      button->setPressed(true);
      return;
    }

    if (event.type == MouseUp && event.button == 1 && button->isPressed()) {
      button->setPressed(false);
      if (hit) {
        button->click();
      }

      return;
    }

    if ((event.type == KeyEnter || event.type == KeySpace) && button->isFocused()) {
      button->click();
      return;
    }
  }

  if (event.type == MouseDown) {
    if (!m_body.contains(point)) {
      return;
    }

    clearFocus();
  }

  if (!dispatchPage(event) && event.type == KeyEnter) {
    next();
  }
}

void Wizard::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible() || !isOpen() || !page(m_index)) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
  renderer.pushClipRect(contentsRect());
  const auto progress = trFormat("{} / {}", m_index + 1, count());
  const auto counter = renderer.measureText(progress);
  const auto& title = m_pages[m_index].title;
  const auto heading = m_heading.inset({0, 0, counter.width + 12, 0});
  renderer.pushClipRect(heading);
  renderer.drawText({heading.x, util::centerTextInRect(heading, renderer.measureText(title)).y}, title, theme.palette.textPrimary);
  renderer.popClipRect();
  renderer.drawText({m_heading.right() - counter.width, util::centerTextInRect(m_heading, counter).y}, progress, theme.palette.textSecondary);
  renderer.drawLine({m_heading.x, m_heading.bottom()}, {m_heading.right(), m_heading.bottom()}, theme.palette.border, 1);
  renderer.pushClipRect(m_body);
  page(m_index)->render(renderer, theme);
  renderer.popClipRect();
  for (auto* button : {&m_back, &m_next, &m_cancel}) {
    button->render(renderer, theme);
  }

  renderer.popClipRect();
}
} // namespace glacier

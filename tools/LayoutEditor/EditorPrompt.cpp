#include "EditorPrompt.hpp"

#include "glacier/core/Font.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"

#include <algorithm>

namespace glacier {
EditorPrompt::EditorPrompt() {
  m_dialog.setOpen(false);
  m_dialog.rejected.connect([this] {
    finish(m_cancel);
  });

  for (auto* button : {m_save, m_cancel, m_discard}) {
    button->clicked.connect([this, button] {
      finish(button);
    });
  }
}

void EditorPrompt::ask(std::string title, std::string message, std::function<void()> save, std::function<void()> discard) {
  m_onSave = std::move(save);
  m_onDiscard = std::move(discard);
  const bool question = bool(m_onSave) || bool(m_onDiscard);
  m_save->setText(question ? tr("Save") : tr("OK"));
  m_cancel->setText(tr("Cancel"));
  m_discard->setText(tr("Discard"));
  m_cancel->setVisible(question);
  m_discard->setVisible(bool(m_onDiscard));
  m_save->setVisible(!question || bool(m_onSave));
  for (auto* button : {m_save, m_cancel, m_discard}) {
    button->setPressed(false);
    button->setHovered(false);
    button->setFocused(button == (m_save->isVisible() ? m_save : m_cancel));
  }

  m_lines.clear();
  m_message = std::move(message);
  m_scroll.setPressed(false);
  m_scroll.setValue(0);
  m_footer.refresh();
  m_dialog.setTitle(std::move(title));
  m_dialog.setOpen(true);
}

void EditorPrompt::inform(std::string title, std::string message) {
  ask(std::move(title), std::move(message), {}, {});
}

void EditorPrompt::finish(PushButton* button) {
  // The continuation may open a second prompt, including on a failed save.
  auto save = std::move(m_onSave);
  auto discard = std::move(m_onDiscard);
  m_dialog.setOpen(false);
  if (button == m_save && save) {
    save();
  } else if (button == m_discard && discard) {
    discard();
  }
}

void EditorPrompt::wrap(float width) {
  const auto revision = FontManager::current().metricsRevision();
  if (!m_lines.empty() && width == m_wrapWidth && m_metricsRevision == revision) {
    return;
  }

  m_wrapWidth = width;
  m_metricsRevision = revision;
  m_lineHeight = measureDefaultText("Ag").height + 4;
  m_lines.clear();
  std::string_view remaining = m_message;
  for (;;) {
    const auto next = remaining.find('\n');
    auto line = remaining.substr(0, next);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }

    // Keep whole words when possible. Long paths may wrap at a UTF-8 boundary.
    while (!line.empty() && measureDefaultText(line).width > width) {
      size_t split = 0;
      size_t word = 0;
      for (size_t i = 1; i < line.size(); ++i) {
        if ((static_cast<unsigned char>(line[i]) & 0xc0) == 0x80) {
          continue;
        }

        if (split && measureDefaultText(line.substr(0, i)).width > width) {
          break;
        }

        split = i;
        if (line[i] == ' ') {
          word = i;
        }
      }

      if (!split) {
        break;
      }

      m_lines.push_back(line.substr(0, word ? word : split));
      line.remove_prefix(word ? word + 1 : split);
    }

    m_lines.push_back(line);
    if (next == remaining.npos) {
      break;
    }

    remaining.remove_prefix(next + 1);
  }
}

void EditorPrompt::layout(Rect viewport) {
  const auto style = m_footer.metrics();
  auto buttons = DialogButtonBox::Buttons{m_save, m_cancel, m_discard};
  float width = util::max(480.f, measureDefaultText(m_dialog.title()).width + 32.f);
  float buttonWidth = style.width;
  int count = 0;
  for (auto* button : buttons) {
    if (button->isVisible()) {
      ++count;
      buttonWidth = util::max(buttonWidth, button->sizeHint().width);
    }
  }

  width = util::min(viewport.width, util::max(width, buttonWidth * count + (count - 1) * style.spacing + 32));
  wrap(util::max(1.f, width - 48));
  const float contentHeight = m_lineHeight * m_lines.size();
  m_dialog.layoutIn(viewport, {width, Window::TITLE_BAR_HEIGHT + 48 + contentHeight + style.height});
  const auto inner = m_dialog.contentsRect().inset(Margins::uniform(16));
  const auto footer = util::min(style.height, inner.height);
  m_footer.layout({inner.x, inner.bottom() - footer, inner.width, footer}, buttons);
  std::ranges::sort(buttons, {}, [](auto* b) {
    return b->geometry().x;
  });

  for (size_t i = 0; i < buttons.size(); ++i) {
    buttons[i]->setTabIndex(int(i));
  }

  m_body = inner.inset({0, 0, 16, footer + 16});
  m_scroll.setGeometry({m_body.right() + 2, m_body.y, 14, m_body.height});
  m_scroll.setPageStep(m_body.height);
  m_scroll.setRange(0, contentHeight - m_body.height);
}

void EditorPrompt::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (event.type == KeyEscape) {
    finish(m_cancel);
    return;
  }

  layout(viewport);
  if (m_dialog.handleMove(event, viewport)) {
    return;
  }

  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
    for (auto* button : {m_save, m_cancel, m_discard}) {
      button->setHovered(event.type == MouseMove && button->geometry().contains(point));
      if (event.type != MouseMove || event.leftButtonHeld == false) {
        button->setPressed(false);
      }
    }

    m_scroll.setHovered(event.type == MouseMove && m_scroll.geometry().contains(point));
    if (event.type != MouseMove || event.leftButtonHeld == false) {
      m_scroll.setPressed(false);
    }

    if (m_scroll.isPressed()) {
      m_scroll.setValueFromPoint(point);
    }

    return;
  }

  if (event.type == MouseWheel || event.type == KeyUp || event.type == KeyDown) {
    const float lines = event.type == MouseWheel ? -event.y * 3 : event.type == KeyDown ? 1.f : -1.f;
    m_scroll.setValue(m_scroll.value() + m_lineHeight * lines);
    return;
  }

  FocusChain focus(m_dialog);
  if (event.type == MouseDown && event.button == 1) {
    if (m_scroll.isVisible() && m_scroll.geometry().contains(point)) {
      m_scroll.setPressed(true);
      m_scroll.setValueFromPoint(point);
      return;
    }

    for (auto* button : {m_save, m_cancel, m_discard}) {
      if (button->isVisible() && button->geometry().contains(point)) {
        focus.handleEvent(event);
        button->setPressed(true);
        return;
      }
    }
  } else if (event.type == MouseUp && event.button == 1) {
    m_scroll.setPressed(false);
    for (auto* button : {m_save, m_cancel, m_discard}) {
      if (!button->isPressed()) {
        continue;
      }

      button->setPressed(false);
      if (button->geometry().contains(point)) {
        button->click();
      }

      return;
    }
  } else if (event.type == KeyLeft || event.type == KeyRight) {
    focus.handleEvent({.type = KeyTab, .shift = event.type == KeyLeft});
  } else if (event.type == KeyTab || event.type == KeyEnter || event.type == KeySpace) {
    focus.handleEvent(event);
  }
}

void EditorPrompt::render(render::Renderer& renderer, const Theme& theme, Rect viewport) {
  if (!isOpen()) {
    return;
  }

  layout(viewport);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  m_dialog.render(renderer, theme);
  renderer.pushClipRect(m_body);
  float y = m_body.y - m_scroll.value();
  for (auto line : m_lines) {
    if (y >= m_body.bottom()) {
      break;
    }

    if (y + m_lineHeight > m_body.y) {
      renderer.drawText({m_body.x, y}, line, theme.palette.textPrimary);
    }

    y += m_lineHeight;
  }

  renderer.popClipRect();
  m_scroll.render(renderer, theme);
}
} // namespace glacier

#include "glacier/widgets/buttons/AbstractButton.hpp"

namespace glacier {
AbstractButton::AbstractButton(std::string text, Widget* parent, bool checkable)
: Widget(parent)
, m_text(std::move(text))
, m_checkable(checkable) {}

void AbstractButton::setGeometry(const Rect& rect) {
  const auto size = rect.size().expandedTo(minimumSize()).boundedTo(maximumSize());
  Widget::setGeometry({rect.x, rect.y, size.width, size.height});
}

namespace {
void captionLines(std::string_view text, const auto& visit) {
  while (true) {
    const auto end = text.find('\n');
    auto line = text.substr(0, end);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }

    const auto size = line.empty() ? Size{0, measureDefaultText("Mg").height} : measureDefaultText(line);
    visit(line, size);
    if (end == text.npos) {
      return;
    }

    text.remove_prefix(end + 1);
  }
}
} // namespace

Size AbstractButton::captionSize(std::string_view text) {
  if (text.empty()) {
    return {};
  }

  Size size;
  captionLines(text, [&](std::string_view, Size line) {
    size.width = util::max(size.width, line.width);
    size.height += line.height;
  });

  return size;
}

Vec2 AbstractButton::alignedOrigin(Rect bounds, Size size, Alignment horizontal, Alignment vertical) {
  const auto offset = [](float spare, Alignment alignment) {
    if (spare <= 0 || alignment == Alignment::Leading) {
      return 0.f;
    }

    return alignment == Alignment::Trailing ? spare : spare * .5f;
  };

  return {bounds.x + offset(bounds.width - size.width, horizontal), bounds.y + offset(bounds.height - size.height, vertical)};
}

void AbstractButton::drawCaption(render::Renderer& renderer, Rect bounds, std::string_view text, Color color, Alignment horizontal, Alignment vertical) {
  if (text.empty() || bounds.width <= 0 || bounds.height <= 0) {
    return;
  }

  renderer.pushClipRect(bounds);
  if (!text.contains('\n')) {
    if (horizontal == Alignment::Center && vertical == Alignment::Center) {
      renderer.drawCenteredText(bounds, text, color);
    } else {
      renderer.drawText(alignedOrigin(bounds, renderer.measureText(text), horizontal, vertical), text, color);
    }
  } else {
    float y = alignedOrigin(bounds, captionSize(text), horizontal, vertical).y;
    captionLines(text, [&](std::string_view line, Size size) {
      if (!line.empty()) {
        renderer.drawText({alignedOrigin(bounds, size, horizontal, vertical).x, y}, line, color);
      }

      y += size.height;
    });
  }

  renderer.popClipRect();
}

void AbstractButton::setText(std::string text) {
  if (m_text != text) {
    m_text = std::move(text);
    textChanged.emit(m_text);
    updateGeometry();
  }
}

void AbstractButton::setCheckable(bool enabled) {
  if (!enabled) {
    setChecked(false);
  }

  m_checkable = enabled;
}

void AbstractButton::setChecked(bool checked) {
  if (m_checkable && checked != m_checked) {
    m_checked = checked;
    toggled.emit(checked);
  }
}

void AbstractButton::click() {
  if (!isEnabled()) {
    return;
  }

  if (isCheckable()) {
    nextCheckState();
  }

  clicked.emit();
}
} // namespace glacier

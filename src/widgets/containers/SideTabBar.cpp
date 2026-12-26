#include "glacier/widgets/containers/SideTabBar.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <string>

namespace glacier {
SideTabBar::SideTabBar() {
  m_tabs.currentChanged.connect([this](int selected) {
    for (int index = 0; index < count(); ++index) {
      if (auto* item = button(index)) {
        item->setChecked(index == selected);
      }
    }

    currentChanged.emit(selected);
  });
}

SideTabBar::~SideTabBar() {
  for (int index = 0; index < count(); ++index) {
    detach(index);
  }
}

int SideTabBar::addTab(AbstractButton& item, Widget* page) {
  if (std::ranges::find(m_entries, &item, &Entry::button) != m_entries.end()) {
    return -1;
  }

  const std::string title(item.text());
  const int index = page != nullptr ? m_tabs.addTab(page, title) : m_tabs.addTab(title);
  item.setCheckable(true);
  item.setChecked(index == currentIndex());
  const auto click = item.clicked.connect([this, target = &item] {
    const auto found = std::ranges::find(m_entries, target, &Entry::button);
    if (found != m_entries.end()) {
      setCurrentIndex(static_cast<int>(found - m_entries.begin()));
    }
  });

  const auto destroy = item.destroyed.connect([this, target = &item](Object*) {
    const auto found = std::ranges::find(m_entries, target, &Entry::button);
    if (found != m_entries.end()) {
      // Object::destroyed runs after the button's own signals are gone.
      found->button = nullptr;
      removeTab(static_cast<int>(found - m_entries.begin()));
    }
  });

  m_entries.push_back({.button = &item, .click = click, .destroy = destroy});
  return index;
}

void SideTabBar::detach(int index) {
  const auto& entry = *(m_entries.begin() + index);
  if (auto* item = entry.button) {
    item->clicked.disconnect(entry.click);
    item->destroyed.disconnect(entry.destroy);
  }
}

void SideTabBar::removeTab(int index) {
  if (index < 0 || index >= count()) {
    return;
  }

  detach(index);
  m_entries.erase(m_entries.begin() + index);
  m_tabs.removeTab(index);
}

AbstractButton* SideTabBar::button(int index) const noexcept {
  return index >= 0 && index < count() ? (m_entries.begin() + index)->button : nullptr;
}

bool SideTabBar::isAvailable(int index) const noexcept {
  const auto* item = button(index);
  return item != nullptr && item->isVisible() && item->isEnabled();
}

bool SideTabBar::setCurrentIndex(int index) {
  if (!isAvailable(index)) {
    return false;
  }

  if (index == currentIndex()) {
    button(index)->setChecked(true);
  } else {
    m_tabs.setCurrentIndex(index);
  }

  return true;
}

void SideTabBar::selectAvailable(int start, int step) {
  for (int index = start; index >= 0 && index < count(); index += step) {
    if (isAvailable(index)) {
      for (const auto& entry : m_entries) {
        if (entry.button != nullptr) {
          entry.button->setFocused(entry.button == button(index));
        }
      }

      setCurrentIndex(index);
      return;
    }
  }
}

bool SideTabBar::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type != KeyUp && event.type != KeyDown && event.type != KeyHome && event.type != KeyEnd) {
    return false;
  }

  for (int index = 0; index < count(); ++index) {
    if (!isAvailable(index) || !button(index)->isFocused()) {
      continue;
    }

    const int step = event.type == KeyUp || event.type == KeyEnd ? -1 : 1;
    int start = index + step;
    if (event.type == KeyHome) {
      start = 0;
    } else if (event.type == KeyEnd) {
      start = count() - 1;
    }

    selectAvailable(start, step);
    return true;
  }

  return false;
}
} // namespace glacier

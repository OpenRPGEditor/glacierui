#ifndef GLACIER_WIDGETS_CONTAINERS_SIDETABBAR_HPP
#define GLACIER_WIDGETS_CONTAINERS_SIDETABBAR_HPP

#include "glacier/core/Signal.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <vector>

namespace glacier {
class AbstractButton;

// A vertical button strip for a TabWidget page stack. The host layout owns
// the buttons and places them on either side of the pages.
class SideTabBar final {
public:
  SideTabBar();
  ~SideTabBar();

  SideTabBar(const SideTabBar&) = delete;
  SideTabBar& operator=(const SideTabBar&) = delete;
  SideTabBar(SideTabBar&&) = delete;
  SideTabBar& operator=(SideTabBar&&) = delete;

  // A null page selects external content. Bound pages must outlive their tabs.
  int addTab(AbstractButton& item, Widget* page = nullptr);
  void removeTab(int index);

  [[nodiscard]] int count() const noexcept {
    return m_tabs.count();
  }

  [[nodiscard]] int currentIndex() const noexcept {
    return m_tabs.currentIndex();
  }

  [[nodiscard]] AbstractButton* button(int index) const noexcept;
  [[nodiscard]] bool isAvailable(int index) const noexcept;
  bool setCurrentIndex(int index);
  bool handleEvent(const render::InputEvent& event);

  Signal<int> currentChanged;

private:
  struct Entry {
    AbstractButton* button{};
    ConnectionId click{};
    ConnectionId destroy{};
  };

  void detach(int index);
  void selectAvailable(int start, int step);
  TabWidget m_tabs;
  std::vector<Entry> m_entries;
};
} // namespace glacier

#endif

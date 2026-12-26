#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/SideTabBar.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <iostream>
#include <vector>

int main() {
  using enum glacier::render::InputEventType;
  glacier::PushButton actors("Actors");
  glacier::PushButton classes("Classes");
  glacier::PushButton skills("Skills");
  glacier::PushButton local("Local");
  glacier::Widget actorsPage;
  glacier::Widget skillsPage;
  classes.setEnabled(false);
  local.setVisible(false);
  std::vector<int> changes;
  {
    glacier::SideTabBar tabs;
    tabs.currentChanged.connect([&changes](int index) {
      changes.push_back(index);
    });

    if (tabs.addTab(actors, &actorsPage) != 0 || tabs.addTab(classes) != 1 || tabs.addTab(skills, &skillsPage) != 2 || tabs.addTab(local) != 3 || tabs.addTab(actors) != -1) {
      return 1;
    }

    if (!actors.isChecked() || !actorsPage.isVisible() || skillsPage.isVisible() || tabs.setCurrentIndex(1) || tabs.setCurrentIndex(3) || tabs.setCurrentIndex(-1)) {
      return 2;
    }

    if (tabs.handleEvent({.type = KeyDown})) {
      return 3;
    }

    actors.setFocused(true);
    if (!tabs.handleEvent({.type = KeyDown}) || !skills.isFocused() || actors.isFocused() || actorsPage.isVisible() || !skillsPage.isVisible()) {
      return 4;
    }

    skills.click();
    if (!skills.isChecked() || actors.isChecked() || changes != std::vector<int>{2}) {
      return 5;
    }

    classes.setEnabled(true);
    if (!tabs.handleEvent({.type = KeyUp}) || !classes.isChecked() || !classes.isFocused() || skills.isFocused()) {
      return 6;
    }

    local.setVisible(true);
    if (!tabs.handleEvent({.type = KeyEnd}) || !local.isChecked() || !tabs.handleEvent({.type = KeyHome}) || !actors.isChecked()) {
      return 7;
    }

    {
      glacier::PushButton plugin("Plugin");
      tabs.addTab(plugin);
      plugin.click();
      if (tabs.currentIndex() != 4) {
        return 8;
      }
    }

    if (tabs.count() != 4 || tabs.currentIndex() != 3 || !local.isChecked()) {
      return 9;
    }

    tabs.removeTab(1);
    classes.click();
    skills.click();
    if (tabs.currentIndex() != 1 || !skills.isChecked() || tabs.button(1) != &skills) {
      return 10;
    }
  }

  const auto count = changes.size();
  actors.click();
  if (changes.size() != count || actors.clicked.slotCount() != 0 || actors.destroyed.slotCount() != 0) {
    return 11;
  }

  std::cout << "Side tabs passed focus, selection, page visibility and detachment checks.\\n";
}

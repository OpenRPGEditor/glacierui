#include "glacier/dock/DockManager.hpp"
#include "glacier/dock/DockWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstdlib>

int main() {
  glacier::dock::DockManager tabs;
  glacier::dock::DockWidget map("Map");
  glacier::dock::DockWidget data("Database");
  glacier::dock::DockWidget other("Unmanaged");
  glacier::Widget mapView;
  glacier::Widget dataView;
  map.setContentWidget(&mapView);
  data.setContentWidget(&dataView);
  tabs.addDockWidget(&map, glacier::dock::DockArea::Center);
  if (!tabs.tabifyDockWidget(&map, &data)) {
    return EXIT_FAILURE;
  }

  if (!tabs.activateDockWidget(&map)) {
    return EXIT_FAILURE;
  }

  if (!map.isFocused() || !mapView.isFocused() || dataView.isFocused()) {
    return EXIT_FAILURE;
  }

  data.setVisible(false);
  if (!tabs.selectDockTab(&data) || !tabs.isDockActive(&data) || tabs.isDockActive(&map)) {
    return EXIT_FAILURE;
  }

  if (map.isFocused() || mapView.isFocused() || data.isFocused() || dataView.isFocused()) {
    return EXIT_FAILURE;
  }

  if (!(tabs.activateDockWidget(&data) && data.isFocused() && dataView.isFocused())) {
    return EXIT_FAILURE;
  }

  if (tabs.selectDockTab(nullptr) || tabs.selectDockTab(&other) || tabs.activateDockWidget(&other)) {
    return EXIT_FAILURE;
  }

  if (!(tabs.isDockActive(&data) && dataView.isFocused())) {
    return EXIT_FAILURE;
  }

  tabs.floatDockWidget(&data, {.x = 5, .y = 10, .width = 480, .height = 300});
  if (tabs.selectDockTab(&data) || !tabs.activateDockWidget(&data)) {
    return EXIT_FAILURE;
  }

  if (!tabs.setDockMinimized(&data, true) || data.isFocused() || dataView.isFocused()) {
    return EXIT_FAILURE;
  }

  if (!(tabs.activateDockWidget(&data) && dataView.isFocused() && data.isFloating())) {
    return EXIT_FAILURE;
  }

  tabs.removeDockWidget(&data);
  if (dataView.isFocused() || tabs.activateDockWidget(&data)) {
    return EXIT_FAILURE;
  }

  map.setVisible(false);
  const auto remove = map.visibilityChanged.connectScoped([&](bool visible) {
    if (visible) {
      tabs.removeDockWidget(&map);
    }
  });

  if (tabs.selectDockTab(&map) || tabs.dockCount() != 0) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}

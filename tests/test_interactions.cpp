#include "glacier/core/Keyboard.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <source_location>
#include <string>
#include <thread>

namespace {
using enum glacier::render::InputEventType;

void check(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Interaction check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

template <typename T>
void spinInput(T& spin) {
  spin.setGeometry({30, 20, 200, 36});
  const auto up = glacier::util::rectCenter(spin.plusButtonRect());
  const auto down = glacier::util::rectCenter(spin.minusButtonRect());
  check(spin.handleMouseMove(up) && spin.isHovered());
  check(spin.handleClick(up) && spin.value() == spin.singleStep());
  check(spin.handleClick(down) && spin.value() == 0);
  check(!spin.handleWheel(1, {0, 0}));
  check(spin.handleWheel(.25f, up) && spin.value() == 0);
  check(spin.handleWheel(.75f, up) && spin.value() == spin.singleStep());
  check(spin.handleWheel(-2, up) && spin.value() == 0);
  spin.setWrapping(true);
  check(spin.handleWheel(-1, up) && spin.value() == spin.maximum());
  check(spin.handleWheel(1, up) && spin.value() == 0);
  glacier::FocusChain focus(spin);
  check(focus.handleEvent({.type = KeyTab}));
  check(focus.handleEvent({.type = KeyEnd}) && spin.value() == spin.maximum());
  check(focus.handleEvent({.type = KeyHome}) && spin.value() == 0);
  spin.setEnabled(false);
  check(!spin.handleClick(up) && !spin.handleWheel(1, up) && !spin.handleMouseMove(up) && !spin.isHovered());
  check(!focus.handleEvent({.type = KeyUp}) && spin.value() == 0);
  spin.setEnabled(true);
  spin.setVisible(false);
  check(!spin.handleWheel(1, up) && spin.value() == 0);
}

void wizardInput() {
  glacier::JsonLayout page;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  check(page.load(R"([{"type":"DoubleSpinBox","id":"amount","step":0.25}])", diagnostics));
  glacier::Wizard wizard("Options");
  check(wizard.addPage("Details", &page) == 0);
  wizard.open();
  const glacier::Rect screen{0, 0, 960, 640};
  wizard.layoutIn(screen);
  auto* spin = dynamic_cast<glacier::DoubleSpinBox*>(page.widget("amount"));
  check(spin != nullptr);
  auto p = glacier::util::rectCenter(spin->geometry());
  wizard.handle({.type = MouseMove, .x = p.x, .y = p.y}, screen);
  wizard.handle({.type = MouseWheel, .y = 2}, screen);
  check(spin->value() == .5);
  wizard.handle({.type = MouseLeave}, screen);
  wizard.handle({.type = MouseWheel, .y = 1}, screen);
  check(spin->value() == .5);
}

void selectAllInput() {
  const glacier::render::InputEvent select{.type = KeySelectAll, .control = true};
  glacier::LineEdit line("Aé界");
  int changes = 0;
  line.textChanged.connect([&](std::string_view) {
    ++changes;
  });

  glacier::FocusChain focus(line);
  check(!focus.handleEvent(select) && !line.handleEvent(select));
  check(focus.handleEvent({.type = KeyTab}) && focus.handleEvent(select));
  check(line.selectedText() == "Aé界" && changes == 0);
  check(focus.handleEvent({.type = TextInput, .text = "new界"}) && line.text() == "new界" && changes == 1 && !line.hasSelectedText());
  check(focus.handleEvent({.type = KeyLeft, .shift = true}) && line.selectedText() == "界");
  check(focus.handleEvent({.type = KeyBackspace}) && line.text() == "new" && changes == 2);
  check(focus.handleEvent(select) && focus.handleEvent({.type = KeyLeft}) && line.cursorPosition() == 0 && !line.hasSelectedText());
  check(focus.handleEvent({.type = KeyDelete}) && line.text() == "ew");
  check(focus.handleEvent(select) && focus.handleEvent({.type = KeyDelete}) && line.text().empty() && changes == 4);
  check(focus.handleEvent(select) && !line.hasSelectedText() && changes == 4);
  line.setText("Read only");
  line.setReadOnly(true);
  check(focus.handleEvent(select) && line.selectedText() == line.text());
  focus.handleEvent({.type = TextInput, .text = "discarded"});
  focus.handleEvent({.type = KeyBackspace});
  check(line.text() == "Read only" && changes == 5);
  focus.handleEvent({.type = FocusLost});
  check(!line.isFocused() && !line.hasSelectedText() && !focus.handleEvent(select));
  line.setFocused(true);
  line.setEnabled(false);
  check(!focus.handleEvent(select) && !line.handleEvent(select));

  glacier::ScriptEditor script;
  script.setGeometry({0, 0, 200, 80});
  script.setText("A\n\n世界\n");
  script.setFocused(true);
  check(glacier::FocusChain(script).handleEvent(select) && script.selectedText() == script.text() && script.cursorLine() == 3);
  check(script.handleEvent({.type = TextInput, .text = "α\nβ"}) && script.text() == "α\nβ" && !script.hasSelectedText());
  check(script.handleEvent(select) && script.handleEvent({.type = KeyBackspace}) && script.text().empty());
  script.setText("abc");
  script.selectAll();
  check(script.handleEvent({.type = KeyDelete}) && script.text().empty() && script.cursorPosition() == 0);
  script.setFocused(false);
  check(!script.handleEvent(select));

  glacier::ListWidget list;
  list.addItem("First");
  list.addItem("Second");
  list.setDummyRow(glacier::TableView::DummyRowMode::Click);
  list.setFocused(true);
  check(!glacier::FocusChain(list).handleEvent(select) && list.currentRow() == -1);
  list.setMultiSelectionEnabled(true);
  check(glacier::FocusChain(list).handleEvent(select) && list.currentRow() == 0 && list.isRowSelected(0) && list.isRowSelected(1) && !list.isRowSelected(2));
  list.setCurrentRow(0);
  check(list.isRowSelected(0) && !list.isRowSelected(1));
  list.setMultiSelectionEnabled(false);
  check(!list.selectAll());
}

void sortHeaders(glacier::LayoutDirection direction) {
  using Order = glacier::TableView::SortOrder;
  glacier::TableView table;
  table.setLayoutDirection(direction);
  table.setGeometry({.x = 10, .y = 10, .width = 240, .height = 100});
  table.setHeaders({"ID", "Name"});
  table.setColumnWidth(0, 80);
  table.setColumnsResizable(true);
  table.addRow({"2", "Second"});
  table.addRow({"1", "First"});
  int requests = 0;
  table.sortRequested.connect([&](int column, Order order) {
    check(column == table.sortColumn() && order == table.sortOrder());
    ++requests;
  });

  const auto send = [&](glacier::render::InputEventType type, float posX, int clicks = 1) {
    return table.handleScrollBarEvent({.type = type, .x = posX, .y = 20, .button = 1, .clicks = clicks});
  };

  check(!send(MouseDown, 30) && !send(MouseUp, 30));
  table.setSortingEnabled(true);
  check(send(MouseDown, 30) && requests == 0);
  check(send(MouseUp, 30) && requests == 1 && table.sortColumn() == 0 && table.sortOrder() == Order::Ascending);
  check(send(MouseDown, 30) && send(MouseUp, 30) && table.sortOrder() == Order::Descending);
  check(send(MouseDown, 180) && send(MouseUp, 180) && table.sortColumn() == 1 && table.sortOrder() == Order::Ascending);
  check(table.cellText(0, 0) == "2" && requests == 3);
  for (const auto cancel : {KeyEscape, FocusLost, MouseLeave, MouseMove}) {
    check(send(MouseDown, 30));
    send(cancel, 180);
    send(MouseUp, 30);
    check(requests == 3);
  }

  check(send(MouseDown, 30) && send(MouseUp, 180) && requests == 3);
  check(send(MouseDown, 90) && send(MouseMove, 110) && send(MouseUp, 110));
  check(table.columnWidth(0) == 100 && requests == 3);
  check(send(MouseDown, 110, 2));
  send(MouseUp, 110, 2);
  check(requests == 3);
  table.setHeaderVisible(false);
  check(!send(MouseDown, 30) && !send(MouseUp, 30));
  table.setHeaders({"ID"});
  check(table.sortColumn() == -1);
}

void pageNavigation() {
  const glacier::render::InputEvent down{.type = KeyInput, .key = glacier::Key::PageDown};
  const glacier::render::InputEvent up{.type = KeyInput, .key = glacier::Key::PageUp};
  glacier::TableView table;
  table.setGeometry({.x = 0, .y = 0, .width = 220, .height = 140});
  glacier::FocusChain focus(table);
  check(focus.handleEvent({.type = KeyTab}));
  check(!focus.handleEvent(down));
  for (int row = 0; row < 13; ++row) {
    table.addRow({std::to_string(row)}, row != 0 && row != 6 && row != 12);
  }

  int changes = 0;
  table.rowSelected.connect([&](int) {
    ++changes;
  });

  check(focus.handleEvent(down) && table.selectedRow() == 1);
  check(!focus.handleEvent({.type = KeyInput, .control = true, .key = glacier::Key::PageDown}));
  check(table.visibleRowCount() == 5);
  check(focus.handleEvent(down) && table.selectedRow() == 7 && table.firstVisibleRow() == 3);
  check(focus.handleEvent(down) && table.selectedRow() == 11);
  check(focus.handleEvent(down) && changes == 3);
  check(focus.handleEvent(up) && table.selectedRow() == 5);
  check(focus.handleEvent(up) && table.selectedRow() == 1);

  glacier::ListWidget list;
  list.setGeometry({.x = 0, .y = 0, .width = 220, .height = 110});
  glacier::FocusChain listFocus(list);
  check(listFocus.handleEvent({.type = KeyTab}));
  for (int row = 0; row < 10; ++row) {
    list.addItem(std::to_string(row));
  }

  list.setSelectedRow(0);
  check(listFocus.handleEvent(down) && list.currentRow() == 4);
  list.setGeometry({.x = 0, .y = 0, .width = 220, .height = 18});
  check(listFocus.handleEvent(up) && list.currentRow() == 3);

  glacier::TreeView tree;
  const float height = tree.rowRect(0).y + (5 * glacier::TreeView::skRowHeight);
  tree.setGeometry({.x = 0, .y = 0, .width = 220, .height = height});
  auto& root = tree.addRootItem("Project");
  root.children.push_back({.label = "Hidden"});
  root.expanded = false;
  for (int row = 1; row < 11; ++row) {
    tree.addRootItem(std::to_string(row));
  }

  glacier::FocusChain treeFocus(tree);
  check(!treeFocus.handleEvent(down));
  check(treeFocus.handleEvent({.type = KeyTab}));
  check(treeFocus.handleEvent(down) && tree.selectedRow() == 0);
  check(treeFocus.handleEvent(down) && tree.selectedRow() == 5 && tree.firstVisibleRow() == 1);
  check(tree.handleEvent(down) && tree.selectedRow() == 10);
  tree.setGeometry({.x = 0, .y = 0, .width = 220, .height = height + 1});
  check(tree.handleEvent(up) && tree.selectedRow() == 4);
  check(treeFocus.handleEvent(up) && tree.selectedRow() == 0);

  glacier::SpinBox spin;
  glacier::FocusChain spinFocus(spin);
  check(spinFocus.handleEvent({.type = KeyTab}));
  check(!spinFocus.handleEvent(down));
}

void viewInput() {
  glacier::TableView table;
  table.setGeometry({0, 0, 220, 140});
  for (int i = 0; i < 50; ++i) {
    table.addRow({std::to_string(i)}, i != 1 && i != 49);
  }

  glacier::FocusChain focus(table);
  check(focus.handleEvent({.type = KeyTab}));
  check(focus.handleEvent({.type = KeyHome}) && table.selectedRow() == 0);
  check(focus.handleEvent({.type = KeyDown}) && table.selectedRow() == 2);
  check(focus.handleEvent({.type = KeyUp}) && table.selectedRow() == 0);
  check(focus.handleEvent({.type = KeyEnd}) && table.selectedRow() == 48);
  table.setMultiSelectionEnabled(true);
  check(focus.handleEvent({.type = KeySelectAll}) && table.selectedRow() == 48);
  for (int row = 0; row < table.rowCount(); ++row) {
    check(table.isRowSelected(row) == table.isRowEnabled(row));
  }

  check(focus.handleEvent({.type = KeyHome}));
  check(table.isRowSelected(0) && !table.isRowSelected(48));
  check(table.handleWheel(-1, {42, 60}) && table.firstVisibleRow() > 0);
  check(table.handleScrollBarEvent({.type = MouseDown, .x = 216, .y = 36, .button = 1}));
  check(table.handleScrollBarEvent({.type = MouseMove, .x = 216, .y = 110, .leftButtonHeld = true}));
  const int scrolled = table.firstVisibleRow();
  check(scrolled > 10);
  table.handleScrollBarEvent({.type = MouseMove, .x = 216, .y = 36, .leftButtonHeld = false});
  check(table.firstVisibleRow() == scrolled);

  glacier::TreeView tree;
  tree.setGeometry({0, 0, 220, 140});
  auto& project = tree.addRootItem("Project");
  project.children.push_back({"Map"});
  glacier::FocusChain treeFocus(tree);
  check(treeFocus.handleEvent({.type = KeyTab}) && tree.isFocused());
  check(treeFocus.handleEvent({.type = KeyHome}));
  check(treeFocus.handleEvent({.type = KeyLeft}) && !project.expanded);
  check(treeFocus.handleEvent({.type = KeyRight}) && project.expanded);
  check(treeFocus.handleEvent({.type = KeyDown}) && tree.selectedRow() == 1);

  project.children.push_back({"Sibling"});
  project.draggable = false;
  check(!tree.dragDropEnabled());
  tree.setDragDropEnabled(true);
  std::vector<glacier::TreeView::Drop> requests;
  tree.moveRequested.connect([&](glacier::TreeView::Drop drop) {
    requests.push_back(drop);
  });

  tree.setDropValidator([](glacier::TreeView::Drop drop) {
    return drop.target != 0 || drop.position == glacier::TreeView::DropPosition::Into;
  });

  const auto drag = [&](float target, bool cancel = false) {
    check(tree.handleEvent({.type = MouseDown, .x = 62, .y = 54, .button = 1}));
    check(tree.handleEvent({.type = MouseMove, .x = 64, .y = 55, .leftButtonHeld = true}));
    check(!tree.isDragging() && tree.selectedRow() == 1);
    check(tree.handleEvent({.type = MouseMove, .x = 62, .y = target, .leftButtonHeld = true}));
    check(tree.isDragging());
    if (cancel) {
      check(tree.handleEvent({.type = KeyEscape}));
    } else {
      check(tree.handleEvent({.type = MouseUp, .x = 62, .y = target, .button = 1}));
    }

    check(!tree.isDragging() && !tree.dropTarget() && tree.selectedRow() == 1);
  };

  drag(34, true);
  drag(5);
  drag(225);
  check(requests.empty());
  drag(25);
  drag(34);
  drag(43);
  drag(14);
  using enum glacier::TreeView::DropPosition;
  check(requests == std::vector<glacier::TreeView::Drop>{{2, 1, Before}, {2, 1, Into}, {2, 1, After}, {2, 0, Into}});
  check(tree.handleClick({62, 54}) && tree.selectedRow() == 2);
  check(tree.handleEvent({.type = MouseDown, .x = 62, .y = 54, .button = 1}));
  check(tree.handleEvent({.type = MouseMove, .x = 62, .y = 22, .leftButtonHeld = false}));
  check(!tree.isDragging() && requests.size() == 4);
  for (int i = 0; i < 15; ++i) {
    project.children.push_back({"Test"});
  }

  tree.centerRow(11);
  check(tree.firstVisibleRow() == 8);
  tree.centerRow(1);
  check(tree.firstVisibleRow() == 0);

  glacier::DiffView difference;
  difference.setGeometry({0, 0, 520, 260});
  difference.setTexts("abc\nkeep\nold", "new\nkeep\ncurrent");
  check(difference.currentChange() == 0 && difference.changeCount() == 2);
  difference.setFocused(true);
  int selected = -1;
  difference.currentChanged.connect([&](int change) {
    selected = change;
  });

  check(difference.handleEvent({.type = KeyFindNext}) && selected == 1);
  check(difference.handleEvent({.type = KeyFindNext, .shift = true}) && selected == 0);
  check(difference.handleEvent({.type = KeyUp}) && selected == 1);
  check(difference.handleEvent({.type = MouseDown, .x = 68, .y = 38, .button = 1}) && selected == 0);
  using Side = glacier::LineDiff::Side;
  check(!difference.changeActionsVisible());
  int decisions = 0;
  difference.changeRequested.connect([&](int index, Side side) {
    ++decisions;
    difference.setResolution(index, side);
  });

  difference.setChangeActionsVisible(true);
  auto send = [&](glacier::render::InputEventType type, Side side, bool accept) {
    const auto box = difference.changeActionRect(1, side, accept);
    check(box.width > 0);
    const auto p = glacier::util::rectCenter(box);
    return difference.handleEvent({.type = type, .x = p.x, .y = p.y, .button = 1});
  };

  check(send(MouseDown, Side::Left, true));
  check(send(MouseUp, Side::Right, true) && !decisions);
  for (auto side : {Side::Left, Side::Right}) {
    check(send(MouseDown, side, true) && send(MouseUp, side, true));
    check(difference.resolution(1) == side && selected == 1);
    check(send(MouseDown, side, false) && send(MouseUp, side, false));
    check(difference.resolution(1) != side);
  }

  check(decisions == 4 && !difference.resolution(0));
  check(difference.handleEvent({.type = KeyRight, .control = true}) && difference.resolution(1) == Side::Right);
  difference.setResolution(1, std::nullopt);
  check(!difference.resolution(1) && !difference.resolution(2));
  check(send(MouseDown, Side::Right, true));
  difference.handleEvent({.type = FocusLost});
  send(MouseUp, Side::Right, true);
  check(!difference.resolution(1));
  difference.setTexts("A\nB\nC", "A\nC");
  check(!difference.resolution(0) && difference.changeActionRect(1, Side::Left, true).width == 0);
  check(!difference.setFont({.family = "NonexistentDiffFont"}));
  check(!difference.setFont({.pointSize = 0}));
  difference.setTexts("start\nleft\nremoved\nkeep\nafter\n", "start\nkeep\nnew\n");
  check(difference.changeCount() == 2);
  auto navigate = [&](bool next) {
    auto center = glacier::util::rectCenter(difference.navigationButtonRect(next));
    for (auto type : {MouseDown, MouseUp}) {
      check(difference.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
    }
  };

  navigate(true);
  check(difference.currentChange() == 1);
  navigate(false);
  check(difference.currentChange() == 0);
  navigate(false);
  check(difference.currentChange() == 1);
  const auto a = difference.changeActionRect(1, Side::Left, true);
  const auto b = difference.changeActionRect(1, Side::Right, true);
  check(a.y > b.y && a.x < b.x);
  const auto before = decisions;
  check(send(MouseDown, Side::Right, true) && send(MouseUp, Side::Right, true));
  check(decisions == before + 1 && difference.resolution(1) == Side::Right);
  check(difference.setStyleSheet("DiffConflict {background: #7e351d; border-color: #a73710;} DiffKey {color: #fde4e5;}"));
  difference.setTexts("a\nb\nc", "d");
  check(difference.currentChange() == 0 && !difference.resolution(0));
  difference.setChangeActionsVisible(false);
  check(difference.changeActionRect(0, Side::Left, true).width == 0);
  difference.setTexts("same", "same");
  check(difference.currentChange() == -1 && !difference.handleEvent({.type = KeyFindNext}));
}

void barInput() {
  glacier::MenuBar menu;
  menu.setGeometry({0, 0, 420, 32});
  glacier::Action build("&Build");
  build.setCheckable(true);
  menu.addMenu("&File")->addAction(&build);
  const auto header = glacier::util::rectCenter(menu.menuHeaderRect(0));
  const auto row = menu.actionRect(0, 0);
  const glacier::Vec2 marker{row.x + 14, glacier::util::rectCenter(row).y};
  int triggers = 0;
  build.triggered.connect([&](bool checked) {
    ++triggers;
    check(checked == build.isChecked());
  });

  const auto press = [&](glacier::Vec2 point) {
    check(menu.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}));
  };

  const auto release = [&](glacier::Vec2 point) {
    check(menu.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}));
  };

  // Hold the header, drag down into the check column and release.
  press(header);
  check(menu.handleEvent({.type = MouseMove, .x = marker.x, .y = marker.y, .leftButtonHeld = true}));
  check(menu.openMenuIndex() == 0 && !build.isChecked() && triggers == 0);
  release(marker);
  check(menu.openMenuIndex() == -1 && build.isChecked() && triggers == 1);

  // A separate click on the label also activates exactly once, on release.
  press(header);
  release(header);
  check(menu.openMenuIndex() == 0);
  press(glacier::util::rectCenter(row));
  check(menu.openMenuIndex() == 0 && build.isChecked() && triggers == 1);
  release(glacier::util::rectCenter(row));
  check(menu.openMenuIndex() == -1 && !build.isChecked() && triggers == 2);

  build.setEnabled(false);
  press(header);
  release(header);
  press(marker);
  release(marker);
  check(menu.openMenuIndex() == 0 && !build.isChecked() && triggers == 2);
  build.setEnabled(true);
  press(marker);
  release({400, 100});
  check(menu.openMenuIndex() == -1 && !build.isChecked() && triggers == 2);
  press(header);
  menu.handleEvent({.type = FocusLost});
  check(!menu.handleEvent({.type = MouseUp, .x = marker.x, .y = marker.y, .button = 1}));
  check(menu.openMenuIndex() == -1 && !build.isChecked() && triggers == 2);

  check(menu.handleClick(header) && menu.openMenuIndex() == 0);
  check(menu.handleKey({.type = KeyDown}));
  check(menu.handleKey({.type = KeyEnter}) && build.isChecked());
  menu.setEnabled(false);
  check(!menu.handleMouseMove(header) && !menu.handleClick(header) && !menu.handleAccelerator('f') && menu.openMenuIndex() == -1);
  glacier::ToolBar tools;
  tools.setGeometry({0, 0, 420, 40});
  tools.addAction(&build);
  check(tools.handleMouseMove({30, 16}) && tools.isHovered());
  tools.setEnabled(false);
  check(!tools.handleMouseMove({30, 16}) && !tools.handleClick({30, 16}) && !tools.isHovered());
}

void choiceInput() {
  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  glacier::ComboBox combo;
  combo.setItems({"A", "B", "C"});
  combo.setGeometry({12, 12, 200, 32});
  glacier::FocusChain focus(combo);
  check(focus.handleEvent({.type = KeyTab}));
  check(focus.handleEvent(renderer, {.type = KeySpace}) && combo.isPopupVisible());
  check(combo.handlePopupEvent({.type = KeyDown}));
  check(combo.handlePopupEvent({.type = KeyEscape}) && !combo.isPopupVisible() && combo.currentIndex() == 0);
  check(focus.handleEvent(renderer, {.type = KeyEnter}));
  check(combo.handlePopupEvent({.type = MouseWheel, .y = -1}));
  check(combo.handlePopupEvent({.type = KeyEnter}) && !combo.isPopupVisible() && combo.currentIndex() == 1);
  combo.setItems({"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K"});
  combo.setCurrentIndex(5);
  int changes = 0;
  combo.currentIndexChanged.connect([&](int) {
    ++changes;
  });

  check(focus.handleEvent(renderer, {.type = KeySpace}));
  check(combo.handlePopupEvent({.type = KeyEnd}));
  check(combo.currentIndex() == 5 && changes == 0);
  check(combo.handlePopupEvent({.type = KeyEscape}) && combo.currentIndex() == 5 && changes == 0);
  check(focus.handleEvent(renderer, {.type = KeyEnter}));
  check(combo.handlePopupEvent({.type = KeyHome}));
  check(combo.handlePopupEvent({.type = KeyDown}));
  check(combo.handlePopupEvent({.type = KeyEnter}) && combo.currentIndex() == 1 && changes == 1);
  check(focus.handleEvent(renderer, {.type = KeyEnter}));
  check(combo.handlePopupEvent({.type = KeyEnd}));
  check(combo.handlePopupEvent({.type = KeyInput, .key = glacier::Key::PageDown}));
  check(combo.handlePopupEvent({.type = KeyEnter}) && combo.currentText() == "K" && changes == 2);
  check(focus.handleEvent(renderer, {.type = KeyEnter}));
  check(combo.handlePopupEvent({.type = KeyInput, .key = glacier::Key::PageUp}));
  check(combo.handlePopupEvent({.type = KeyEnter}) && combo.currentText() == "C" && changes == 3);
  check(focus.handleEvent(renderer, {.type = KeyEnter}));
  check(combo.handlePopupEvent({.type = KeyInput, .key = glacier::Key::PageDown}));
  check(combo.handlePopupEvent({.type = KeyEnter}) && combo.currentText() == "K" && changes == 4);

  combo.setEnabled(false);
  check(!focus.handleEvent(renderer, {.type = KeySpace}) && !combo.isPopupVisible());

  glacier::Widget panel;
  auto* first = panel.emplaceChild<glacier::RadioButton>("One");
  auto* disabled = panel.emplaceChild<glacier::RadioButton>("Two");
  auto* last = panel.emplaceChild<glacier::RadioButton>("Three");
  disabled->setEnabled(false);
  glacier::FocusChain group(panel);
  check(group.handleEvent({.type = KeyTab}) && first->isFocused());
  check(group.handleEvent({.type = KeySpace}) && first->isChecked());
  check(group.handleEvent({.type = KeyRight}) && last->isFocused() && last->isChecked() && !first->isChecked());
  check(group.handleEvent({.type = KeyTab, .shift = true}) && first->isFocused());
  glacier::ListWidget list;
  list.setGeometry({0, 0, 220, 100});
  list.addItem("One");
  list.addItem("Two");
  check(list.handleClick({24, 10}) && list.currentText() == "One");
  check(glacier::FocusChain(list).handleEvent({.type = KeyTab}));
  check(glacier::FocusChain(list).handleEvent({.type = KeyDown}) && list.currentText() == "Two");
}

void rangeInput() {
  glacier::ScrollBar bar;
  bar.setGeometry({20, 10, 16, 200});
  glacier::FocusChain keys(bar);
  check(keys.handleEvent({.type = KeyTab}));
  check(keys.handleEvent({.type = KeyDown}) && bar.value() > 0);
  check(keys.handleEvent({.type = KeyUp}) && bar.value() == 0);
  bar.setRange(0, 0);
  check(!bar.isVisible() && !keys.handleEvent({.type = KeyTab}));
  glacier::Widget content;
  content.setMinimumSize({200, 600});
  glacier::ScrollArea area;
  area.setGeometry({0, 0, 200, 100});
  area.setContentWidget(&content);
  check(!area.handleWheel(-1, {240, 60}));
  check(area.handleWheel(-1, {60, 60}) && area.scrollOffsetY() > 0);
  area.setEnabled(false);
  check(!area.handleWheel(1, {60, 60}) && area.scrollOffsetY() > 0);
  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  check(form.load(R"({"type":"Canvas","children":[{"type":"Dial","id":"pan","width":100,"height":100}]})", diagnostics));
  form.setGeometry({0, 0, 120, 120});
  auto* dial = dynamic_cast<glacier::Dial*>(form.widget("pan"));
  check(dial != nullptr);
  check(form.handleEvent({.type = MouseDown, .x = 12, .y = 50, .button = 1}));
  check(dial->value() < 40);
  check(form.handleEvent({.type = MouseMove, .x = 92, .y = 50, .leftButtonHeld = true}));
  check(dial->value() > 60);
  form.handleEvent({.type = FocusLost});
  const auto value = dial->value();
  form.handleEvent({.type = MouseMove, .x = 12, .y = 50, .leftButtonHeld = true});
  check(!dial->isPressed() && dial->value() == value);
}

void dialOutline() {
  glacier::LayoutEditor editor;
  editor.setToolBarVisible(false);
  editor.setPaletteVisible(false);
  editor.setGeometry({0, 0, 1100, 760});
  editor.setDesignMode(true);
  constexpr auto source = R"({"type":"Canvas","children":[{"type":"Dial","id":"level","x":64,"y":72,"width":320,"height":320,"value":65}]})";
  check(editor.setSource(source));
  auto* dial = editor.preview().widget("level");
  check(dial != nullptr);
  const auto bounds = dial->geometry();
  check(bounds.width == 320 && bounds.height == 320);
  const auto start = glacier::util::rectCenter(bounds);
  const auto end = start + glacier::Vec2{376, 88};
  for (auto cancel : {KeyEscape, FocusLost, MouseLeave}) {
    check(editor.handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}));
    check(editor.handleEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}));
    check(editor.selectedIndex() == 0 && dial->geometry() == bounds);
    editor.handleEvent({.type = cancel});
    editor.handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = 1});
    check(editor.source() == source && !editor.canUndo());
    check(editor.preview().widget("level") == dial && dial->geometry() == bounds);
  }
}

void previewInput() {
  glacier::LayoutEditor editor;
  editor.setToolBarVisible(false);
  constexpr auto source = R"({"type":"Canvas","children":[
    {"type":"LineEdit","id":"name","tabIndex":1,"x":10,"y":12,"width":180,"height":30},
    {"type":"PushButton","id":"run","text":"Run","action":"go","tabIndex":2,"x":210,"y":12,"width":120,"height":30},
    {"type":"CheckBox","id":"flag","text":"On","tabIndex":3,"x":10,"y":58,"width":120,"height":30},
    {"type":"SpinBox","id":"count","x":160,"y":58,"width":160,"height":30},
    {"type":"Slider","id":"zoom","min":0,"max":100,"x":10,"y":108,"width":320,"height":30},
    {"type":"Dial","id":"pan","x":10,"y":150,"width":90,"height":90},
    {"type":"DoubleSpinBox","id":"rate","x":160,"y":152,"width":160,"height":30},
    {"type":"PushButton","id":"off","text":"Disabled","enabled":false,"x":160,"y":200,"width":160,"height":30},
    {"type":"LineEdit","id":"copy","x":360,"y":12,"width":170,"height":30},
    {"type":"Label","id":"echo","x":360,"y":60,"width":170,"height":30}
  ],"connections":[["name","textChanged","copy","setText"],["copy","textChanged","echo","setText"],
      ["copy","textChanged","name","setText"],["run","clicked","name","clear"]]})";
  auto& form = editor.preview();
  int clicks = 0;
  editor.action.connect([&](const glacier::JsonLayoutEvent& event) {
    check(event.id != "off");
    if (event.id == "run") {
      ++clicks;
    }
  });

  const auto point = [&](std::string_view id, float x = .5f) {
    auto* item = form.widget(id);
    check(item != nullptr);
    const auto g = item->geometry();
    return glacier::Vec2{g.x + g.width * x, g.y + g.height * .5f};
  };

  const auto mouse = [&](glacier::render::InputEventType type, glacier::Vec2 p, bool held = false) {
    editor.handleEvent({.type = type, .x = p.x, .y = p.y, .button = 1, .leftButtonHeld = held});
  };

  const auto click = [&](std::string_view id) {
    const auto p = point(id);
    mouse(MouseMove, p);
    mouse(MouseDown, p, true);
    mouse(MouseUp, p);
  };

  for (int pass = 0; pass < 500; ++pass) {
    editor.setDesignMode(false);
    editor.setGeometry({float(pass % 19), float(pass % 11), float(680 + pass % 600), float(520 + pass % 300)});
    check(editor.setSource(source));
    check(editor.handleEvent({.type = KeyTab}));
    check(form.widget("name")->isFocused());
    check(editor.handleEvent({.type = TextInput, .text = "Map 世界"}));
    check(editor.handleEvent({.type = KeyBackspace}));
    check(form.value("name") == "Map 世" && form.value("echo") == "Map 世");
    check(editor.handleEvent({.type = KeyTab}));
    check(form.widget("run")->isFocused());
    check(editor.handleEvent({.type = KeySpace}));
    check(form.value("name").empty() && form.value("echo").empty());
    mouse(MouseDown, point("run"), true);
    mouse(MouseUp, point("name"));
    click("off");
    check(clicks == pass * 2 + 1);
    click("run");
    check(clicks == pass * 2 + 2);
    click("flag");
    check(form.value("flag") == "true");
    for (auto id : {"count", "rate"}) {
      mouse(MouseMove, point(id));
      auto initial = form.value(id);
      check(editor.handleEvent({.type = MouseWheel, .y = 1}));
      check(form.value(id) != initial);
      editor.handleEvent({.type = FocusLost});
      check(!form.widget(id)->isHovered());
      auto after = form.value(id);
      editor.handleEvent({.type = MouseWheel, .y = 1});
      check(form.value(id) == after);
    }

    for (auto id : {"zoom", "pan"}) {
      mouse(MouseDown, point(id, .2f), true);
      auto before = form.value(id);
      mouse(MouseMove, point(id, .9f), true);
      check(form.value(id) != before);
      const auto liveValue = form.value(id);
      const auto widgetId = form.widget(id)->objectId();
      editor.setDesignMode(true);
      editor.setConnectionMode(true);
      check(form.value("flag") == "true" && form.value(id) == liveValue);
      check(form.widget(id)->objectId() == widgetId);
      check(!form.widget(id)->isPressed());
      editor.setDesignMode(false);
      before = form.value(id);
      mouse(MouseMove, point(id, .2f), true);
      check(form.value(id) == before);
    }

    mouse(MouseDown, point("run"), true);
    editor.setEnabled(false);
    mouse(MouseUp, point("run"));
    editor.setEnabled(true);
    check(!form.widget("run")->isPressed());
    check(!editor.canUndo() && editor.source() == source);
  }
}

void formInput(bool native) {
  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  check(form.load(R"({"type":"Canvas","children":[
    {"type":"LineEdit","id":"name","x":20,"y":20,"width":180,"height":32},
    {"type":"CheckBox","id":"save","text":"Save","x":20,"y":70,"width":180,"height":32},
    {"type":"Slider","id":"zoom","min":0,"max":100,"x":20,"y":125,"width":280,"height":34},
    {"type":"SpinBox","id":"count","x":20,"y":176,"width":180,"height":32},
    {"type":"PushButton","id":"off","text":"Disabled","enabled":false,"x":20,"y":228,"width":130,"height":32},
    {"type":"PushButton","id":"apply","text":"Apply","x":20,"y":280,"width":130,"height":32}
  ]})",
                  diagnostics));
  form.setGeometry({0, 0, 420, 360});
  auto* zoom = dynamic_cast<glacier::Slider*>(form.widget("zoom"));
  auto* apply = dynamic_cast<glacier::PushButton*>(form.widget("apply"));
  auto* off = dynamic_cast<glacier::PushButton*>(form.widget("off"));
  check(zoom && apply && off);
  int clicks = 0;
  int disabled = 0;
  apply->clicked.connect([&] {
    ++clicks;
  });

  off->clicked.connect([&] {
    ++disabled;
  });

  if (native) {
    glacier::render::RendererConfig cfg;
    cfg.initialWidth = 420;
    cfg.initialHeight = 360;
    cfg.windowTitle = "Glacier interaction test";
    glacier::render::Renderer renderer(cfg);
    renderer.window().setBordered(false);
    const auto theme = glacier::Theme::glacier();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!clicks && std::chrono::steady_clock::now() < deadline) {
      glacier::render::InputEvent event;
      while (renderer.window().pollEvent(event)) {
        form.handleEvent(event);
      }

      renderer.beginFrame(theme);
      form.render(renderer, theme);
      renderer.drawRectFilled({0, 0, 8, 8}, glacier::Color::fromHex(0xff0198));
      renderer.endFrame();
      std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    std::fprintf(stderr, "Name %s, save %s, zoom %.1f, count %s, clicks %d, disabled %d\n", form.value("name").c_str(), form.value("save").c_str(), double(zoom->value()), form.value("count").c_str(),
                 clicks, disabled);
  } else {
    const auto pointer = [&](glacier::render::InputEventType type, float x, float y, bool held = false) {
      form.handleEvent({.type = type, .x = x, .y = y, .button = 1, .leftButtonHeld = held});
    };

    const auto click = [&](float y) {
      pointer(MouseMove, 64, y);
      pointer(MouseDown, 64, y, true);
      pointer(MouseUp, 64, y);
    };

    click(36);
    check(form.handleEvent({.type = TextInput, .text = "abc"}));
    check(form.handleEvent({.type = KeyTab}) && form.widget("save")->isFocused());
    check(form.handleEvent({.type = KeySpace}));
    pointer(MouseDown, 45, 142, true);
    const auto start = zoom->value();
    zoom->setEnabled(false);
    pointer(MouseMove, 280, 142, true);
    pointer(MouseUp, 280, 142);
    check(zoom->value() == start && !zoom->isPressed());
    zoom->setEnabled(true);
    pointer(MouseDown, 45, 142, true);
    pointer(MouseMove, 280, 142, true);
    pointer(MouseUp, 280, 142);
    pointer(MouseMove, 60, 192);
    check(form.handleEvent({.type = MouseWheel, .y = 1}));
    click(244);
    check(!off->isHovered());
    pointer(MouseMove, 64, 296);
    check(apply->isHovered());
    pointer(MouseDown, 64, 296, true);
    check(apply->isPressed());
    pointer(MouseUp, 360, 320);
    check(!apply->isPressed() && !clicks);
    click(296);
  }

  check(form.value("name") == "abc");
  check(form.value("save") == "true");
  check(zoom->value() > 80);
  check(form.value("count") == "1");
  check(clicks == 1 && disabled == 0);
}
} // namespace

int main(int argc, char** argv) {
  glacier::SpinBox quantity;
  glacier::DoubleSpinBox ratio;
  ratio.setSingleStep(.25);
  spinInput(quantity);
  spinInput(ratio);
  wizardInput();
  selectAllInput();
  sortHeaders(glacier::LayoutDirection::LeftToRight);
  sortHeaders(glacier::LayoutDirection::RightToLeft);
  pageNavigation();
  viewInput();
  barInput();
  choiceInput();
  rangeInput();
  dialOutline();
  previewInput();
  formInput(argc == 2 && std::string_view(argv[1]) == "--native");
}

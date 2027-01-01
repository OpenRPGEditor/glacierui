#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/AbstractSlider.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <algorithm>
#include <limits>
#include <ranges>

namespace glacier {
std::vector<Widget*> FocusChain::controls() const {
  std::vector<Widget*> result;
  auto visit = [&](auto&& self, Widget* w) -> void {
    if (!w->isVisible() || !w->isEnabled()) {
      return;
    }

    const auto* area = dynamic_cast<ScrollArea*>(w);
    if ((area != nullptr && (area->isPressed() || area->maxScrollY() > 0)) || w->tabStop().value_or(false) || w->tabIndex() >= 0 || dynamic_cast<AbstractButton*>(w) ||
        dynamic_cast<AbstractSlider*>(w) || dynamic_cast<ComboBox*>(w) || dynamic_cast<LineEdit*>(w) || dynamic_cast<TextEdit*>(w) || dynamic_cast<ScriptEditor*>(w) || dynamic_cast<SpinBox*>(w) ||
        dynamic_cast<DoubleSpinBox*>(w) || dynamic_cast<TableView*>(w) || dynamic_cast<TreeView*>(w) || dynamic_cast<TabWidget*>(w)) {
      result.push_back(w);
    }

    for (auto& child : w->children()) {
      if (auto* widget = dynamic_cast<Widget*>(child.get())) {
        self(self, widget);
      }
    }
  };

  visit(visit, &m_root);
  return result;
}

std::vector<Widget*> FocusChain::tabStops() const {
  auto items = controls();
  std::erase_if(items, [](const Widget* widget) {
    return !widget->tabStop().value_or(true);
  });

  std::ranges::stable_sort(items, {}, [](const Widget* widget) {
    return widget->tabIndex() < 0 ? std::numeric_limits<int>::max() : widget->tabIndex();
  });

  return items;
}

Widget* FocusChain::current() const {
  for (auto* w : controls()) {
    if (w->isFocused()) {
      return w;
    }
  }

  return nullptr;
}

namespace {
bool pageTable(TableView& table, bool down) {
  const int last = table.rowCount() - 1;
  if (last < 0) {
    return false;
  }

  const int current = table.selectedRow();
  const int overlap = dynamic_cast<ListWidget*>(&table) != nullptr ? 1 : 0;
  const int distance = util::max(1, table.visibleRowCount() - overlap);
  const int step = down || current < 0 ? 1 : -1;
  int row = current < 0 ? 0 : util::clamp(current + (step * distance), 0, last);
  while (row >= 0 && row <= last && !table.isRowEnabled(row)) {
    row += step;
  }

  // A disabled tail should still let the user reach the last selectable row.
  if (current >= 0 && (row < 0 || row > last)) {
    row -= step;
    while (row != current && !table.isRowEnabled(row)) {
      row -= step;
    }
  }

  if (table.isRowEnabled(row)) {
    table.setSelectedRow(row);
  }

  return true;
}

bool routeMultiline(Widget* widget, const render::InputEvent& event) {
  if (auto* edit = dynamic_cast<TextEdit*>(widget)) {
    return edit->handleEvent(event);
  }

  if (auto* label = dynamic_cast<MultiLineLabel*>(widget)) {
    return label->handleEvent(event);
  }

  return false;
}

bool routeFieldEdit(Widget* widget, const render::InputEvent& event) {
  if (auto* spin = dynamic_cast<SpinBox*>(widget)) {
    return spin->handleEvent(event);
  }

  if (auto* spin = dynamic_cast<DoubleSpinBox*>(widget)) {
    return spin->handleEvent(event);
  }

  if (auto* combo = dynamic_cast<ComboBox*>(widget)) {
    return combo->handleEvent(event);
  }

  return false;
}
} // namespace

void FocusChain::select(Widget* next) {
  auto visit = [&](auto&& self, Widget* w) -> void {
    if (w != next && w->isFocused()) {
      routeMultiline(w, {.type = render::InputEventType::FocusLost});
      routeFieldEdit(w, {.type = render::InputEventType::FocusLost});
      if (auto* line = dynamic_cast<LineEdit*>(w)) {
        line->deselect();
      }
    }

    w->setFocused(w == next);
    for (auto& child : w->children()) {
      if (auto* widget = dynamic_cast<Widget*>(child.get())) {
        self(self, widget);
      }
    }
  };

  visit(visit, &m_root);
  if (!next) {
    return;
  }

  for (auto* p = next->parentWidget(); p; p = p->parentWidget()) {
    if (auto* scroll = dynamic_cast<ScrollArea*>(p)) {
      const auto item = next->geometry();
      const auto view = scroll->geometry();
      float dy = util::min(0.f, item.y - view.y) + util::max(0.f, item.bottom() - view.bottom());
      scroll->setScrollOffsetY(scroll->scrollOffsetY() + dy);
    }
  }
}

bool FocusChain::dispatch(render::Renderer* renderer, const render::InputEvent& event) {
  using enum render::InputEventType;
  auto key = event.type;
  if (key != MouseDown && key != MouseWheel && routeFieldEdit(current(), event)) {
    return true;
  }

  if (key == KeyEscape) {
    if (auto* area = dynamic_cast<ScrollArea*>(current()); area != nullptr && area->isPressed()) {
      return area->handleScrollBarEvent(event);
    }

    return false;
  }

  if (key == MouseMove || key == MouseLeave || key == MouseWheel || key == FocusLost || key == MouseUp) {
    bool handled = false;
    auto items = controls();
    for (auto* item : items | std::views::reverse) {
      // Descendants get the wheel first. At either end of a nested area,
      // let the next scrollable ancestor consume the same wheel step.
      if (auto* area = dynamic_cast<ScrollArea*>(item)) {
        if (key == MouseWheel) {
          if (area->handleWheel(event.y)) {
            return true;
          }
        } else {
          const bool captured = area->isPressed();
          handled |= area->handleScrollBarEvent(event) && captured;
        }

        continue;
      }

      handled |= routeMultiline(item, event);
      if (handled && key == MouseWheel) {
        return true;
      }

      if (key == MouseUp) {
        continue;
      }

      if (key == FocusLost && item->isFocused()) {
        if (auto* field = dynamic_cast<LineEdit*>(item)) {
          field->handleEvent(event);
        } else if (auto* script = dynamic_cast<ScriptEditor*>(item)) {
          script->handleEvent(event);
        }
      }

      const auto route = [&](auto* spin) {
        if (!spin) {
          return false;
        }

        // Wheel events contain deltas. The last pointer motion identifies the target.
        if (key == MouseWheel) {
          return spin->isHovered() && spin->handleWheel(event.y, util::rectCenter(spin->geometry()));
        }

        if (key == MouseMove) {
          spin->handleMouseMove({event.x, event.y});
        } else {
          spin->setHovered(false);
        }

        return false;
      };

      if (route(dynamic_cast<SpinBox*>(item)) || route(dynamic_cast<DoubleSpinBox*>(item))) {
        return true;
      }
    }

    return handled;
  }

  if (key != MouseDown && key != KeyTab && routeMultiline(current(), event)) {
    return true;
  }

  if (key == KeyInput && (event.matches(Key::PageDown) || event.matches(Key::PageUp))) {
    auto* focused = current();
    if (auto* tree = dynamic_cast<TreeView*>(focused)) {
      return tree->handleEvent(event);
    }

    auto* table = dynamic_cast<TableView*>(focused);
    return table != nullptr && pageTable(*table, event.key == Key::PageDown);
  }

  const bool editing = key == KeyUndo || key == KeyRedo || key == KeySelectAll || key == TextInput || key == KeyBackspace || key == KeyDelete || key == KeyCopy || key == KeyCut || key == KeyPaste;
  if (!editing && key != MouseDown && key != KeyTab && key != KeyLeft && key != KeyRight && key != KeyUp && key != KeyDown && key != KeySpace && key != KeyEnter && key != KeyHome && key != KeyEnd) {
    return false;
  }

  auto items = key == KeyTab ? tabStops() : controls();
  if (items.empty()) {
    return false;
  }

  if (key == MouseDown) {
    for (auto* item : items | std::views::reverse) {
      if (auto* area = dynamic_cast<ScrollArea*>(item); area != nullptr && area->handleScrollBarEvent(event)) {
        select(area);
        return true;
      }
    }

    Widget* hit = nullptr;
    for (auto* w : items) {
      if (dynamic_cast<ScrollArea*>(w) != nullptr || !w->geometry().contains({.x = event.x, .y = event.y})) {
        continue;
      }

      bool visible = true;
      for (auto* p = w->parentWidget(); p; p = p->parentWidget()) {
        if (auto* scroll = dynamic_cast<ScrollArea*>(p); scroll && !scroll->geometry().contains({event.x, event.y})) {
          visible = false;
        }
      }

      if (visible) {
        hit = w;
      }
    }

    if (!hit) {
      const auto buddy = [&](auto&& self, Widget& parent) -> uint64_t {
        if (!parent.isVisible() || !parent.isEnabled()) {
          return 0;
        }

        if (const auto* label = dynamic_cast<Label*>(&parent); label && label->geometry().contains({event.x, event.y})) {
          return label->buddyId();
        }

        for (const auto& child : parent.children()) {
          if (auto* widget = dynamic_cast<Widget*>(child.get())) {
            if (const auto id = self(self, *widget)) {
              return id;
            }
          }
        }

        return 0;
      };

      if (const auto id = buddy(buddy, m_root)) {
        const auto it = std::ranges::find(items, id, &Widget::objectId);
        if (it != items.end()) {
          select(*it);
          return true;
        }
      }
    }

    select(hit);
    if (routeMultiline(hit, event) || routeFieldEdit(hit, event)) {
      return true;
    }

    if (auto* line = dynamic_cast<LineEdit*>(hit)) {
      line->handleEvent(event);
    } else if (auto* script = dynamic_cast<ScriptEditor*>(hit)) {
      script->handleEvent(event);
    }

    return false;
  }

  auto it = std::ranges::find_if(items, [](auto* w) {
    return w->isFocused();
  });

  if (key == KeyTab) {
    const auto n = items.size();
    auto pos = it == items.end() ? (event.shift ? 0 : n - 1) : size_t(it - items.begin());
    select(items[(pos + (event.shift ? n - 1 : 1)) % n]);
    return true;
  }

  if (it == items.end()) {
    return false;
  }

  auto* w = *it;
  if (auto* area = dynamic_cast<ScrollArea*>(w)) {
    return area->handleScrollBarEvent(event);
  }

  if (auto* field = dynamic_cast<LineEdit*>(w)) {
    return field->handleEvent(event);
  }

  if (auto* script = dynamic_cast<ScriptEditor*>(w)) {
    return script->handleEvent(event);
  }

  if (auto* tabs = dynamic_cast<TabWidget*>(w)) {
    return tabs->handleEvent(event);
  }

  if (editing) {
    auto* table = dynamic_cast<TableView*>(w);
    return key == KeySelectAll && table && table->selectAll();
  }

  if (auto* tree = dynamic_cast<TreeView*>(w)) {
    return tree->handleEvent(event);
  }

  if (key == KeySpace || key == KeyEnter) {
    if (auto* button = dynamic_cast<AbstractButton*>(w)) {
      button->click();
    } else if (auto* combo = dynamic_cast<ComboBox*>(w)) {
      if (!renderer) {
        return false;
      }

      combo->showPopup(*renderer);
    } else {
      return false;
    }

    return true;
  }

  int step = key == KeyLeft || key == KeyDown ? -1 : 1;
  const auto adjust = [&](auto& spin) {
    if (key == KeyHome) {
      spin.setValue(spin.minimum());
    } else if (key == KeyEnd) {
      spin.setValue(spin.maximum());
    } else {
      step > 0 ? spin.stepUp() : spin.stepDown();
    }
  };

  auto index = [&](int start, int count) {
    return key == KeyHome ? 0 : key == KeyEnd ? count - 1 : util::clamp(start + step, 0, util::max(0, count - 1));
  };

  if (auto* slider = dynamic_cast<AbstractSlider*>(w)) {
    const bool mirrored = dynamic_cast<Slider*>(w) != nullptr && w->isRightToLeft() && (key == KeyLeft || key == KeyRight);
    const bool verticalScroll = dynamic_cast<ScrollBar*>(w) != nullptr && (key == KeyDown || key == KeyUp);
    if (mirrored || verticalScroll) {
      step = -step;
    }

    slider->setValue(key == KeyHome ? slider->minimum() : key == KeyEnd ? slider->maximum() : slider->value() + step * slider->singleStep());
  } else if (auto* combo = dynamic_cast<ComboBox*>(w)) {
    if (key == KeyDown || key == KeyUp) {
      step = -step;
    }

    combo->setCurrentIndex(index(combo->currentIndex(), int(combo->items().size())));
  } else if (auto* table = dynamic_cast<TableView*>(w)) {
    if (key == KeyDown || key == KeyUp) {
      step = -step;
    }

    if (key == KeyEnd) {
      step = -1;
    }

    int row = index(table->selectedRow(), table->rowCount());
    while (row >= 0 && row < table->rowCount() && !table->isRowEnabled(row)) {
      row += step;
    }

    if (table->isRowEnabled(row)) {
      table->setSelectedRow(row);
    }
  } else if (auto* radio = dynamic_cast<RadioButton*>(w)) {
    if (key == KeyDown || key == KeyUp) {
      step = -step;
    }

    std::erase_if(items, [&](Widget* item) {
      return !dynamic_cast<RadioButton*>(item) || item->parentWidget() != radio->parentWidget();
    });

    auto pos = std::ranges::find(items, w) - items.begin();
    auto* next = static_cast<RadioButton*>(items[index(int(pos), int(items.size()))]);
    select(next);
    next->click();
  } else if (auto* spin = dynamic_cast<SpinBox*>(w)) {
    adjust(*spin);
  } else if (auto* spin = dynamic_cast<DoubleSpinBox*>(w)) {
    adjust(*spin);
  } else {
    return false;
  }

  return true;
}
} // namespace glacier

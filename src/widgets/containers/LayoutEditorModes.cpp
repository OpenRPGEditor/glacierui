#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include "widgets/containers/LayoutSelectionPriv.hpp"
#include <nlohmann/json.hpp>
#include <unordered_map>

namespace glacier {
namespace {
using Json = nlohmann::ordered_json;

std::vector<Widget*> labels(Widget& root) {
  std::vector<Widget*> result;
  const auto visit = [&](auto&& self, Widget& item) -> void {
    if (!item.isVisible()) {
      return;
    }

    if (dynamic_cast<Label*>(&item)) {
      result.push_back(&item);
    }

    for (const auto& child : layoutSelection::layoutChildren(item)) {
      if (auto* widget = dynamic_cast<Widget*>(child.get())) {
        self(self, *widget);
      }
    }
  };

  visit(visit, root);
  return result;
}

Rect numberBadge(const JsonLayout& form, const Widget& control) {
  const auto r = control.geometry();
  const auto area = form.contentsRect();
  Rect badge{r.x - 40, r.y + (r.height - 24) / 2, 34, 24};
  if (badge.x < area.x || form.widgetAt(util::rectCenter(badge))) {
    badge.x = util::clamp(r.x, area.x, util::max(area.x, area.right() - badge.width));
    badge.y = util::max(area.y, r.y - 26);
  }

  return badge;
}
} // namespace

void LayoutEditor::assignTab(Widget& target, bool toggle) {
  auto root = Json::parse(source(), nullptr, false);
  if (root.is_discarded()) {
    return;
  }

  auto stops = FocusChain(*m_preview).tabStops();
  const bool skipped = !target.tabStop().value_or(true);
  std::erase(stops, &target);
  const auto next = util::min(m_nextTab, stops.size());
  if (!toggle) {
    stops.insert(stops.begin() + next, &target);
  }

  std::unordered_map<Widget*, int> order;
  for (size_t i = 0; i < stops.size(); ++i) {
    order.emplace(stops[i], int(i + 1));
  }

  // Resolve by object identity in the source tree so unnamed and nested
  // controls need no generated IDs. Commit the whole permutation in one edit.
  bool found = false;
  const auto visit = [&](auto&& self, Json& node, Widget& widget) -> void {
    if (node.is_object()) {
      if (&widget == &target) {
        found = true;
        if (toggle && !skipped) {
          node["tabStop"] = false;
          node.erase("tabIndex");
        } else if (skipped) {
          node.erase("tabStop");
        }
      }

      if (!toggle) {
        if (const auto it = order.find(&widget); it != order.end()) {
          node["tabIndex"] = it->second;
        }
      }
    }

    if (!node.is_array() && !node.contains("children")) {
      return;
    }

    auto& children = node.is_array() ? node : node["children"];
    for (size_t i = 0; i < children.size(); ++i) {
      if (auto* child = layoutSelection::layoutChild(widget, i)) {
        self(self, children[i], *child);
      }
    }
  };

  visit(visit, root, *m_preview->rootWidget());
  if (!found) {
    return;
  }

  m_source->setText(root.dump(2));
  m_nextTab = toggle || next + 1 >= stops.size() ? 0 : next + 1;
}

bool LayoutEditor::focusEditEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  const bool tab = m_mode == Mode::TabOrder;
  const Vec2 point{event.x, event.y};
  if (event.type == FocusLost || event.type == KeyEscape) {
    m_focusCursor = nullptr;
    m_wire = {};
    m_nextTab = 0;
    return event.type == KeyEscape && !m_source->isFocused();
  }

  if (event.type == MouseMove) {
    if (!m_wire.source) {
      return false;
    }

    m_wire.point = point;
    return true;
  }

  const bool pointer = event.type == MouseDown || event.type == MouseUp;
  const bool advance = event.type == KeyTab || event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd;
  const bool choose = event.type == KeyEnter || event.type == KeySpace;
  if (!pointer && ((!advance && !choose) || m_source->isFocused())) {
    return false;
  }

  if (pointer && !m_preview->geometry().contains(point)) {
    if (event.type == MouseUp) {
      m_wire = {};
    }

    return false;
  }

  auto candidates = tab || m_wire.source ? FocusChain(*m_preview).controls() : labels(*m_preview);
  if (m_wire.source) {
    std::erase(candidates, m_wire.source);
  }

  if (candidates.empty()) {
    return false;
  }

  if (pointer) {
    m_source->setFocused(false);
    if (event.type == MouseUp && (tab || !m_wire.source)) {
      return true;
    }

    auto* hit = connectionTarget(point);
    if (tab) {
      const auto badge = std::ranges::find_if(candidates, [&](const auto* control) {
        return numberBadge(*m_preview, *control).contains(point);
      });

      if (badge != candidates.end()) {
        hit = *badge;
      }
    }

    if (!std::ranges::contains(candidates, hit)) {
      if (hit != m_wire.source) {
        m_wire = {};
      }

      return true;
    }

    if (event.button != 1 && !(tab && event.button == 3)) {
      return false;
    }

    m_focusCursor = hit;
  } else if (advance || !m_focusCursor) {
    const bool backwards = event.type == KeyUp || event.type == KeyLeft || (event.type == KeyTab && event.shift);
    const auto current = std::ranges::find(candidates, m_focusCursor);
    const size_t count = candidates.size();
    size_t i = current == candidates.end() ? (backwards ? count - 1 : 0) : (size_t(current - candidates.begin()) + (backwards ? count - 1 : 1)) % count;
    if (event.type == KeyHome || event.type == KeyEnd) {
      i = event.type == KeyHome ? 0 : count - 1;
    }

    m_focusCursor = candidates[i];
    if (m_wire.source) {
      m_wire.point = util::rectCenter(m_focusCursor->geometry());
    }

    if (advance) {
      return true;
    }
  }

  if (tab) {
    assignTab(*m_focusCursor, event.type == KeySpace || event.button == 3);
  } else if (!m_wire.source) {
    m_wire.source = m_focusCursor;
    m_wire.point = util::rectCenter(m_focusCursor->geometry());
    m_focusCursor = nullptr;
  } else {
    m_wire.target = m_focusCursor;
    toggleConnection({}, "buddy");
    m_wire = {};
  }

  return true;
}

void LayoutEditor::paintFocusEdit(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  if (m_mode == Mode::TabOrder) {
    const auto stops = FocusChain(*m_preview).tabStops();
    const auto badge = [&](const Widget& widget, std::string text, bool assigned) {
      const auto bounds = numberBadge(*m_preview, widget);
      renderer.drawRect(bounds, assigned ? p.accent : p.surface, p.accent, 9);
      renderer.drawCenteredText(bounds, text, assigned ? p.accentText : p.textPrimary);
    };

    for (size_t i = 0; i < stops.size(); ++i) {
      badge(*stops[i], std::to_string(i + 1), i < m_nextTab);
    }

    for (auto* widget : FocusChain(*m_preview).controls()) {
      if (!widget->tabStop().value_or(true)) {
        badge(*widget, "–", false);
      }
    }
  }

  const auto* selected = m_focusCursor ? m_focusCursor : m_wire.source;
  if (selected) {
    renderer.drawRectBorder(selected->geometry(), p.accent, 5, 2);
  }
}
} // namespace glacier

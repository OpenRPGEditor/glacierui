#pragma once

#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <span>
#include <vector>

namespace glacier::layoutSelection {
// HeaderedGroupBox owns a toggle before its declared children. It has no
// independent JSON node, even when the group is checkable.
inline auto layoutChildren(const Widget& root) noexcept {
  const auto children = std::span(root.children());
  return dynamic_cast<const HeaderedGroupBox*>(&root) != nullptr ? children.subspan(1) : children;
}

inline Widget* layoutChild(const Widget& root, std::size_t index) noexcept {
  const auto children = layoutChildren(root);
  if (index >= children.size()) {
    return nullptr;
  }

  return dynamic_cast<Widget*>(children.subspan(index).front().get());
}

inline const Widget* selectedWidget(const JsonLayout& layout, int index, std::span<const std::size_t> nested) {
  const auto* widget = layout.childAt(index);
  for (const auto child : nested) {
    if (widget == nullptr) {
      return nullptr;
    }

    widget = layoutChild(*widget, child);
  }

  return widget;
}

// The inspector and file editing actions use the same indices, including
// the implicit first child of single-control documents.
inline nlohmann::ordered_json* selectedNode(nlohmann::ordered_json& document, const std::vector<std::size_t>& path) {
  auto* node = &document;
  for (const auto index : path) {
    if (node->contains("children")) {
      node = &node->at("children");
    }

    if (!node->is_array()) {
      return node == &document && path.size() == 1 && index == 0 ? node : nullptr;
    }

    if (index >= node->size()) {
      return nullptr;
    }

    node = &node->at(index);
  }

  return path.empty() ? nullptr : node;
}
} // namespace glacier::layoutSelection

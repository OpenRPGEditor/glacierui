#ifndef GLACIER_LAYOUT_SELECTION_PRIV_HPP
#define GLACIER_LAYOUT_SELECTION_PRIV_HPP

#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace glacier::layoutSelection {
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

#endif

#include "glacier/widgets/containers/LayoutDefinition.hpp"

#if GLACIER_DEV_LAYOUTS
#include "LayoutDecoder.hpp"
#include "LayoutFields.hpp"

#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <type_traits>

namespace glacier {
namespace {
// Keep layout numbers at their original precision so 0.1f prints as 0.1.
using Json = nlohmann::basic_json<nlohmann::ordered_map, std::vector, std::string, bool, std::int64_t, std::uint64_t, float>;

bool writeNode(Json& out, const LayoutNode& node, unsigned depth, std::size_t& count, bool shorthand) {
  if (depth > layout_detail::MaxDepth || ++count > layout_detail::MaxWidgets || !layout_detail::validProperties(node) || (!node.baseClass.empty() && node.type.empty()) ||
      (node.columns && node.type != "Grid" && node.baseClass != "Grid") || (node.dialStyle && node.type != "Dial" && node.baseClass != "Dial") ||
      (!node.children.empty() && !layout_detail::isContainer(node)))
    return false;

  out = Json::object();
  layout_detail::visitFields(node, [&]<class T>(std::string_view key, const T& value) {
    if constexpr (std::is_same_v<T, float>) {
      if (key == "minimum")
        key = "min";
      if (key == "maximum")
        key = "max";
      // Prefer integers for pixel coordinates, sizes and whole steps.
      if (std::trunc(value) == value && double(value) >= std::numeric_limits<int>::min() && double(value) <= std::numeric_limits<int>::max())
        out[key] = static_cast<int>(value);
      else
        out[key] = value;
    } else
      out[key] = value;
  });
  if (shorthand && out.size() == 1 && node.text) {
    out = *node.text;
    return true;
  }
  if (!node.children.empty()) {
    Json children = Json::array();
    for (const auto& child : node.children) {
      Json item;
      if (!writeNode(item, child, depth + 1, count, true))
        return false;
      children.push_back(std::move(item));
    }
    if (shorthand && out.empty())
      out = std::move(children);
    else
      out["children"] = std::move(children);
  }
  return true;
}
} // namespace

std::string LayoutDefinition::toJson() const {
  Json result;
  std::size_t count{};
  if (!writeNode(result, root, 0, count, connections.empty()))
    return {};
  if (!connections.empty()) {
    auto& wires = result["connections"] = Json::array();
    for (const auto& connection : connections) {
      auto wire = Json::array({connection.sender, connection.signal, connection.receiver, connection.slot});
      if (connection.value)
        wire.push_back(*connection.value);
      wires.push_back(std::move(wire));
    }
  }
  return result.dump(2, ' ', false, Json::error_handler_t::replace);
}
} // namespace glacier
#endif

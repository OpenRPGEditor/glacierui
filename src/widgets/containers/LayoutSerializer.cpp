#include "glacier/widgets/containers/LayoutDefinition.hpp"

#if GLACIER_DEV_LAYOUTS
#include "LayoutDecoder.hpp"
#include "LayoutFields.hpp"

#include <charconv>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <type_traits>
#include <utility>

namespace glacier {
namespace {
using Json = nlohmann::ordered_json;

// Convert the shortest decimal form of the layout's float to the double
// used by ordered_json. Direct promotion would print 0.1f as 0.10000000149…
double layoutNumber(float value) {
  char text[48];
  const auto [end, error] = std::to_chars(text, text + sizeof(text), value);
  double result{};
  if (error == std::errc{} && std::from_chars(text, end, result).ec == std::errc{}) {
    return result;
  }

  return value;
}

bool writeNode(Json& out, const LayoutNode& node, unsigned depth, std::size_t& count, bool shorthand) {
  if (depth > layout_detail::gkMaxDepth || ++count > layout_detail::gkMaxWidgets || !layout_detail::validProperties(node) || (!node.baseClass.empty() && node.type.empty()) ||
      (node.columns && node.type != "Grid" && node.baseClass != "Grid") || (node.dialStyle && node.type != "Dial" && node.baseClass != "Dial") ||
      (!node.children.empty() && !layout_detail::isContainer(node))) {
    return false;
  }

  out = Json::object();
  if (!node.properties.empty()) {
    auto properties = Json::parse(node.properties, nullptr, false);
    if (node.type != "TabWidget" || !layout_detail::validTabProperties(properties)) {
      return false;
    }

    out.emplace("properties", std::move(properties));
  }

  layout_detail::visitFields(node, [&]<class T>(std::string_view key, const T& value) {
    if (key == "properties") {
      return;
    }

    if constexpr (std::is_same_v<T, float>) {
      if (key == "minimum") {
        key = "min";
      }

      if (key == "maximum") {
        key = "max";
      }

      // Prefer integers for pixel coordinates, sizes and whole steps.
      if (std::trunc(value) == value && double(value) >= std::numeric_limits<int>::min() && double(value) <= std::numeric_limits<int>::max()) {
        out[key] = static_cast<int>(value);
      } else {
        out[key] = layoutNumber(value);
      }
    } else {
      out[key] = value;
    }
  });

  if (shorthand && out.size() == 1 && node.text) {
    out = *node.text;
    return true;
  }

  if (!node.children.empty()) {
    Json children = Json::array();
    for (const auto& child : node.children) {
      Json item;
      if (!writeNode(item, child, depth + 1, count, true)) {
        return false;
      }

      children.push_back(std::move(item));
    }

    if (shorthand && out.empty()) {
      out = std::move(children);
    } else {
      out["children"] = std::move(children);
    }
  }

  return true;
}
} // namespace

std::string LayoutDefinition::toJson() const {
  Json result;
  std::size_t count{};
  if (!writeNode(result, root, 0, count, connections.empty())) {
    return {};
  }

  if (!connections.empty()) {
    auto& wires = result["connections"] = Json::array();
    for (const auto& connection : connections) {
      auto wire = Json::array({connection.sender, connection.signal, connection.receiver, connection.slot});
      if (connection.value) {
        wire.push_back(*connection.value);
      }

      wires.push_back(std::move(wire));
    }
  }

  return result.dump(2, ' ', false, Json::error_handler_t::replace);
}
} // namespace glacier
#endif

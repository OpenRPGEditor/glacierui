#pragma once

#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/input/DialStyle.hpp"

#include "LayoutTextPriv.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace glacier {
namespace layout_detail {
using Json = nlohmann::ordered_json;

inline constexpr unsigned gkMaxDepth = 32;
inline constexpr std::size_t gkMaxWidgets = 4096;

inline bool isContainerType(std::string_view type) {
  return type == "Canvas" || type == "VBox" || type == "Grid" || type == "HBox" || type == "GroupBox" || type == "HeaderedGroupBox";
}

inline bool isContainer(const LayoutNode& node) {
  return (node.type.empty() && !node.text) || isContainerType(node.type) || isContainerType(node.baseClass);
}

inline bool validFields(const LayoutNode& node) {
  if (node.dialStyle && !dialStyleFromName(*node.dialStyle)) {
    return false;
  }

  if (node.horizontalTextAlignment && *node.horizontalTextAlignment != "left" && *node.horizontalTextAlignment != "center" && *node.horizontalTextAlignment != "right") {
    return false;
  }

  if (node.verticalTextAlignment && *node.verticalTextAlignment != "top" && *node.verticalTextAlignment != "center" && *node.verticalTextAlignment != "bottom") {
    return false;
  }

  if (node.checkState &&
      (node.checked || (*node.checkState != "checked" && *node.checkState != "unchecked" && *node.checkState != "partial") || (*node.checkState == "partial" && node.tristate == false))) {
    return false;
  }

  const auto inRange = [](auto field, int lower, int upper) {
    return !field || (*field >= lower && *field <= upper);
  };

  return inRange(node.columns, 1, 10000) && inRange(node.tabIndex, 0, 10000) && inRange(node.stretch, 0, 10000) && inRange(node.x, -100000, 100000) && inRange(node.y, -100000, 100000) &&
         inRange(node.width, 0, 100000) && inRange(node.height, 0, 100000) && inRange(node.spacing, 0, 100000) && inRange(node.padding, 0, 100000) && std::isfinite(node.minimum) &&
         std::isfinite(node.maximum) && std::isfinite(node.step) && (!node.value || std::isfinite(*node.value));
}

inline bool validText(const LayoutNode& node) {
  return !node.textFromFile || (node.text && layoutText::validTextPath(*node.text));
}

inline bool validProperties(const LayoutNode& node) {
  return validFields(node) && validText(node);
}

inline bool validTabProperties(const Json& properties) {
  if (!properties.is_object() || (properties.contains("pages") && properties.contains("tabs"))) {
    return false;
  }

  const auto validButtons = [](const Json& buttons) {
    return buttons.is_object() && std::ranges::all_of(buttons.items(), [](const auto& item) {
             return (item.key() == "leading" || item.key() == "trailing") && item.value().is_string();
           });
  };

  const auto names = properties.find(properties.contains("pages") ? "pages" : "tabs");
  for (const auto& [name, value] : properties.items()) {
    if (name == "tabs" || name == "pages") {
      if (!value.is_object() || value.empty() || value.size() > gkMaxWidgets) {
        return false;
      }

      for (const auto& [key, label] : value.items()) {
        if (key.empty() || !label.is_string()) {
          return false;
        }
      }
    } else if (name == "barButtons") {
      if (!validButtons(value)) {
        return false;
      }
    } else if (name == "tabButtons") {
      if (!value.is_object() || names == properties.end()) {
        return false;
      }

      for (const auto& [key, buttons] : value.items()) {
        if (!names->contains(key) || !validButtons(buttons)) {
          return false;
        }
      }
    } else if (name == "visibleOn") {
      if (!value.is_object() || names == properties.end() || value.size() > gkMaxWidgets) {
        return false;
      }

      for (const auto& [target, keys] : value.items()) {
        if (target.empty() || !keys.is_array() || keys.empty() || keys.size() > gkMaxWidgets || !std::ranges::all_of(keys, [&](const Json& key) {
              return key.is_string() && names->contains(key.get_ref<const std::string&>());
            })) {
          return false;
        }
      }
    } else if (!value.is_boolean() || (name != "scrollButtons" && name != "mouseNavigation" && name != "movable" && name != "closable" && name != "addButton")) {
      return false;
    }
  }

  return true;
}

inline bool readProperty(LayoutNode& node, std::string_view key, const Json& value) {
  if (key == "properties" && validTabProperties(value)) {
    node.properties = value.dump();
    return true;
  }

  if (value.is_string()) {
    const auto& text = value.get_ref<const std::string&>();
    if (key == "type") {
      node.type = text;
    } else if (key == "baseClass" && !text.empty()) {
      node.baseClass = text;
    } else if (key == "id") {
      node.id = text;
    } else if (key == "text") {
      node.text = text;
    } else if (key == "horizontalTextAlignment") {
      node.horizontalTextAlignment = text;
    } else if (key == "verticalTextAlignment") {
      node.verticalTextAlignment = text;
    } else if (key == "checkState") {
      node.checkState = text;
    } else if (key == "dialStyle") {
      node.dialStyle = text;
    } else if (key == "action") {
      node.action = text;
    } else if (key == "placeholder") {
      node.placeholder = text;
    } else if (key == "toolTip") {
      node.toolTip = text;
    } else if (key == "buddy") {
      node.buddy = text;
    } else if (key == "styleSheet") {
      node.styleSheet = text;
    } else {
      return false;
    }
  } else if (value.is_boolean()) {
    const bool flag = value.get<bool>();
    if (key == "wordWrap") {
      node.wordWrap = flag;
    } else if (key == "scrollable") {
      node.scrollable = flag;
    } else if (key == "readOnly") {
      node.readOnly = flag;
    } else if (key == "textFromFile") {
      node.textFromFile = flag;
    } else if (key == "translatable") {
      node.translatable = flag;
    } else if (key == "checked") {
      node.checked = flag;
    } else if (key == "tristate") {
      node.tristate = flag;
    } else if (key == "enabled") {
      node.enabled = flag;
    } else if (key == "visible") {
      node.visible = flag;
    } else if (key == "developerOnly") {
      node.developerOnly = flag;
    } else if (key == "tabStop") {
      node.tabStop = flag;
    } else {
      return false;
    }
  } else if (value.is_number()) {
    if (key == "columns" || key == "stretch" || key == "tabIndex") {
      if (!value.is_number_integer() || value < 0 || value > 10000) {
        return false;
      }

      (key == "columns" ? node.columns : key == "stretch" ? node.stretch : node.tabIndex) = value.get<int>();
      return true;
    }

    const auto number = value.get<float>();
    if (key == "x") {
      node.x = number;
    } else if (key == "y") {
      node.y = number;
    } else if (key == "width") {
      node.width = number;
    } else if (key == "height") {
      node.height = number;
    } else if (key == "spacing") {
      node.spacing = number;
    } else if (key == "padding") {
      node.padding = number;
    } else if (key == "min") {
      node.minimum = number;
    } else if (key == "max") {
      node.maximum = number;
    } else if (key == "step") {
      node.step = number;
    } else if (key == "value") {
      node.value = number;
    } else {
      return false;
    }
  } else {
    return false;
  }

  return true;
}

// Keep the standalone compiler independent of the runtime catalog.
using Translator = std::string (*)(std::string_view);

template <typename... Args>
std::string layoutMessage(Translator translate, std::string_view message, Args&&... args) {
  if (translate) {
    return std::vformat(translate(message), std::make_format_args(args...));
  }

  return std::vformat(message, std::make_format_args(args...));
}

inline bool readNode(const Json& source, LayoutNode& node, std::string_view path, unsigned depth, std::size_t& count, std::string& error, Translator translate) {
  if (depth > gkMaxDepth || ++count > gkMaxWidgets) {
    error = layout_detail::layoutMessage(translate, "{} exceeds the layout depth or widget limit", path);
    return false;
  }

  if (source.is_string()) {
    node.text = source.get<std::string>();
    return true;
  }

  const Json* children = nullptr;
  if (source.is_array()) {
    children = &source;
  } else if (source.is_object()) {
    for (const auto& [key, value] : source.items()) {
      if (depth == 0 && key == "sourceHeader" && value.is_string()) {
        continue;
      }

      if (depth == 0 && key == "connections" && value.is_array()) {
        continue;
      }

      if (key == "children" && value.is_array()) {
        children = &value;
        continue;
      }

      if (!readProperty(node, key, value) || !validFields(node)) {
        error = layout_detail::layoutMessage(translate, "Unknown or invalid property {}.{}", path, key);
        return false;
      }
    }
  } else {
    error = layout_detail::layoutMessage(translate, "{} must be a widget, a layout or a label", path);
    return false;
  }

  // JSON property order is arbitrary. Validate the flag and path together.
  if (!validText(node)) {
    error = layout_detail::layoutMessage(translate, "{}.textFromFile requires a resource or relative text path", path);
    return false;
  }

  if (!node.properties.empty() && node.type != "TabWidget") {
    error = layout_detail::layoutMessage(translate, "{}.properties requires a TabWidget", path);
    return false;
  }

  if (!node.baseClass.empty() && node.type.empty()) {
    error = layout_detail::layoutMessage(translate, "{}.baseClass requires a widget type", path);
    return false;
  }

  if (node.dialStyle && node.type != "Dial" && node.baseClass != "Dial") {
    error = layout_detail::layoutMessage(translate, "{}.dialStyle requires a Dial", path);
    return false;
  }

  if (node.columns && node.type != "Grid" && node.baseClass != "Grid") {
    error = layout_detail::layoutMessage(translate, "{}.columns requires a Grid", path);
    return false;
  }

  if (!children) {
    return true;
  }

  if (!isContainer(node)) {
    error = layout_detail::layoutMessage(translate, "{} cannot contain children", path);
    return false;
  }

  for (std::size_t i = 0; i < children->size(); ++i) {
    const auto childPath = std::format("{}{}[{}]", path, source.is_array() ? "" : ".children", i);
    if (!readNode((*children)[i], node.children.emplace_back(), childPath, depth + 1, count, error, translate)) {
      return false;
    }
  }

  return true;
}
} // namespace layout_detail

// Shared by the runtime loader and guic. Widget types are resolved by the
// destination factory so generated forms can use plugin controls.
inline bool decodeLayout(const nlohmann::ordered_json& document, LayoutDefinition& definition, std::string& error, layout_detail::Translator translate = nullptr) {
  LayoutDefinition result;
  std::size_t count = 0;
  if (!layout_detail::readNode(document, result.root, "$", 0, count, error, translate)) {
    return false;
  }

  if (document.contains("connections")) {
    for (const auto& [index, link] : document["connections"].items()) {
      if (!link.is_array() || link.size() < 4 || link.size() > 5 || !link[0].is_string() || !link[1].is_string() || !link[2].is_string() || !link[3].is_string()) {
        error = layout_detail::layoutMessage(translate, "Expected [sender, signal, receiver, slot] at connections[{}]", index);
        return false;
      }

      LayoutConnection connection{link[0].get<std::string>(), link[1].get<std::string>(), link[2].get<std::string>(), link[3].get<std::string>()};
      if (link.size() == 5) {
        const auto& value = link[4];
        if (!value.is_string() && !value.is_boolean() && !value.is_number()) {
          error = layout_detail::layoutMessage(translate, "Expected a string, number or boolean argument at connections[{}]", index);
          return false;
        }

        connection.value = value.is_string() ? value.get<std::string>() : value.dump();
      }

      result.connections.push_back(std::move(connection));
    }
  }

  definition = std::move(result);
  return true;
}
} // namespace glacier

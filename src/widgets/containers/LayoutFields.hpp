#pragma once

#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include <string_view>

namespace glacier::layout_detail {
// guic and the reverse serializer must agree about defaults and explicit overrides.
inline void visitFields(const LayoutNode& node, const auto& field) {
  if (!node.type.empty()) {
    field("type", node.type);
  }

  if (!node.baseClass.empty()) {
    field("baseClass", node.baseClass);
  }

  if (!node.id.empty()) {
    field("id", node.id);
  }

  if (!node.properties.empty()) {
    field("properties", node.properties);
  }

  const auto optional = [&]<class T>(std::string_view name, const std::optional<T>& value) {
    if (value) {
      field(name, *value);
    }
  };

  optional("text", node.text);
  if (node.textFromFile) {
    field("textFromFile", true);
  }

  if (node.translatable) {
    field("translatable", node.translatable);
  }

  optional("horizontalTextAlignment", node.horizontalTextAlignment);
  optional("verticalTextAlignment", node.verticalTextAlignment);
  if (!node.action.empty()) {
    field("action", node.action);
  }

  if (!node.placeholder.empty()) {
    field("placeholder", node.placeholder);
  }

  if (!node.toolTip.empty()) {
    field("toolTip", node.toolTip);
  }

  optional("buddy", node.buddy);
  optional("styleSheet", node.styleSheet);
  const LayoutNode defaults;
  if (node.readOnly != defaults.readOnly) {
    field("readOnly", node.readOnly);
  }

  if (node.wordWrap != defaults.wordWrap) {
    field("wordWrap", node.wordWrap);
  }

  if (node.scrollable != defaults.scrollable) {
    field("scrollable", node.scrollable);
  }

  optional("checked", node.checked);
  optional("tristate", node.tristate);
  optional("checkState", node.checkState);
  optional("dialStyle", node.dialStyle);
  if (node.enabled != defaults.enabled) {
    field("enabled", node.enabled);
  }

  if (node.visible != defaults.visible) {
    field("visible", node.visible);
  }

  if (node.developerOnly) {
    field("developerOnly", node.developerOnly);
  }

  optional("tabStop", node.tabStop);
  optional("tabIndex", node.tabIndex);
  optional("stretch", node.stretch);
  optional("columns", node.columns);
  optional("x", node.x);
  optional("y", node.y);
  optional("width", node.width);
  optional("height", node.height);
  optional("spacing", node.spacing);
  optional("padding", node.padding);
  if (node.minimum != defaults.minimum) {
    field("minimum", node.minimum);
  }

  if (node.maximum != defaults.maximum) {
    field("maximum", node.maximum);
  }

  if (node.step != defaults.step) {
    field("step", node.step);
  }

  optional("value", node.value);
}
} // namespace glacier::layout_detail

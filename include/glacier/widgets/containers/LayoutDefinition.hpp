#pragma once

#include <optional>
#include <string>
#include <vector>

namespace glacier {

// Owning aggregates for generated and handwritten layouts. Omitted fields use
// widget defaults. Even an explicitly empty text implies a label.
struct LayoutNode {
  std::string type{};
  // Used only if the host has no registration for type.
  std::string baseClass{};
  std::string id{};
  std::optional<std::string> text{};
  // Keep the path in the declaration so compiled forms can reload the text.
  bool textFromFile{};
  bool translatable{};
  std::optional<std::string> horizontalTextAlignment{};
  std::optional<std::string> verticalTextAlignment{};
  std::string action{};
  std::string placeholder{};
  std::string toolTip{};
  std::optional<std::string> buddy{};
  std::optional<std::string> styleSheet{};
  bool readOnly{};
  bool wordWrap{true};
  bool scrollable{};
  std::optional<bool> checked{};
  std::optional<bool> tristate{};
  std::optional<std::string> checkState{};
  std::optional<std::string> dialStyle{};
  bool enabled{true};
  bool visible{true};
  bool developerOnly{};
  std::optional<bool> tabStop{};
  std::optional<int> tabIndex{};
  std::optional<int> stretch{};
  std::optional<int> columns{};
  std::optional<float> x{};
  std::optional<float> y{};
  std::optional<float> width{};
  std::optional<float> height{};
  std::optional<float> spacing{};
  std::optional<float> padding{};
  float minimum{};
  float maximum{100};
  float step{1};
  std::optional<float> value{};
  // Ordered properties preserve tab order across source generation.
  std::string properties;
  std::vector<LayoutNode> children{};
};

struct LayoutConnection {
  std::string sender;
  std::string signal;
  std::string receiver;
  std::string slot;
  std::optional<std::string> value{};
};

struct LayoutDefinition {
  LayoutNode root{};
  std::vector<LayoutConnection> connections{};

#if GLACIER_DEV_LAYOUTS
  // Reconstruct the declarative layout, independent of live widget state.
  // Connection arguments use their compiled string representation.
  [[nodiscard]] std::string toJson() const;
#endif
};

} // namespace glacier

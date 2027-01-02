#pragma once

#include <string>
#include <string_view>

namespace glacier {
// A native class may publish this constant as skDesignerType. No instance or
// creator is retained outside the factory that explicitly loads the type.
struct WidgetType {
  std::string_view name;
  std::string_view category;
  std::string_view baseClass;
  bool customRendering{};
};

struct WidgetCapabilities {
  bool text{};
  bool placeholder{};
  bool readOnly{};
  bool clickable{};
  bool checkable{};
  bool tristate{};
  bool numeric{};
  bool step{};
  bool icon{};
  bool selection{};
  bool columns{};
  bool scrolling{};
  bool container{};
};

struct WidgetDescriptor {
  std::string name;
  std::string category;
  std::string baseClass;
  WidgetCapabilities capabilities;
  bool customRendering{};
  bool constructible{};
};
} // namespace glacier

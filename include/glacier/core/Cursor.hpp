#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace glacier {

// Each window has its own base shape. A widget can request a shape for one
// frame, while modal operations can temporarily override either choice.
class Cursor {
public:
  enum class Shape : std::uint8_t {
    Arrow,
    Text,
    Pointer,
    Crosshair,
    Move,
    ResizeHorizontal,
    ResizeVertical,
    ResizeNWSE,
    ResizeNESW,
    Forbidden,
    Wait,
    Progress
  };

  void setShape(Shape shape) noexcept {
    m_base = shape;
  }

  void pushOverride(Shape shape) {
    m_overrides.push_back(shape);
  }

  void popOverride() noexcept;

  void beginFrame() noexcept {
    m_request.reset();
  }

  void request(Shape shape) noexcept {
    m_request = shape;
  }

  [[nodiscard]] Shape shape() const noexcept;

private:
  Shape m_base = Shape::Arrow;
  std::optional<Shape> m_request;
  std::vector<Shape> m_overrides;
};
} // namespace glacier

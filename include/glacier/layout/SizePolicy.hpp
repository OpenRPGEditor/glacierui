#pragma once

#include "glacier/util/Math.hpp"

#include "glacier/core/Types.hpp"

#include <algorithm>
#include <cstdint>

namespace glacier {

class SizePolicy {
public:
  enum class PolicyFlag : std::uint8_t {
    GrowFlag = 1,
    ExpandFlag = 2,
    ShrinkFlag = 4,
    IgnoreFlag = 8,
  };

  enum class Policy : std::uint8_t {
    Fixed = 0,
    Minimum = static_cast<std::uint8_t>(PolicyFlag::GrowFlag),
    Maximum = static_cast<std::uint8_t>(PolicyFlag::ShrinkFlag),
    Preferred = static_cast<std::uint8_t>(PolicyFlag::GrowFlag) | static_cast<std::uint8_t>(PolicyFlag::ShrinkFlag),
    MinimumExpanding = static_cast<std::uint8_t>(PolicyFlag::GrowFlag) | static_cast<std::uint8_t>(PolicyFlag::ExpandFlag),
    Expanding = static_cast<std::uint8_t>(PolicyFlag::GrowFlag) | static_cast<std::uint8_t>(PolicyFlag::ShrinkFlag) | static_cast<std::uint8_t>(PolicyFlag::ExpandFlag),
    Ignored = static_cast<std::uint8_t>(PolicyFlag::ShrinkFlag) | static_cast<std::uint8_t>(PolicyFlag::GrowFlag) | static_cast<std::uint8_t>(PolicyFlag::IgnoreFlag),
  };

  // Convenience aliases matching Qt's QSizePolicy enum values.
  static constexpr Policy Fixed = Policy::Fixed;
  static constexpr Policy Minimum = Policy::Minimum;
  static constexpr Policy Maximum = Policy::Maximum;
  static constexpr Policy Preferred = Policy::Preferred;
  static constexpr Policy MinimumExpanding = Policy::MinimumExpanding;
  static constexpr Policy Expanding = Policy::Expanding;
  static constexpr Policy Ignored = Policy::Ignored;

  enum class ControlType : std::uint32_t {
    DefaultType = 0x00000001,
    ButtonBox = 0x00000002,
    CheckBox = 0x00000004,
    ComboBox = 0x00000008,
    Frame = 0x00000010,
    GroupBox = 0x00000020,
    Label = 0x00000040,
    Line = 0x00000080,
    LineEdit = 0x00000100,
    PushButton = 0x00000200,
    RadioButton = 0x00000400,
    Slider = 0x00000800,
    SpinBox = 0x00001000,
    TabWidget = 0x00002000,
    ToolButton = 0x00004000,
  };

  static constexpr std::uint8_t HorizontalDirection = 0x1;
  static constexpr std::uint8_t VerticalDirection = 0x2;

  constexpr SizePolicy() noexcept = default;

  constexpr SizePolicy(Policy horizontal, Policy vertical, ControlType type = ControlType::DefaultType) noexcept
  : m_horizontal(horizontal)
  , m_vertical(vertical)
  , m_controlType(type) {}

  [[nodiscard]] static constexpr SizePolicy fixed() noexcept {
    return {Fixed, Fixed};
  }

  [[nodiscard]] static constexpr SizePolicy minimum() noexcept {
    return {Minimum, Minimum};
  }

  [[nodiscard]] static constexpr SizePolicy maximum() noexcept {
    return {Maximum, Maximum};
  }

  [[nodiscard]] static constexpr SizePolicy preferred() noexcept {
    return {Preferred, Preferred};
  }

  [[nodiscard]] static constexpr SizePolicy minimumExpanding() noexcept {
    return {MinimumExpanding, MinimumExpanding};
  }

  [[nodiscard]] static constexpr SizePolicy expanding() noexcept {
    return {Expanding, Expanding};
  }

  [[nodiscard]] static constexpr SizePolicy ignored() noexcept {
    return {Ignored, Ignored};
  }

  [[nodiscard]] constexpr Policy horizontalPolicy() const noexcept {
    return m_horizontal;
  }

  constexpr void setHorizontalPolicy(Policy policy) noexcept {
    m_horizontal = policy;
  }

  [[nodiscard]] constexpr Policy verticalPolicy() const noexcept {
    return m_vertical;
  }

  constexpr void setVerticalPolicy(Policy policy) noexcept {
    m_vertical = policy;
  }

  [[nodiscard]] constexpr Policy policyFor(Orientation orientation) const noexcept {
    return orientation == Orientation::Horizontal ? m_horizontal : m_vertical;
  }

  [[nodiscard]] constexpr int horizontalStretch() const noexcept {
    return m_horizontalStretch;
  }

  constexpr void setHorizontalStretch(int stretch) noexcept {
    m_horizontalStretch = util::clamp(stretch, 0, 255);
  }

  [[nodiscard]] constexpr int verticalStretch() const noexcept {
    return m_verticalStretch;
  }

  constexpr void setVerticalStretch(int stretch) noexcept {
    m_verticalStretch = util::clamp(stretch, 0, 255);
  }

  [[nodiscard]] constexpr int stretchFor(Orientation orientation) const noexcept {
    return orientation == Orientation::Horizontal ? m_horizontalStretch : m_verticalStretch;
  }

  [[nodiscard]] constexpr ControlType controlType() const noexcept {
    return m_controlType;
  }

  constexpr void setControlType(ControlType type) noexcept {
    m_controlType = type;
  }

  [[nodiscard]] constexpr bool hasHeightForWidth() const noexcept {
    return m_heightForWidth;
  }

  constexpr void setHeightForWidth(bool dependent) noexcept {
    m_heightForWidth = dependent;
  }

  [[nodiscard]] constexpr bool hasWidthForHeight() const noexcept {
    return m_widthForHeight;
  }

  constexpr void setWidthForHeight(bool dependent) noexcept {
    m_widthForHeight = dependent;
  }

  [[nodiscard]] constexpr bool retainSizeWhenHidden() const noexcept {
    return m_retainSizeWhenHidden;
  }

  constexpr void setRetainSizeWhenHidden(bool retain) noexcept {
    m_retainSizeWhenHidden = retain;
  }

  [[nodiscard]] constexpr bool canGrow(Orientation orientation) const noexcept {
    return (static_cast<std::uint8_t>(policyFor(orientation)) & static_cast<std::uint8_t>(PolicyFlag::GrowFlag)) != 0;
  }

  [[nodiscard]] constexpr bool canShrink(Orientation orientation) const noexcept {
    return (static_cast<std::uint8_t>(policyFor(orientation)) & static_cast<std::uint8_t>(PolicyFlag::ShrinkFlag)) != 0;
  }

  [[nodiscard]] constexpr bool wantsToExpand(Orientation orientation) const noexcept {
    return (static_cast<std::uint8_t>(policyFor(orientation)) & static_cast<std::uint8_t>(PolicyFlag::ExpandFlag)) != 0;
  }

  [[nodiscard]] constexpr bool ignoresSizeHint(Orientation orientation) const noexcept {
    return (static_cast<std::uint8_t>(policyFor(orientation)) & static_cast<std::uint8_t>(PolicyFlag::IgnoreFlag)) != 0;
  }

  [[nodiscard]] constexpr std::uint8_t expandingDirections() const noexcept {
    std::uint8_t dirs = 0;
    if (wantsToExpand(Orientation::Horizontal)) {
      dirs |= HorizontalDirection;
    }

    if (wantsToExpand(Orientation::Vertical)) {
      dirs |= VerticalDirection;
    }

    return dirs;
  }

  [[nodiscard]] constexpr SizePolicy transposed() const noexcept {
    SizePolicy copy = *this;
    copy.m_horizontal = m_vertical;
    copy.m_vertical = m_horizontal;
    copy.m_horizontalStretch = m_verticalStretch;
    copy.m_verticalStretch = m_horizontalStretch;
    copy.m_heightForWidth = m_widthForHeight;
    copy.m_widthForHeight = m_heightForWidth;
    return copy;
  }

  constexpr bool operator==(const SizePolicy& rhs) const noexcept = default;

private:
  Policy m_horizontal = Policy::Preferred;
  Policy m_vertical = Policy::Preferred;
  int m_horizontalStretch = 0;
  int m_verticalStretch = 0;
  ControlType m_controlType = ControlType::DefaultType;
  bool m_heightForWidth = false;
  bool m_widthForHeight = false;
  bool m_retainSizeWhenHidden = false;
};

using SizePolicyPair = SizePolicy;

} // namespace glacier

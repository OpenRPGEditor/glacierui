#pragma once

#include "glacier/core/Object.hpp"
#include "glacier/core/Types.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace glacier {

class Widget;

class Layout : public Object {
public:
  enum class SizeConstraint : std::uint8_t {
    SetDefaultConstraint,
    SetNoConstraint,
    SetMinimumSize,
    SetFixedSize,
    SetMaximumSize,
    SetMinAndMaxSize,
  };

  explicit Layout(Widget* owner = nullptr)
  : Object(nullptr)
  , m_owner(owner) {}

  ~Layout() override = default;

  [[nodiscard]] Widget* owner() const noexcept {
    return m_owner;
  }

  void setOwner(Widget* owner) noexcept {
    m_owner = owner;
  }

  void setMargins(Margins margins) noexcept {
    m_margins = margins;
    invalidate();
  }

  [[nodiscard]] Margins margins() const noexcept {
    return m_margins;
  }

  void setSpacing(float spacing) noexcept {
    m_spacing = spacing;
    invalidate();
  }

  [[nodiscard]] float spacing() const noexcept {
    return m_spacing;
  }

  void setSizeConstraint(SizeConstraint constraint) noexcept {
    m_sizeConstraint = constraint;
    invalidate();
  }

  [[nodiscard]] SizeConstraint sizeConstraint() const noexcept {
    return m_sizeConstraint;
  }

  virtual void addWidget(Widget* widget) = 0;
  [[nodiscard]] virtual Size sizeHint() const = 0;

  [[nodiscard]] virtual Size minimumSize() const {
    return sizeHint();
  }

  [[nodiscard]] virtual Size maximumSize() const {
    return {100000.0f, 100000.0f};
  }

  [[nodiscard]] virtual std::uint8_t expandingDirections() const noexcept {
    return 0;
  }

  virtual void setGeometry(const Rect& bounds) = 0;

  void activate();
  void invalidate() noexcept;

  [[nodiscard]] bool isDirty() const noexcept;

protected:
  [[nodiscard]] bool isRightToLeft() const noexcept;

  void markClean() noexcept;

private:
  Widget* m_owner = nullptr;
  Margins m_margins = Margins::uniform(8.0f);
  float m_spacing = 6.0f;
  SizeConstraint m_sizeConstraint = SizeConstraint::SetDefaultConstraint;
  std::uint64_t m_metricsRevision = 0;
  bool m_dirty = true;
  bool m_rtl{};
};

} // namespace glacier

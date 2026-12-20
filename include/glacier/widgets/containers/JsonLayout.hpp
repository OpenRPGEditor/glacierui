#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

struct JsonLayoutEvent {
  std::string id;
  std::string action;
  std::string value;
};

// Plain strings are labels. Arrays flow vertically unless a child provides x or y,
// in which case positions are relative to the parent canvas in logical pixels.
class JsonLayout final : public Widget {
public:
  explicit JsonLayout(Widget* parent = nullptr)
  : Widget(parent, "JsonLayout") {}

  [[nodiscard]] std::string_view styleType() const noexcept override { return "JsonLayout"; }

  // A failed load preserves the previous tree. A successful load replaces it,
  // invalidating previously returned widget pointers.
  [[nodiscard]] bool load(std::string_view json, DiagnosticBag& diagnostics);
  [[nodiscard]] Widget* widget(std::string_view id) const;
  [[nodiscard]] Widget* rootWidget() const noexcept { return m_root; }
  [[nodiscard]] bool isCanvas() const noexcept;

  // Top-level entries follow document order, including anonymous controls.
  // Hit testing uses window coordinates and returns the frontmost visible item.
  [[nodiscard]] int childCount() const noexcept;
  [[nodiscard]] Widget* childAt(int index) const noexcept;
  [[nodiscard]] int indexAt(Vec2 point) const noexcept;
  [[nodiscard]] Widget* widgetAt(Vec2 point) const noexcept;

  [[nodiscard]] std::string value(std::string_view id) const;
  bool setValue(std::string_view id, std::string_view value);

  bool handleEvent(const render::InputEvent& event);
  void setGeometry(const Rect& rect) override;
  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSizeHint() const override;
  void render(render::Renderer& renderer, const Theme& theme) override;

  // Only user input emits actions. A handler can safely replace the layout.
  Signal<const JsonLayoutEvent&> action;

private:
  void bind(Widget& control, std::string name);
  bool dispatch(const render::InputEvent& event);
  Widget* m_root = nullptr;
  Widget* m_pressed = nullptr;
  std::vector<JsonLayoutEvent>* m_pending = nullptr;
};

} // namespace glacier

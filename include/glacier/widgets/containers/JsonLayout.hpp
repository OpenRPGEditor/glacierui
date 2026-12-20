#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

struct JsonLayoutEvent {
  std::string id;
  std::string action;
  std::string value;
};

// Arrays are vertical layouts and plain strings are labels. All other nodes are
// objects with an optional id, a widget type and the properties of that widget.
class JsonLayout final : public Widget {
public:
  explicit JsonLayout(Widget* parent = nullptr)
  : Widget(parent, "JsonLayout") {}

  [[nodiscard]] std::string_view styleType() const noexcept override { return "JsonLayout"; }

  // A failed load preserves the previous tree. A successful load replaces it,
  // invalidating previously returned widget pointers.
  [[nodiscard]] bool load(std::string_view json, DiagnosticBag& diagnostics);
  [[nodiscard]] Widget* widget(std::string_view id) const;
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

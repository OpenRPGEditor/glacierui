#pragma once

#include "glacier/core/Device.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/WidgetFactory.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace glacier {

template <typename Source>
using DeviceLayouts = DeviceVariants<Source>;

struct LayoutMetrics {
  std::optional<float> buttonHeight;
  std::optional<float> spacing;
  std::optional<float> padding;
};

struct OrientationLayouts {
  std::optional<LayoutDefinition> horizontal;
  std::optional<LayoutDefinition> vertical;
};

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

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "JsonLayout";
  }

  // A failed load preserves the previous tree. A successful load replaces it,
  // invalidating previously returned widget pointers.
  [[nodiscard]] bool load(std::string_view json, DiagnosticBag& diagnostics, std::string* sourceHeader = nullptr);
  [[nodiscard]] bool load(const LayoutDefinition& definition, DiagnosticBag& diagnostics);
  [[nodiscard]] bool loadFile(std::string_view name, std::string_view platform, DiagnosticBag& diagnostics, const LayoutMetrics& metrics = {});
  [[nodiscard]] bool loadAdaptive(LayoutDefinition form, OrientationLayouts variants, DiagnosticBag& diagnostics, const LayoutMetrics& metrics = {});

  [[nodiscard]] ViewportOrientation orientation() const noexcept {
    return m_orientation;
  }

  // Rearrange named siblings without changing their properties, state or connections.
  // Each container must list every direct child exactly once. A leaf id keeps its whole subtree.
  [[nodiscard]] bool reflow(std::string_view json, DiagnosticBag& diagnostics);
  [[nodiscard]] bool reflow(const LayoutDefinition& definition, DiagnosticBag& diagnostics);

  [[nodiscard]] Widget* widget(std::string_view id) const;

  [[nodiscard]] Widget* rootWidget() const noexcept {
    return m_root;
  }

  [[nodiscard]] bool isCanvas() const noexcept;
  // Reposition an existing child without rebuilding the canvas or its bindings.
  bool setCanvasPosition(Widget& item, Vec2 offset);

  // Top-level entries follow document order, including anonymous controls.
  // Hit testing uses window coordinates and returns the frontmost visible item.
  [[nodiscard]] int childCount() const noexcept;
  [[nodiscard]] Widget* childAt(int index) const noexcept;
  [[nodiscard]] int indexAt(Vec2 point) const noexcept;
  [[nodiscard]] Widget* widgetAt(Vec2 point) const noexcept;

  // Register the body of Name.widget.json as "Name". Each instance scopes
  // child ids under its own id. A child named "control" exposes its value,
  // signals and slots through the instance. Types resolve when loading a form.
  [[nodiscard]] bool registerLayout(std::string name, std::string_view json, DiagnosticBag& diagnostics, std::string category = "Custom");
  [[nodiscard]] bool registerLayout(std::string name, const LayoutDefinition& definition, DiagnosticBag& diagnostics, std::string category = "Custom");

  WidgetFactory& factory() noexcept {
    return m_factory;
  }

  // Connections are [sender, signal, receiver, slot, optional value].
  // An empty receiver routes the named action to the host.
  [[nodiscard]] std::vector<std::string_view> signalsFor(const Widget& widget) const;
  [[nodiscard]] std::vector<std::string_view> slotsFor(const Widget& widget) const;

  [[nodiscard]] std::string value(std::string_view id) const;
  bool setValue(std::string_view id, std::string_view value);

  bool handleEvent(const render::InputEvent& event);
  void setGeometry(const Rect& rect) override;
  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSizeHint() const override;
  void render(render::Renderer& renderer, const Theme& theme) override;

  // Only user input emits actions. A handler can safely replace the layout.
  Signal<const JsonLayoutEvent&> action;

  using Connection = LayoutConnection;

  const auto& connections() const noexcept {
    return m_connections;
  }

private:
  friend class LayoutEditor;
  // Validate a pending text edit before writing to the file.
  bool loadDraft(std::string_view json, DiagnosticBag& diagnostics, std::string_view name, std::string_view contents);
  bool build(const LayoutDefinition& definition, DiagnosticBag& diagnostics, std::string_view draftName, std::string_view draftText, std::shared_ptr<OrientationLayouts> variants = {});
  std::vector<std::string> m_textFiles;

  struct DeveloperWidgets;
  void setDesignView(bool enabled);
  void refreshDeveloperWidgets();

  struct PendingAction {
    JsonLayoutEvent event;
    std::string_view signal;
  };

  WidgetFactory m_factory;
  std::unordered_map<const Widget*, WidgetFactory::Control> m_controls;
  std::unordered_map<std::string, std::string> m_proxies;
  void invoke(const Connection& connection, std::string_view value);
  void propagate(std::vector<PendingAction>& pending, bool notifyHost);
  void changed(const Widget& widget, std::string_view signal, std::string_view action, std::string value);
  bool dispatch(const render::InputEvent& event);
  Widget* m_root = nullptr;
  Widget* m_pressed = nullptr;
  std::vector<Connection> m_connections;
  std::shared_ptr<DeveloperWidgets> m_developerWidgets;
  std::shared_ptr<OrientationLayouts> m_variants;
  ViewportOrientation m_orientation{ViewportOrientation::Landscape};
  bool m_designView{};
  std::vector<PendingAction>* m_pending = nullptr;
};

} // namespace glacier

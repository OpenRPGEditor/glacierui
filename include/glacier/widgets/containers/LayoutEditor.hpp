#pragma once

#include "glacier/widgets/containers/JsonLayout.hpp"

#include "glacier/widgets/input/LineEdit.hpp"
#include <deque>
#include <filesystem>
#include <optional>

namespace glacier {
class PushButton;
class ScriptEditor;
class Splitter;

class LayoutEditor final : public Widget {
public:
  explicit LayoutEditor(Widget* parent = nullptr);
  [[nodiscard]] std::string_view styleType() const noexcept override { return "LayoutEditor"; }
  [[nodiscard]] Size sizeHint() const override { return {980, 600}; }
  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;
  bool handleEvent(const render::InputEvent& event);

  // Invalid drafts remain editable. The preview keeps the last working layout.
  bool setSource(std::string source);
  [[nodiscard]] std::string_view source() const;
  [[nodiscard]] bool isValid() const noexcept { return m_valid; }
  [[nodiscard]] std::string_view error() const noexcept { return m_error; }
  [[nodiscard]] JsonLayout& preview() noexcept { return *m_preview; }

  void setPaletteVisible(bool visible);
  [[nodiscard]] bool isPaletteVisible() const noexcept;
  [[nodiscard]] Rect paletteItem(std::string_view type) const noexcept;
  void setConnectionMode(bool enabled);
  [[nodiscard]] bool connectionMode() const noexcept;
  void setJsonVisible(bool visible);
  [[nodiscard]] bool isJsonVisible() const noexcept;
  void setDesignMode(bool enabled);
  [[nodiscard]] bool designMode() const noexcept;
  void setSnapToGrid(bool enabled);
  [[nodiscard]] bool snapToGrid() const noexcept;
  [[nodiscard]] int selectedIndex() const noexcept { return m_selected; }

  bool load(const std::filesystem::path& path);
  bool save(const std::filesystem::path& path);
  bool undo();
  bool redo();

  Signal<std::string_view> sourceChanged;
  Signal<const JsonLayoutEvent&> action;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  void refresh(std::string_view source);
  void insert(std::string_view type);
  void arrangePreview();
  void select(int index);
  void removeSelection();
  void place(Rect rect, std::string_view type = {});
  void paintSelection(render::Renderer& renderer, const Theme& theme);
  bool designEvent(const render::InputEvent& event);

  struct Sample {
    std::string name;
    std::string category;
    Widget* control;
    Rect row{};
  };
  // Samples belong to a detached tree so focus, shortcuts and pointer
  // dispatch cannot activate them or leak into the live layout.
  Widget m_samples;
  std::deque<Sample> m_palette;
  PushButton* m_paletteButton{};
  struct PaletteGroup {
    std::string title;
    Rect row{};
    bool collapsed{};
  };
  std::vector<PaletteGroup> m_groups;
  LineEdit m_filter;
  Rect m_paletteArea{}, m_sampleArea{};
  float m_scroll{}, m_maxScroll{};
  std::optional<float> m_scrollDrag;
  [[nodiscard]] Rect paletteThumb() const noexcept;
  size_t m_knownTypes{};
  void arrangePalette(Rect area);
  void drawPalette(render::Renderer& renderer, const Theme& theme);
  bool paletteEvent(const render::InputEvent& event);
  bool connectionEvent(const render::InputEvent& event);
  void toggleConnection(std::string_view slot);
  void paintLinks(render::Renderer& renderer, const Theme& theme);
  PushButton* m_connect{};
  struct Wire {
    Widget* source{};
    Widget* target{};
    Vec2 point;
    Rect menu;
    std::string_view signal;
    std::vector<std::string_view> slots;
  } m_wire;

  struct Drag {
    std::string_view type;
    Rect original;
    Rect target;
    Vec2 anchor;
    unsigned edges{};
  };
  std::optional<Drag> m_drag;
  std::optional<Vec2> m_pointer;
  int m_selected = -1;
  PushButton* m_json{};
  PushButton* m_design{};
  PushButton* m_snap{};
  PushButton* m_remove{};

  ScriptEditor* m_source{};
  JsonLayout* m_preview{};
  Splitter* m_splitter{};
  std::vector<PushButton*> m_buttons;
  PushButton* m_undo{};
  PushButton* m_redo{};
  bool m_valid{};
  bool m_restoring{};
  std::deque<std::string> m_history;
  size_t m_position{};
  std::deque<std::string> m_events;
  std::string m_error;
};
} // namespace glacier

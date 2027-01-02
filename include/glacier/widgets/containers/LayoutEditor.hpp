#pragma once

#include "glacier/widgets/containers/JsonLayout.hpp"

#include "glacier/widgets/input/LineEdit.hpp"
#include <cstddef>
#include <deque>
#include <filesystem>
#include <optional>
#include <vector>

namespace glacier {
class AbstractButton;
class PushButton;
class ScriptEditor;
class Splitter;
class ScrollBar;

class LayoutEditor final : public Widget {
public:
  explicit LayoutEditor(Widget* parent = nullptr);
  ~LayoutEditor() override;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "LayoutEditor";
  }

  [[nodiscard]] Size sizeHint() const override {
    return {980, 600};
  }

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;
  bool handleEvent(const render::InputEvent& event);

  // Invalid drafts remain editable. The preview keeps the last working layout.
  bool setSource(std::string source);
  // Open an in-memory document with the same text resource directory as its backing file.
  bool openSource(std::string source, const std::filesystem::path& layout);

  [[nodiscard]] std::string_view sourceHeader() const noexcept {
    return m_sourceHeader;
  }

  bool setSourceHeader(std::string_view relativePath);
  [[nodiscard]] std::string_view source() const;

  [[nodiscard]] bool isValid() const noexcept {
    return m_valid;
  }

  [[nodiscard]] std::string_view error() const noexcept {
    return m_error;
  }

  [[nodiscard]] JsonLayout& preview() noexcept {
    return *m_preview;
  }

  void setPaletteVisible(bool visible);
  [[nodiscard]] bool paletteRequested() const noexcept;
  [[nodiscard]] bool isPaletteVisible() const noexcept;
  [[nodiscard]] Rect paletteItem(std::string_view type) const noexcept;
  enum class Mode {
    Design,
    Connections,
    Buddies,
    TabOrder,
    Preview
  };

  void setMode(Mode mode);

  [[nodiscard]] Mode mode() const noexcept {
    return m_mode;
  }

  void setConnectionMode(bool enabled);
  [[nodiscard]] bool connectionMode() const noexcept;
  void setJsonVisible(bool visible);
  [[nodiscard]] bool isJsonVisible() const noexcept;
  void setDesignMode(bool enabled);
  [[nodiscard]] bool designMode() const noexcept;
  void setSnapToGrid(bool enabled);
  [[nodiscard]] bool snapToGrid() const noexcept;

  [[nodiscard]] int selectedIndex() const noexcept {
    return m_selected;
  }

  // Root child first. A single-control form has one implicit child at index zero.
  [[nodiscard]] std::vector<size_t> selectedPath() const;
  // Commit a complete edited document while keeping the current selection.
  bool replaceSelection(std::string newSource);

  // Text is the original, untranslated content. An empty string denotes an
  // empty caption, while nullopt denotes no text or an unavailable file.
  [[nodiscard]] std::optional<std::string> selectedText() const;
  [[nodiscard]] bool selectedTextFromFile() const;
  [[nodiscard]] std::filesystem::path selectedTextPath() const;
  bool promoteText(const std::filesystem::path& path, bool overwrite = false);
  bool saveSelectedText(std::string_view text);

  bool load(const std::filesystem::path& path);
  bool save(const std::filesystem::path& path);
  void setToolBarVisible(bool visible);
  void removeSelection();

  void addSpring() {
    insert("Spring");
  }

  [[nodiscard]] bool canUndo() const {
    return m_position > 0;
  }

  [[nodiscard]] bool canRedo() const {
    return m_position + 1 < m_history.size();
  }

  bool undo();
  bool redo();

  Signal<std::string_view> sourceChanged;
  Signal<const JsonLayoutEvent&> action;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  bool checkSelection(std::string_view newSource, std::string_view name = {}, std::string_view contents = {});
  bool commitSelection(std::string newSource);
  void refreshText();
  void refresh(std::string_view source);
  void insert(std::string_view type);
  [[nodiscard]] std::string_view baseClass(std::string_view type) const;
  void arrangePreview();
  void positionPreview();
  bool scrollPreview(const render::InputEvent& event);
  void revealFocus();
  void select(int index, std::vector<size_t> nestedPath = {});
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
  friend class LayoutPalette;
  bool m_externalPalette{};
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
  Rect m_paletteArea{};
  Rect m_sampleArea{};
  float m_scroll{};
  float m_maxScroll{};
  std::optional<float> m_scrollDrag;
  [[nodiscard]] Rect paletteThumb() const noexcept;
  size_t m_knownTypes{};
  [[nodiscard]] Size placementSize(std::string_view type) const;
  void arrangePalette(Rect area);
  void drawPalette(render::Renderer& renderer, const Theme& theme);
  bool paletteEvent(const render::InputEvent& event);
  Widget* connectionTarget(Vec2 point) const;
  bool connectionEvent(const render::InputEvent& event);
  struct WireTrace;
  std::vector<WireTrace> m_wireTraces;
  [[nodiscard]] std::optional<std::size_t> wireAt(Vec2 point) const;
  bool disconnectWire(std::size_t index);
  void openWireMenu(Vec2 point);
  void toggleConnection(std::string_view signal, std::string_view slot);
  void paintLinks(render::Renderer& renderer, const Theme& theme);
  bool focusEditEvent(const render::InputEvent& event);
  void paintFocusEdit(render::Renderer& renderer, const Theme& theme);
  void assignTab(Widget& target, bool toggle);
  Mode m_mode{Mode::Preview};
  Widget* m_focusCursor{};
  size_t m_nextTab{};
  PushButton* m_buddies{};
  PushButton* m_tabOrder{};
  PushButton* m_spring{};
  PushButton* m_connect{};

  struct Wire {
    std::optional<std::size_t> connection;
    Widget* source{};
    Widget* target{};
    Vec2 point;
    Rect menu;

    struct Option {
      std::string_view signal;
      std::string_view slot;
      bool remove;
    };

    std::vector<Option> options;
    int button{};
    int first{};
    int selected{};
    int visible{};
    float rowHeight = 24;

    [[nodiscard]] int count() const {
      return static_cast<int>(options.size());
    }

    [[nodiscard]] bool scrollable() const {
      return visible < count();
    }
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
  std::vector<size_t> m_nestedPath;
  PushButton* m_json{};
  PushButton* m_design{};
  PushButton* m_snap{};
  PushButton* m_remove{};
  bool m_internalTools = true;

  ScriptEditor* m_source{};
  JsonLayout* m_preview{};
  Splitter* m_splitter{};
  std::vector<AbstractButton*> m_buttons;
  ScopedConnection m_languageChanged;
  PushButton* m_undo{};
  PushButton* m_redo{};
  bool m_valid{};
  bool m_restoring{};
  bool m_editingSelection{};

  struct Revision {
    std::string source;
    int selected = -1;
    std::vector<size_t> nestedPath;
  };

  std::deque<Revision> m_history;
  size_t m_position{};
  std::deque<std::string> m_events;
  std::string m_error;
  std::string m_sourceHeader;
  std::filesystem::path m_layoutPath;
  ScrollBar* m_horizontal{};
  ScrollBar* m_vertical{};
  Vec2 m_grabOffset{};
};

// A host can put the same palette in a separate dock. Its editor must outlive it.
class LayoutPalette final : public Widget {
public:
  explicit LayoutPalette(LayoutEditor& editor);
  ~LayoutPalette() override;
  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;
  bool handleEvent(const render::InputEvent& event);

private:
  LayoutEditor& m_editor;
};
} // namespace glacier

#pragma once

#include "glacier/widgets/containers/JsonLayout.hpp"

#include <deque>
#include <filesystem>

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

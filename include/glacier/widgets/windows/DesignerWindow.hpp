#pragma once

#include "glacier/widgets/containers/LayoutEditor.hpp"
#include <chrono>
#include <memory>

namespace glacier {
// The host owns the native window and draws the designer between its own frames.
class DesignerWindow {
public:
  explicit DesignerWindow(render::RenderWindow& window);
  ~DesignerWindow();
  bool open(const std::filesystem::path& layout = {});
  // Save the current document, projecting placement edits back onto their own file.
  bool save();
  void requestClose();
  [[nodiscard]] bool closePending() const;
  void setDocument(std::string source);
  void addHelpPage(std::string id, std::string markdown);
  bool addHelpFile(std::string id, const std::filesystem::path& file);
  void markClean();
  Signal<> documentChanging;
  [[nodiscard]] bool modified() const;
  [[nodiscard]] LayoutEditor& editor();
  [[nodiscard]] const std::filesystem::path& file() const;
  // False when the host may release this window.
  bool update(render::Renderer& renderer, const Theme& theme, bool present = true);

  struct Timing {
    std::chrono::steady_clock::time_point ready, drawn;
  };

  [[nodiscard]] Timing timing() const;
  Signal<std::filesystem::path> saved;

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};
} // namespace glacier

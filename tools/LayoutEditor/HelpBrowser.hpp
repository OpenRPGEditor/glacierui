#pragma once
#include "glacier/widgets/dialogs/Dialog.hpp"

#include <memory>

namespace glacier {
class HelpBrowser {
public:
  HelpBrowser();
  ~HelpBrowser();
  // Links use page IDs and optional heading anchors, such as connections#buddies.
  void addPage(std::string id, std::string markdown);
  void open();
  [[nodiscard]] bool isOpen() const;
  [[nodiscard]] std::string_view currentPage() const;
  [[nodiscard]] std::string_view currentSection() const;
  void handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme, Rect viewport);

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace glacier

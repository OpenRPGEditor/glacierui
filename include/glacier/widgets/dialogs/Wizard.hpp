#pragma once

#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

#include <functional>
#include <vector>

namespace glacier {
class Wizard : public Dialog {
public:
  explicit Wizard(std::string title, Rect initialBounds = {160, 120, 640, 440}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Wizard";
  }

  // The caller owns pages and keeps them alive while the wizard is in use.
  // Validation runs when moving forward, including Finish. Back and Cancel
  // never require a valid page. An invalid or duplicate page returns -1.
  int addPage(std::string title, Widget* page, std::function<bool()> validate = {});
  void setPageTitle(int index, std::string title);
  // JsonLayout pages handle their own input by default. Override this for
  // custom pages, returning true for events the page consumes.
  void setPageHandler(int index, std::function<bool(const render::InputEvent&)> handler);

  [[nodiscard]] int count() const noexcept {
    return static_cast<int>(m_pages.size());
  }

  [[nodiscard]] Widget* page(int index) const noexcept;

  [[nodiscard]] int currentIndex() const noexcept {
    return m_index;
  }

  [[nodiscard]] Rect pageRect() const noexcept {
    return m_body;
  }

  [[nodiscard]] PushButton& backButton() noexcept {
    return m_back;
  }

  [[nodiscard]] PushButton& nextButton() noexcept {
    return m_next;
  }

  [[nodiscard]] PushButton& cancelButton() noexcept {
    return m_cancel;
  }

  void open();
  bool back();
  bool next();
  // Programmatic navigation deliberately bypasses validation.
  void setCurrentIndex(int index);
  void setGeometry(const Rect& rect) override;
  using Dialog::layoutIn;
  void layoutIn(Rect viewport);
  void handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme) override;

  Signal<int> currentChanged;

private:
  struct Page {
    std::string title;
    Widget* widget;
    std::function<bool()> validate;
    std::function<bool(const render::InputEvent&)> handler;
  };

  void layoutControls();
  void clearFocus();
  void focusFirst();
  void tab(bool reverse);
  bool dispatchPage(const render::InputEvent& event);

  std::vector<Page> m_pages;
  int m_index = -1;
  Size m_desired;
  Rect m_heading;
  Rect m_body;
  DialogButtonBox m_buttons;
  PushButton m_back{"", this};
  PushButton m_next{"", this};
  PushButton m_cancel{"", this};
};
} // namespace glacier

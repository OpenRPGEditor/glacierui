#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include <cstdlib>
#include <memory>
#include <print>
#include <source_location>
#include <utility>

namespace {
using enum glacier::LayoutDirection;

struct DirectionChecks {
  bool passed{true};

  void require(bool condition, std::source_location where = std::source_location::current()) {
    if (!condition) {
      std::println("Layout direction check failed at line {}", where.line());
      passed = false;
    }
  }

  void checkLanguage() {
    for (const auto* locale : {"ar", "AR_EG.UTF-8", "fa-IR", "he_IL", "iw", "ur", "az-Arab", "pa-Arab-PK", "ku_Hebr", "en-Thaa"}) {
      require(glacier::localeDirection(locale) == RightToLeft);
    }

    for (const auto* locale : {"", "en_US.UTF-8", "de", "ja-JP", "ar-Latn", "az-Latn", "pa-Guru", "C", "si_LK"}) {
      require(glacier::localeDirection(locale) == LeftToRight);
    }

    auto& messages = glacier::translations();
    messages.setLocale("he_IL");
    require(glacier::isRightToLeft());
    glacier::Application::setLayoutDirection(LeftToRight);
    messages.setLocale("ar");
    require(!glacier::isRightToLeft());
    glacier::Application::setLayoutDirection(Auto);
    require(glacier::isRightToLeft());
    messages.setLocale("en");
  }

  void checkDialogControls() {
    glacier::Widget dialog;
    auto* accept = dialog.emplaceChild<glacier::PushButton>("OK");
    auto* cancel = dialog.emplaceChild<glacier::PushButton>("Cancel");
    auto* apply = dialog.emplaceChild<glacier::PushButton>("Apply");
    auto* reset = dialog.emplaceChild<glacier::PushButton>("Reset Page");
    glacier::DialogButtonBox footer;
    footer.setMetrics({});
    constexpr glacier::Rect area{.x = 40, .y = 210, .width = 550, .height = 40};
    using enum glacier::DialogAlignment;
    for (const auto alignment : {Left, Center, Right, Split}) {
      footer.setAlignment(alignment);
      dialog.setLayoutDirection(LeftToRight);
      footer.layout(area, {accept, cancel, apply}, {reset});
      const auto first = accept->geometry();
      const auto second = cancel->geometry();
      const auto third = apply->geometry();
      const auto extra = reset->geometry();
      dialog.setLayoutDirection(RightToLeft);
      footer.layout(area, {accept, cancel, apply}, {reset});
      require(accept->geometry() == glacier::visualRect(first, area, true));
      require(cancel->geometry() == glacier::visualRect(second, area, true));
      require(apply->geometry() == glacier::visualRect(third, area, true));
      require(reset->geometry() == glacier::visualRect(extra, area, true));
    }

    auto* horizontal = dialog.emplaceChild<glacier::ScrollBar>(glacier::Orientation::Horizontal);
    horizontal->setGeometry(area);
    horizontal->setPageStep(100);
    require(horizontal->thumbRect().right() == area.right());
    horizontal->setValueFromPoint(area.pos());
    require(horizontal->value() == horizontal->maximum());
    require(horizontal->thumbRect().x == area.x);
    dialog.setLayoutDirection(LeftToRight);
    require(horizontal->thumbRect().right() == area.right());
    horizontal->setValueFromPoint(area.pos());
    require(horizontal->value() == horizontal->minimum());
  }

  void checkSlider() {
    using enum glacier::render::InputEventType;
    glacier::Widget panel;
    panel.setGeometry({.x = 0, .y = 0, .width = 360, .height = 180});
    auto* slider = panel.emplaceChild<glacier::Slider>(0, 100, 25);
    slider->setGeometry({.x = 40, .y = 12, .width = 218, .height = 32});
    slider->setSingleStep(5);
    auto* dial = panel.emplaceChild<glacier::Dial>();
    dial->setGeometry({.x = 40, .y = 60, .width = 80, .height = 80});
    dial->setRange(0, 100);
    dial->setValue(50);
    dial->setSingleStep(5);
    glacier::FocusChain focus(panel);
    const auto press = [&](glacier::render::InputEventType key) {
      require(focus.handleEvent({.type = key}));
    };

    panel.setLayoutDirection(LeftToRight);
    press(KeyTab);
    require(slider->isFocused());
    require(slider->knobRect().x == 90);
    press(KeyRight);
    require(slider->value() == 30);
    panel.setLayoutDirection(RightToLeft);
    press(KeyRight);
    require(slider->value() == 25 && slider->knobRect().x == 190);
    press(KeyLeft);
    require(slider->value() == 30);
    press(KeyUp);
    require(slider->value() == 35);
    press(KeyDown);
    require(slider->value() == 30);
    press(KeyHome);
    require(slider->knobRect().right() == slider->geometry().right());
    press(KeyEnd);
    require(slider->knobRect().x == slider->geometry().x);
    slider->setValueFromPoint({.x = 199, .y = 28});
    require(slider->value() == 25);
    slider->setValueFromPoint({.x = 40, .y = 28});
    require(slider->value() == 100);
    slider->setValueFromPoint({.x = 258, .y = 28});
    require(slider->value() == 0);
    press(KeyTab);
    require(dial->isFocused());
    press(KeyLeft);
    require(dial->value() == 45);
  }

  void checkHostDirection() {
    struct Host : glacier::Widget {
      using Widget::setHostDirection;
    };

    auto detached = std::make_unique<glacier::Widget>();
    auto* page = detached.get();
    auto* row = page->setLayout<glacier::HBoxLayout>();
    auto* first = page->emplaceChild<glacier::PushButton>("First");
    auto* second = page->emplaceChild<glacier::PushButton>("Second");
    row->addWidget(first);
    row->addWidget(second);
    page->setGeometry({.x = 20, .y = 10, .width = 360, .height = 80});
    const auto left = first->geometry();
    Host::setHostDirection(*page, RightToLeft);
    require(row->isDirty());
    page->updateLayout();
    require(first->isRightToLeft() && first->geometry() == page->visualRect(left));
    first->setLayoutDirection(LeftToRight);
    require(!first->isRightToLeft() && second->isRightToLeft());
    page->setLayoutDirection(LeftToRight);
    require(!second->isRightToLeft());
    page->setLayoutDirection(Auto);
    require(second->isRightToLeft());

    // Ownership takes precedence even if the new parent uses the global default.
    glacier::Widget parent;
    require(parent.adoptChild(std::move(detached)) == page);
    page->updateLayout();
    require(!second->isRightToLeft() && first->geometry() == left);
    parent.setLayoutDirection(RightToLeft);
    require(second->isRightToLeft() && !first->isRightToLeft());
    parent.setLayoutDirection(LeftToRight);
    require(!second->isRightToLeft());
    const auto released = parent.takeChild(page);
    require(released.get() == page && second->isRightToLeft());
    Host::setHostDirection(*page, Auto);
    require(second->layoutDirection() == glacier::layoutDirection());
  }

  void checkLayouts() {
    glacier::Widget outer;
    auto* row = outer.setLayout<glacier::HBoxLayout>();
    row->setMargins({.left = 13, .top = 7, .right = 21, .bottom = 5});
    auto* action = outer.emplaceChild<glacier::PushButton>("Go");
    auto* inner = outer.emplaceChild<glacier::Widget>();
    row->addWidget(action);
    row->addWidget(inner, 1);

    auto* grid = inner->setLayout<glacier::GridLayout>();
    auto* first = inner->emplaceChild<glacier::PushButton>("One");
    auto* second = inner->emplaceChild<glacier::PushButton>("Two");
    auto* both = inner->emplaceChild<glacier::PushButton>("Both");
    grid->addWidget(first, 0, 0);
    grid->addWidget(second, 0, 1);
    grid->addWidget(both, 1, 0, 1, 2);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 2);

    const glacier::Rect bounds{.x = 17, .y = 2, .width = 634, .height = 182};
    outer.setGeometry(bounds);
    const auto left = action->geometry();
    const auto right = second->geometry();
    const auto span = both->geometry();
    require(left.x < first->geometry().x && first->geometry().x < right.x);

    glacier::translations().setLocale("ar");
    require(outer.layout()->isDirty());
    outer.updateLayout();
    require(action->geometry() == glacier::visualRect(left, bounds, true));
    require(second->geometry() == glacier::visualRect(right, bounds, true));
    require(both->geometry() == glacier::visualRect(span, bounds, true));
    require(first->geometry().x > second->geometry().x);
    require(first->isRightToLeft());
    require(outer.visualRect(outer.visualRect(left)) == left);
    const glacier::Vec2 point{.x = 42, .y = 7};
    require(outer.visualPoint(outer.visualPoint(point)) == point);

    inner->setLayoutDirection(LeftToRight);
    outer.updateLayout();
    require(action->isRightToLeft() && !first->isRightToLeft());
    require(first->geometry().x < second->geometry().x);
    inner->setLayoutDirection(Auto);
    outer.updateLayout();
    require(first->geometry().x > second->geometry().x);

    glacier::FocusChain focus(outer);
    require(focus.handleEvent({.type = glacier::render::InputEventType::KeyTab}));
    require(action->isFocused());
    require(focus.handleEvent({.type = glacier::render::InputEventType::KeyTab}));
    require(first->isFocused());
    glacier::translations().setLocale("en");
    outer.updateLayout();
    require(action->geometry() == left && second->geometry() == right && both->geometry() == span);
  }
};

} // namespace

int main() {
  DirectionChecks checks;
  checks.checkLanguage();
  checks.checkHostDirection();
  checks.checkLayouts();
  checks.checkSlider();
  checks.checkDialogControls();
  return checks.passed ? EXIT_SUCCESS : EXIT_FAILURE;
}

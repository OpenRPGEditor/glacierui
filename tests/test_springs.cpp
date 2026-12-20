#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/Spring.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/windows/Window.hpp"

#include <cassert>

namespace {
void windowEdges() {
  glacier::Window window("Free positioning", {20, 30, 600, 260});
  auto* left = window.emplaceChild<glacier::Widget>();
  auto* spring = window.emplaceChild<glacier::Spring>();
  auto* right = window.emplaceChild<glacier::Widget>();
  left->setGeometry({40, 70, 80, 32});
  spring->setGeometry({145, 78, 60, 16});
  right->setGeometry({240, 70, 80, 32});
  window.updateLayout();
  assert(left->geometry().x == 20 && right->geometry().right() == 620);
  for (float width : {162.f, 400.f, 900.f}) {
    window.setGeometry({20, 30, width, 260});
    assert(spring->horizontal() && spring->geometry().width == width - 160);
    assert(left->geometry().x == 20 && right->geometry().right() == 20 + width);
  }

  left->setGeometry({64, 110, 80, 32});
  spring->setGeometry({96, 152, 16, 64});
  right->setGeometry({64, 240, 80, 32});
  window.updateLayout();
  assert(left->geometry().y == window.contentsRect().y && right->geometry().bottom() == window.contentsRect().bottom());
}

void managedLayouts() {
  glacier::Widget parent;
  auto* box = parent.setLayout<glacier::HBoxLayout>();
  box->setMargins(glacier::Margins::uniform(10));
  box->setSpacing(0);
  auto* field = parent.emplaceChild<glacier::Widget>();
  auto* spring = parent.emplaceChild<glacier::Spring>();
  auto* button = parent.emplaceChild<glacier::Widget>();
  field->setMinimumSize({80, 20});
  field->setSizePolicy(glacier::SizePolicy::expanding());
  button->setFixedSize({60, 20});
  box->addWidget(field);
  box->addWidget(spring);
  box->addWidget(button);
  parent.setGeometry({50, 40, 600, 100});
  assert(field->geometry().width == 80 && spring->geometry().width == 440 && button->geometry().right() == 640);

  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics;
  form.setGeometry({12, 21, 600, 400});
  assert(form.load(R"({"type":"VBox","padding":10,"spacing":0,"children":[{"height":30},{"type":"Spring"},{"type":"Spring","stretch":3},{"height":30}]})", diagnostics));
  assert(form.childAt(1)->geometry().height == 80 && form.childAt(2)->geometry().height == 240 && form.childAt(3)->geometry().bottom() == 411);
  assert(form.load(R"({"type":"Grid","columns":3,"padding":8,"children":[{"width":60},{"type":"Spring"},{"width":80}]})", diagnostics));
  assert(form.childAt(0)->geometry().x == 20 && form.childAt(2)->geometry().right() == 604);
  assert(form.load(R"({"type":"Grid","columns":1,"padding":6,"children":[{"height":60},{"type":"Spring"},{"height":80}]})", diagnostics));
  assert(form.childAt(2)->geometry().bottom() == 415);
}

void manualPlacement() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  form.setGeometry({40, 25, 520, 300});
  assert(form.load(
      R"([{"x":30,"y":56,"width":40,"height":30},{"type":"Spring","x":120,"y":60,"width":40,"height":20},{"x":200,"y":56,"width":40,"height":30},{"type":"Spring","stretch":3,"x":260,"y":60,"width":50,"height":20},{"x":420,"y":56,"width":40,"height":30},{"x":58,"y":130,"width":50,"height":30}])",
      diagnostics));
  assert(form.childAt(0)->geometry().x == 40 && form.childAt(4)->geometry().right() == 560);
  assert(form.childAt(1)->geometry().width == 100 && form.childAt(3)->geometry().width == 300);
  assert(form.sizeHint().width == 120);
  form.setGeometry({60, 35, 220, 300});
  assert(form.childAt(4)->geometry().right() == 280 && form.childAt(5)->geometry().x == 118);
  assert(form.childAt(1)->geometry().width == 25 && form.childAt(3)->geometry().width == 75);

  glacier::LayoutEditor editor;
  editor.setDesignMode(true);
  editor.setGeometry({0, 0, 940, 650});
  assert(editor.setSource(R"([{"type":"PushButton","x":40,"y":60,"width":100,"height":32},{"type":"PushButton","x":300,"y":60,"width":100,"height":32}])"));
  editor.addSpring();
  auto& preview = editor.preview();
  assert(preview.childCount() == 3 && preview.childAt(1)->geometry().right() == preview.contentsRect().right());
  assert(editor.undo() && preview.childAt(0)->geometry().x == preview.contentsRect().x + 40);
  assert(editor.redo());
  editor.setDesignMode(false);
  assert(preview.childAt(1)->geometry().right() == preview.contentsRect().right());
}
} // namespace

int main() {
  windowEdges();
  managedLayouts();
  manualPlacement();
}

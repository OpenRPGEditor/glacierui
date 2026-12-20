#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

namespace glacier {
namespace {
using Json = nlohmann::ordered_json;
constexpr size_t MaxHistory = 64;
constexpr size_t MaxFileSize = 1024 * 1024;
constexpr float Gap = 8;

std::string formatLayout(const Json& root) {
  if (!root.is_array())
    return root.dump(2);
  std::string result = "[";
  for (const auto& node : root) {
    if (result.size() > 1)
      result += ',';
    result += "\n  " + node.dump();
  }
  return result + "\n]";
}
} // namespace

LayoutEditor::LayoutEditor(Widget* parent)
: Widget(parent, "LayoutEditor") {
  m_splitter = emplaceChild<Splitter>();
  m_source = m_splitter->emplaceChild<ScriptEditor>();
  m_source->setLanguage({.name = "JSON", .lineComment = {}, .quotes = "\"", .keywords = {"true", "false", "null"}});
  m_preview = m_splitter->emplaceChild<JsonLayout>();
  m_splitter->setWidgets(m_source, m_preview);
  m_splitter->setRatio(.55f);

  const auto button = [&](std::string text, auto callback) {
    auto* control = emplaceChild<PushButton>(std::move(text));
    control->clicked.connect(callback);
    m_buttons.push_back(control);
    return control;
  };
  button("Label", [this] { insert("Label"); });
  button("Text field", [this] { insert("LineEdit"); });
  button("Check box", [this] { insert("CheckBox"); });
  button("Button", [this] { insert("PushButton"); });
  m_undo = button("Undo", [this] { undo(); });
  m_redo = button("Redo", [this] { redo(); });

  m_source->textChanged.connect([this](std::string_view source) { refresh(source); });
  m_preview->action.connect([this](const JsonLayoutEvent& event) {
    std::string line = event.id.empty() ? event.action : event.id + "  ·  " + event.action;
    if (!event.value.empty())
      line += "  →  " + event.value;
    m_events.push_front(std::move(line));
    if (m_events.size() > 4)
      m_events.pop_back();
    action.emit(event);
  });
  setSource("[]");
}

void LayoutEditor::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  const auto area = rect.inset(Margins::uniform(Gap));
  float x = area.x + 56;
  float y = area.y;
  for (auto* control : m_buttons) {
    const auto width = control->sizeHint().width;
    if (x + width > area.right()) {
      x = area.x;
      y += 36;
    }
    control->setGeometry({x, y, width, 28});
    x += width + Gap;
  }
  const float top = y + 64;
  m_splitter->setGeometry({area.x, top, area.width, util::max(0.f, area.bottom() - top - 30)});
  arrangePreview();
}

void LayoutEditor::arrangePreview() {
  const auto handle = m_splitter->handleRect();
  const auto area = m_splitter->geometry();
  const float logHeight = util::min(146.f, area.height * .4f);
  m_preview->setGeometry({handle.right() + Gap, area.y, util::max(0.f, area.right() - handle.right() - Gap), area.height - logHeight});
  m_source->setGeometry({area.x, area.y, util::max(0.f, handle.x - area.x - Gap), area.height});
}

bool LayoutEditor::setSource(std::string source) {
  m_history.clear();
  m_position = 0;
  m_source->setText(std::move(source));
  return m_valid;
}

std::string_view LayoutEditor::source() const { return m_source->text(); }

void LayoutEditor::refresh(std::string_view source) {
  if (!m_restoring) {
    if (!m_history.empty()) {
      if (m_history[m_position] == source)
        return;
      m_history.resize(m_position + 1);
    }
    m_history.emplace_back(source);
    if (m_history.size() > MaxHistory)
      m_history.pop_front();
    m_position = m_history.size() - 1;
  }
  m_undo->setEnabled(m_position > 0);
  m_redo->setEnabled(m_position + 1 < m_history.size());
  DiagnosticBag diagnostics(DiagnosticBag::Sink{});
  m_valid = m_preview->load(source, diagnostics);
  m_error = diagnostics.lastError();
  for (auto* button : m_buttons)
    if (button != m_undo && button != m_redo)
      button->setEnabled(m_valid);
  if (m_valid)
    m_events.clear();
  sourceChanged.emit(source);
}

bool LayoutEditor::undo() {
  if (m_position == 0)
    return false;
  m_restoring = true;
  m_source->setText(m_history[--m_position]);
  m_restoring = false;
  return true;
}

bool LayoutEditor::redo() {
  if (m_position + 1 >= m_history.size())
    return false;
  m_restoring = true;
  m_source->setText(m_history[++m_position]);
  m_restoring = false;
  return true;
}

void LayoutEditor::insert(std::string_view type) {
  auto root = Json::parse(source(), nullptr, false);
  if (!m_valid || root.is_discarded())
    return;
  Json node;
  if (type == "Label")
    node = "Label";
  else {
    node["type"] = type;
    if (type == "LineEdit")
      node["placeholder"] = "Text";
    else
      node["text"] = type == "PushButton" ? "Button" : "Option";
  }
  if (root.is_array())
    root.push_back(std::move(node));
  else if (root.is_object() && (root.contains("children") || root.empty() || root.value("type", "") == "HBox" || root.value("type", "") == "VBox" || root.value("type", "") == "GroupBox"))
    root["children"].push_back(std::move(node));
  else
    root = Json::array({root, node});
  m_source->setText(formatLayout(root));
}

bool LayoutEditor::load(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file || file.tellg() < 0 || file.tellg() > std::streamoff(MaxFileSize)) {
    m_error = "Cannot open layout or file exceeds 1 MiB";
    return false;
  }
  std::string text(static_cast<size_t>(file.tellg()), '\0');
  if (!file.seekg(0).read(text.data(), std::streamsize(text.size()))) {
    m_error = "Could not read the layout";
    return false;
  }
  return setSource(std::move(text));
}

bool LayoutEditor::save(const std::filesystem::path& path) {
  if (!m_valid)
    return false;
  if (source().size() > MaxFileSize) {
    m_error = "Layout exceeds 1 MiB";
    return false;
  }
  // Stage on the same filesystem so a failed write leaves the original intact.
  auto staging = path;
  staging += ".saving";
  std::error_code ec;
  if (!std::filesystem::create_directory(staging, ec)) {
    m_error = "Could not create a temporary directory beside the layout";
    return false;
  }
  const auto temporary = staging / "layout.json";
  std::ofstream output(temporary, std::ios::binary);
  output << source();
  output.close();
  if (output)
    std::filesystem::rename(temporary, path, ec);
  const bool saved = output && !ec;
  std::filesystem::remove(temporary, ec);
  std::filesystem::remove(staging, ec);
  m_error = saved ? "" : "Could not save the layout";
  return saved;
}

bool LayoutEditor::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled())
    return false;
  if (event.type == KeyTab && (!m_source->isFocused() || event.shift))
    return FocusChain(*this).handleEvent(event);
  if (event.type == KeyEscape && m_source->isFocused()) {
    m_source->setFocused(false);
    return true;
  }
  const Vec2 pointer{event.x, event.y};
  if (event.type == FocusLost || event.type == MouseLeave) {
    m_splitter->handleMouseUp();
    m_splitter->setHovered(false);
    m_source->setHovered(false);
    for (auto* control : m_buttons) {
      if (event.type == FocusLost)
        control->setFocused(false);
      control->setHovered(false);
      control->setPressed(false);
    }
  }
  if (event.type == MouseDown && event.button == 1 && m_splitter->handleMouseDown(pointer))
    return true;
  if (event.type == MouseUp && m_splitter->isDragging()) {
    m_splitter->handleMouseUp();
    return true;
  }
  if (event.type == MouseMove) {
    m_splitter->handleMouseMove(pointer);
    m_source->setHovered(!m_splitter->isDragging() && m_source->geometry().contains(pointer));
    if (m_splitter->isDragging()) {
      arrangePreview();
      return true;
    }
  }
  bool toolbar = false;
  for (auto* control : m_buttons) {
    const bool inside = control->geometry().contains(pointer) && control->isEnabled();
    if ((event.type == KeyEnter || event.type == KeySpace) && control->isFocused() && control->isEnabled()) {
      control->click();
      return true;
    }
    if (event.type == MouseMove)
      control->setHovered(inside);
    if (event.type == MouseDown && event.button == 1) {
      control->setFocused(inside);
      control->setPressed(inside);
      toolbar |= inside;
    }
    if (event.type == MouseUp && event.button == 1 && control->isPressed()) {
      control->setPressed(false);
      if (inside)
        control->click();
      return true;
    }
  }
  const bool edited = m_source->handleEvent(event);
  if (edited && event.type != MouseDown)
    return true;
  return m_preview->handleEvent(event) || edited || toolbar;
}

void LayoutEditor::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible())
    return;
  renderer.pushClipRect(geometry());
  Widget::render(renderer, theme);
  if (m_splitter->isHovered() || m_splitter->isDragging())
    renderer.requestCursor(Cursor::Shape::ResizeHorizontal);
  renderer.popClipRect();
}

void LayoutEditor::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto area = geometry().inset(Margins::uniform(Gap));
  const auto sourceRect = m_source->geometry();
  const auto previewRect = m_preview->geometry();
  renderer.drawText({area.x, area.y + 4}, "Insert", p.textSecondary);
  renderer.drawText({sourceRect.x, sourceRect.y - 25}, "Layout JSON", p.textPrimary);
  renderer.drawText({previewRect.x, previewRect.y - 25}, m_valid ? "Live preview" : "Last valid preview", p.textPrimary);
  renderer.drawRect(previewRect, p.base, p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  const float y = previewRect.bottom() + 30;
  const Rect log{previewRect.x, y, previewRect.width, util::max(0.f, sourceRect.bottom() - y)};
  renderer.drawText({log.x, y - 24}, "Events", p.textPrimary);
  renderer.drawRect(log, p.base, p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  renderer.pushClipRect(log.inset(Margins::uniform(3)));
  if (m_events.empty())
    renderer.drawText({log.x + 10, y + 9}, "Interact with the preview to see events.", p.textSecondary);
  for (size_t i = 0; i < m_events.size(); ++i)
    renderer.drawText({log.x + 10, y + 9 + i * 24}, m_events[i], i == 0 ? p.accent : p.textSecondary);
  renderer.popClipRect();
  renderer.drawText({area.x, area.bottom() - 21}, m_error.empty() ? "Layout valid" : m_error, m_error.empty() ? p.success : p.danger);
}
} // namespace glacier

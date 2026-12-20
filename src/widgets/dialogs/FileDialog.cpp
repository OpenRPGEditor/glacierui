#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "file/FileBrowser.hpp"
#include "file/NativeFileDialog.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/Renderer.hpp"

namespace glacier {
FileDialog::Filter::Filter(std::string_view specification)
: Filter(specification.substr(0, specification.find(';')), specification.contains(';') ? specification.substr(specification.find(';') + 1) : "*") {}

FileDialog::Filter::Filter(std::string_view description, std::string_view patterns)
: label(description) {
  constexpr std::string_view separators = ";, \t\r\n";
  while (!patterns.empty()) {
    auto end = patterns.find_first_of(separators);
    auto suffix = patterns.substr(0, end);
    patterns = end == patterns.npos ? std::string_view{} : patterns.substr(end + 1);
    if (suffix.starts_with("*.")) {
      suffix.remove_prefix(2);
    } else if (suffix.starts_with('.')) {
      suffix.remove_prefix(1);
    }

    if (suffix.empty()) {
      continue;
    }

    if (suffix == "*") {
      extensions = "*";
      return;
    }

    if (!extensions.empty()) {
      extensions += ';';
    }

    extensions += suffix;
  }

  if (extensions.empty()) {
    extensions = "*";
  }
}

std::string FileDialog::Filter::displayName() const {
  std::string result = label + " (";
  std::string_view remaining = extensions;
  while (!remaining.empty()) {
    auto end = remaining.find(';');
    if (remaining != "*") {
      result += "*.";
    }

    result += remaining.substr(0, end);
    if (end == remaining.npos) {
      break;
    }

    result += ' ';
    remaining.remove_prefix(end + 1);
  }

  return result + ')';
}

class FileDialog::Impl {
public:
  explicit Impl(FileDialog& owner)
  : browser(owner) {}

  Options options;
  detail::FileBrowser browser;
  std::shared_ptr<detail::NativeFileDialog> native;
};

FileDialog::FileDialog(Widget* parent)
: Dialog(tr("Open"), {}, parent)
, m_impl(std::make_unique<Impl>(*this)) {
  setOpen(false);
}

FileDialog::~FileDialog() = default;

void FileDialog::open(Options options, render::RenderWindow* owner) {
  if (isOpen()) {
    return;
  }

  if (options.title.empty()) {
    options.title = options.mode == Mode::Directory ? tr("Select Folder") : options.mode == Mode::SaveFile ? tr("Save As") : tr("Open File");
  }

  if (options.directory.empty()) {
    std::error_code error;
    options.directory = std::filesystem::current_path(error);
  }

  setTitle(options.title);
  setOpen(true);
  m_impl->options = std::move(options);
  m_impl->browser.selection.clear();
  m_impl->native = owner && m_impl->options.useNative ? detail::NativeFileDialog::show(*owner, m_impl->options) : nullptr;
  if (!isNative()) {
    m_impl->browser.open(m_impl->options);
  }
}

bool FileDialog::isNative() const {
  return isOpen() && bool(m_impl->native);
}

const std::filesystem::path& FileDialog::selectedPath() const {
  return m_impl->browser.selection;
}

void FileDialog::poll() {
  if (!isNative()) {
    return;
  }

  const auto result = m_impl->native;
  using enum detail::NativeFileDialog::Status;
  switch (result->status.load()) {
  case Waiting:
    return;
  case Failed:
    m_impl->native.reset();
    m_impl->browser.open(m_impl->options);
    break;
  case Cancelled:
    reject();
    break;
  case Selected:
    m_impl->browser.selection = result->path;
    accept();
    break;
  }
}

void FileDialog::handle(const render::InputEvent& event, Rect viewport) {
  if (isOpen() && !isNative()) {
    m_impl->browser.handle(event, viewport);
  }
}

void FileDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen() || isNative()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  m_impl->browser.layout(viewport);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
  m_impl->browser.drawFilterArrow(renderer, theme);
}
} // namespace glacier

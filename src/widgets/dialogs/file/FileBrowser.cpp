#include "FileBrowser.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "NativeFileDialog.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>

namespace glacier::detail {
namespace fs = std::filesystem;

namespace {
std::string folded(std::string text) {
  for (auto& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c += 'a' - 'A';
    }
  }

  return text;
}

bool matches(std::string_view name, std::string_view extensions) {
  while (!extensions.empty()) {
    const auto end = extensions.find(';');
    const auto ext = extensions.substr(0, end);
    if (ext == "*" || (name.size() > ext.size() && name.ends_with(ext) && name[name.size() - ext.size() - 1] == '.')) {
      return true;
    }

    if (end == std::string_view::npos) {
      break;
    }

    extensions.remove_prefix(end + 1);
  }

  return false;
}

std::string fileSize(std::uintmax_t bytes) {
  if (bytes < 1024) {
    return trFormat("{} B", bytes);
  }

  if (bytes < 1024 * 1024) {
    return trFormat("{:.1f} KB", bytes / 1024.);
  }

  return trFormat("{:.1f} MB", bytes / 1048576.);
}
} // namespace

FileBrowser::FileBrowser(FileDialog& dialog)
: m_dialog(dialog) {
  m_back = dialog.emplaceChild<PushButton>();
  m_forward = dialog.emplaceChild<PushButton>();
  m_up = dialog.emplaceChild<PushButton>();
  m_hidden = dialog.emplaceChild<PushButton>();
  m_hidden->setCheckable(true);
  m_path = dialog.emplaceChild<LineEdit>();
  m_locations = dialog.emplaceChild<ListWidget>();
  m_files = dialog.emplaceChild<TableView>();
  m_message = dialog.emplaceChild<Label>();
  m_nameLabel = dialog.emplaceChild<Label>();
  m_name = dialog.emplaceChild<LineEdit>();
  m_type = dialog.emplaceChild<PushButton>();
  m_confirm = dialog.emplaceChild<PushButton>();
  m_cancel = dialog.emplaceChild<PushButton>();
  m_filters = dialog.emplaceChild<ListWidget>();
  m_filters->setVisible(false);
  m_files->rowSelected.connect([this](int row) {
    if (row < 0) {
      return;
    }

    resetConfirmation();
    m_name->setText(pathText(m_entries[row].path.filename()));
    focus(Focus::List);
  });
}

void FileBrowser::open(const FileDialog::Options& options) {
  m_back->setText(tr("Back"));
  m_forward->setText(tr("Forward"));
  m_up->setText(tr("Up"));
  m_hidden->setText(tr("Hidden"));
  m_cancel->setText(tr("Cancel"));
  m_files->setHeaders({tr("Name"), tr("Type"), tr("Size")});
  m_options = options;
  m_history.clear();
  m_directory.clear();
  m_places.clear();
  m_locations->clear();
  m_filters->clear();
  m_filters->setVisible(false);
  m_index = -1;
  m_filter = 0;
  const bool directory = options.mode == FileDialog::Mode::Directory;
  m_nameLabel->setText(directory ? tr("Folder") : tr("File name"));
  m_type->setVisible(!directory);
  if (m_options.filters.empty()) {
    m_options.filters.push_back({tr("All files"), "*"});
  }

  for (const auto& filter : m_options.filters) {
    m_filters->addItem(filter.displayName());
  }

  m_type->setText(m_options.filters.front().displayName());
  const auto addPlace = [&](const fs::path& path, std::string label) {
    std::error_code ec;
    if (!path.empty() && fs::is_directory(path, ec) && std::ranges::find(m_places, path) == m_places.end()) {
      m_places.push_back(path);
      m_locations->addItem(std::move(label));
    }
  };
#ifdef _WIN32
  const auto* home = std::getenv("USERPROFILE");
#else
  const auto* home = std::getenv("HOME");
#endif
  if (home) {
    const auto base = fromText(home);
    addPlace(base, tr("Home"));
    addPlace(base / "Desktop", tr("Desktop"));
    addPlace(base / "Documents", tr("Documents"));
    addPlace(base / "Downloads", tr("Downloads"));
  }

  addPlace(options.directory, tr("Starting folder"));
  addPlace(options.directory.root_path(), tr("File system"));
  navigate(options.directory);
  if (m_directory.empty() && !m_places.empty()) {
    navigate(m_places.front());
  }

  m_name->setText(pathText(options.fileName));
  focus(Focus::Name);
}

void FileBrowser::focus(Focus target) {
  m_focus = target;
  m_replace = true;
  m_path->setFocused(target == Focus::Path);
  m_name->setFocused(target == Focus::Name);
  m_files->setFocused(target == Focus::List);
}

void FileBrowser::resetConfirmation() {
  m_overwrite.clear();
  using enum FileDialog::Mode;
  m_confirm->setText(m_options.mode == SaveFile ? tr("Save") : m_options.mode == Directory ? tr("Select") : tr("Open"));
  m_message->setText(m_entries.size() == 1 ? tr("1 item") : trFormat("{} items", m_entries.size()));
}

void FileBrowser::navigate(const fs::path& path, bool record) {
  std::error_code error;
  auto next = fs::canonical(path, error);
  if (error || !fs::is_directory(next, error)) {
    m_message->setText(tr("Folder unavailable"));
    return;
  }

  std::vector<Entry> entries;
  const auto extensions = folded(m_options.filters[m_filter].extensions);
  fs::directory_iterator it(next, error);
  for (; !error && it != fs::directory_iterator{}; it.increment(error)) {
    const auto name = pathText(it->path().filename());
    if (!m_hidden->isChecked() && name.starts_with('.')) {
      continue;
    }

    std::error_code ec;
    const bool directory = it->is_directory(ec);
    if (!directory && (m_options.mode == FileDialog::Mode::Directory || !it->is_regular_file(ec) || !matches(folded(name), extensions))) {
      continue;
    }

    const auto bytes = directory ? 0 : it->file_size(ec);
    entries.push_back({it->path(), directory, ec ? 0 : bytes});
  }

  if (error) {
    m_message->setText(error.message());
    return;
  }

  std::ranges::sort(entries, [](const auto& a, const auto& b) {
    if (a.directory != b.directory) {
      return a.directory;
    }

    return a.path.filename() < b.path.filename();
  });

  if (record && m_directory != next) {
    m_history.resize(++m_index);
    m_history.push_back(next);
  }

  m_back->setEnabled(m_index > 0);
  m_forward->setEnabled(m_index + 1 < int(m_history.size()));
  m_up->setEnabled(next != next.root_path());
  m_directory = next;
  m_path->setText(pathText(next));
  m_files->clearRows();
  m_entries = std::move(entries);
  const auto folderLabel = tr("Folder");
  const auto fileLabel = tr("File");
  for (const auto& entry : m_entries) {
    const auto extension = pathText(entry.path.extension());
    m_files->addRow({pathText(entry.path.filename()), entry.directory ? folderLabel : extension.empty() ? fileLabel : extension.substr(1), entry.directory ? "" : fileSize(entry.size)});
  }

  m_name->setText({});
  resetConfirmation();
}

void FileBrowser::setFilter(int index) {
  if (index < 0 || index >= int(m_options.filters.size())) {
    return;
  }

  auto name = fromText(m_name->text());
  const auto& next = m_options.filters[index];
  if (m_options.mode == FileDialog::Mode::SaveFile && !name.empty() && next.extensions != "*" && matches(folded(pathText(name)), folded(m_options.filters[m_filter].extensions)) &&
      !matches(folded(pathText(name)), folded(next.extensions))) {
    name.replace_extension(next.extensions.substr(0, next.extensions.find(';')));
  }

  m_filter = index;
  m_type->setText(next.displayName());
  navigate(m_directory, false);
  m_name->setText(pathText(name));
}

void FileBrowser::confirm() {
  using enum FileDialog::Mode;
  if (m_focus == Focus::Path) {
    navigate(m_directory / fromText(m_path->text()));
    focus(Focus::Name);
    return;
  }

  auto path = m_directory;
  if (!m_name->text().empty()) {
    path /= fromText(m_name->text());
  } else if (m_options.mode != Directory) {
    m_message->setText(tr("Enter a file name"));
    return;
  }

  std::error_code error;
  if (fs::is_directory(path, error)) {
    if (m_options.mode != Directory) {
      navigate(path);
      focus(Focus::Name);
      return;
    }
  } else if (m_options.mode == Directory || m_options.mode == OpenFile) {
    if (m_options.mode == Directory || !fs::is_regular_file(path, error)) {
      m_message->setText(tr("The selected item is unavailable"));
      return;
    }
  } else {
    if (!fs::is_directory(path.parent_path(), error) || path.filename().empty()) {
      m_message->setText(tr("Choose an existing folder"));
      return;
    }

    if (fs::exists(path, error)) {
      if (!fs::is_regular_file(path, error)) {
        m_message->setText(tr("Choose a regular file"));
        return;
      }

      if (path != m_overwrite) {
        m_overwrite = path;
        m_message->setText(tr("This file already exists. Replace it?"));
        m_confirm->setText(tr("Replace"));
        return;
      }
    } else if (error) {
      m_message->setText(error.message());
      return;
    }
  }

  selection = path;
  m_dialog.accept();
}

void FileBrowser::drawFilterArrow(render::Renderer& renderer, const Theme& theme) const {
  if (!m_type->isVisible()) {
    return;
  }

  const auto area = m_type->geometry();
  const float x = area.right() - 15;
  const float y = area.y + area.height / 2;
  renderer.drawLine({x - 4, y - 2}, {x, y + 2}, theme.palette.textSecondary);
  renderer.drawLine({x, y + 2}, {x + 4, y - 2}, theme.palette.textSecondary);
}

void FileBrowser::layout(Rect viewport) {
  m_dialog.layoutIn(viewport, {780, 510});
  const auto g = m_dialog.contentsRect().inset(Margins::uniform(12));
  const float left = g.width > 520 ? 154 : 0;
  m_locations->setVisible(left > 0);
  const float top = g.y + 38;
  const float height = util::max(1.f, g.height - 146);
  m_locations->setGeometry({g.x, top, left - 8, height});
  m_files->setGeometry({g.x + left, top, g.width - left, height});
  m_back->setGeometry({g.x, g.y, 56, 28});
  m_forward->setGeometry({g.x + 62, g.y, 78, 28});
  m_up->setGeometry({g.x + 146, g.y, 42, 28});
  m_path->setGeometry({g.x + 196, g.y, util::max(1.f, g.width - 276), 28});
  m_hidden->setGeometry({g.right() - 74, g.y, 74, 28});
  m_message->setGeometry({g.x, g.bottom() - 105, g.width, 24});
  m_nameLabel->setGeometry({g.x, g.bottom() - 73, 78, 28});
  const float filter = m_type->isVisible() ? util::min(282.f, g.width * .42f) : 0;
  m_name->setGeometry({g.x + 82, g.bottom() - 73, util::max(1.f, g.width - 88 - filter), 28});
  m_type->setGeometry({g.right() - filter, g.bottom() - 73, filter, 28});
  const float popup = util::min(height, m_filters->count() * 22.f + 6);
  m_filters->setGeometry({g.right() - filter, g.bottom() - 75 - popup, filter, popup});
  m_footer.layout({g.x, g.bottom() - 34, g.width, 34}, {m_confirm, m_cancel, nullptr});
}

void FileBrowser::handle(const render::InputEvent& e, Rect viewport) {
  using enum render::InputEventType;
  layout(viewport);
  const Vec2 pos{e.x, e.y};
  if (e.type == MouseMove) {
    m_pointer = pos;
  }

  if (m_filters->isVisible()) {
    if (e.type == MouseWheel) {
      m_filters->handleWheel(e.y, m_pointer);
    }

    if (e.type == MouseMove) {
      m_filters->handleMouseMove(pos);
    }

    if (e.type == KeyDown || e.type == KeyUp) {
      m_filters->setCurrentRow(util::clamp(m_filters->currentRow() + (e.type == KeyDown ? 1 : -1), 0, int(m_filters->count()) - 1));
    }

    if (e.type == MouseDown || e.type == KeyEscape || e.type == KeyEnter) {
      if (e.type == KeyEnter) {
        setFilter(m_filters->currentRow());
      }

      m_filters->setVisible(false);
      if (e.type == MouseDown) {
        setFilter(m_filters->rowAt(pos));
      }
    }

    return;
  }

  if (e.type == KeyEscape) {
    m_dialog.reject();
    return;
  }

  if (m_dialog.handleMove(e, viewport)) {
    return;
  }

  if (e.type == MouseWheel) {
    m_files->handleWheel(e.y, m_pointer);
    return;
  }

  if (e.type == MouseMove) {
    m_files->handleMouseMove(pos);
    m_locations->handleMouseMove(pos);
    for (auto* button : {m_back, m_forward, m_up, m_hidden, m_type, m_confirm, m_cancel}) {
      button->setHovered(button->geometry().contains(pos));
    }

    return;
  }

  if (e.type == MouseDown && e.button == 1) {
    const auto hit = [&](Widget* w) {
      return w->isVisible() && w->isEnabled() && w->geometry().contains(pos);
    };

    if (hit(m_cancel)) {
      m_dialog.reject();
    } else if (hit(m_confirm)) {
      confirm();
    } else if (hit(m_back)) {
      navigate(m_history[--m_index], false);
    } else if (hit(m_forward)) {
      navigate(m_history[++m_index], false);
    } else if (hit(m_up)) {
      navigate(m_directory.parent_path());
    } else if (hit(m_hidden)) {
      m_hidden->click();
      navigate(m_directory, false);
    } else if (hit(m_path)) {
      focus(Focus::Path);
    } else if (hit(m_name)) {
      focus(Focus::Name);
    } else if (hit(m_type)) {
      m_filters->setVisible(true);
      m_filters->setCurrentRow(m_filter);
    } else if (hit(m_locations) && m_locations->handleClick(pos)) {
      navigate(m_places[m_locations->currentRow()]);
    } else if (hit(m_files) && m_files->handleClick(pos)) {
      focus(Focus::List);
      if (e.clicks >= 2) {
        const auto& entry = m_entries[m_files->selectedRow()];
        if (entry.directory) {
          navigate(entry.path);
        } else {
          confirm();
        }
      }
    }

    return;
  }

  if (e.type == KeyTab) {
    focus(Focus((int(m_focus) + (e.shift ? 2 : 1)) % 3));
    return;
  }

  if (e.type == KeyEnter) {
    confirm();
    return;
  }

  if ((e.type == KeyDown || e.type == KeyUp) && !m_entries.empty()) {
    const int next = m_files->selectedRow() + (e.type == KeyDown ? 1 : -1);
    m_files->setSelectedRow(util::clamp(next, 0, int(m_entries.size()) - 1));
    focus(Focus::List);
    return;
  }

  if (e.type == KeyBackspace && m_focus == Focus::List) {
    navigate(m_directory.parent_path());
    return;
  }

  if (e.type != TextInput && e.type != KeyBackspace && e.type != KeyDelete) {
    return;
  }

  if (m_focus == Focus::List) {
    focus(Focus::Name);
  }

  auto* field = m_focus == Focus::Path ? m_path : m_name;
  std::string value = m_replace ? std::string{} : std::string(field->text());
  m_replace = false;
  if (e.type == TextInput) {
    value += e.text;
  } else if (!value.empty()) {
    size_t end = value.size() - 1;
    while (end && (value[end] & 0xc0) == 0x80) {
      --end;
    }

    value.resize(end);
  }

  resetConfirmation();
  field->setText(std::move(value));
}
} // namespace glacier::detail

#include "glacier/core/Application.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/views/TableView.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "File dialog check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

bool listed(const glacier::FileDialog& dialog, std::string_view name) {
  for (const auto& child : dialog.children()) {
    const auto* table = dynamic_cast<const glacier::TableView*>(child.get());
    if (!table) {
      continue;
    }

    for (int row = 0; row < table->rowCount(); ++row) {
      for (int column = 0; column < table->columnCount(); ++column) {
        if (table->cellText(row, column).contains(name)) {
          return true;
        }
      }
    }
  }

  return false;
}
} // namespace

int main() {
  glacier::FileDialog::Filter pair = "C++ source pair;*.hpp *.cpp";
  require(pair.extensions == "hpp;cpp" && pair.displayName() == "C++ source pair (*.hpp *.cpp)");
  require(glacier::FileDialog::Filter("All files;*.*").displayName() == "All files (*)");
  using enum glacier::render::InputEventType;
  using enum glacier::FileDialog::Mode;

  glacier::Application application("FileDialogTest");
  std::error_code error;
  const auto temp = fs::temp_directory_path(error);
  require(!error);
  const auto root = temp / ("glacier-files-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  require(fs::create_directory(root, error));
  require(fs::create_directory(root / "forms", error));
  const fs::path unicodeName(u8"café.json");
  for (const auto& file : {root / "layout.json", root / "panel.GRC", root / "notes.txt", root / "forms" / unicodeName}) {
    require(bool(std::ofstream(file) << "original"));
  }

  glacier::FileDialog dialog;
  std::vector<glacier::DialogCode> results;
  dialog.finished.connect([&](glacier::DialogCode result) {
    require(!dialog.isOpen() && dialog.result() == result);
    require((result == glacier::DialogCode::Accepted) == !dialog.selectedPath().empty());
    results.push_back(result);
  });

  const auto send = [&](glacier::render::InputEventType type, std::string text = {}) {
    dialog.handle({.type = type, .text = std::move(text)}, {0, 0, 1000, 720});
  };

  const auto open = [&](glacier::FileDialog::Mode mode, fs::path name = {}, std::string extensions = "*") {
    glacier::FileDialog::Options options;
    options.mode = mode;
    options.directory = root;
    options.fileName = std::move(name);
    options.filters = {{"Files", std::move(extensions)}};
    dialog.open(std::move(options));
    dialog.poll();
    require(dialog.isOpen() && !dialog.isNative() && dialog.selectedPath().empty());
  };

  // Opening the filter popup by pointer must keep keyboard navigation inside it.
  const glacier::FileDialog::Filter layout = "Layouts;*.json";
  const glacier::FileDialog::Filter cSource = "C source pair;*.h *.c";
  glacier::FileDialog::Options save;
  save.mode = SaveFile;
  save.directory = root;
  save.filters = {layout, pair, cSource};
  save.fileName = "untitled.json";
  save.useNative = false;
  dialog.open(save);
  dialog.poll();
  require(listed(dialog, "layout.json"));
  send(TextInput, "project.panel.json");
  const auto openFilters = [&](std::string_view label) {
    send(MouseMove);
    const glacier::PushButton* button = nullptr;
    for (const auto& child : dialog.children()) {
      const auto* item = dynamic_cast<const glacier::PushButton*>(child.get());
      if (item && item->text() == label) {
        button = item;
      }
    }

    require(button && button->isVisible());
    const auto point = glacier::util::rectCenter(button->geometry());
    dialog.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, {0, 0, 1000, 720});
  };

  openFilters(layout.displayName());
  send(KeyDown);
  send(KeyEnter);
  require(dialog.isOpen() && dialog.selectedPath().empty() && !listed(dialog, "layout.json"));
  openFilters(pair.displayName());
  send(KeyDown);
  send(KeyEscape);
  require(dialog.isOpen());
  const auto accept = [&](const fs::path& path) {
    const auto count = results.size();
    send(KeyEnter);
    require(results.size() == count + 1 && results.back() == glacier::DialogCode::Accepted);
    require(dialog.selectedPath().filename() == path.filename());
    require(fs::equivalent(dialog.selectedPath().parent_path(), path.parent_path(), error));
    send(KeyEnter);
    dialog.poll();
    require(results.size() == count + 1);
  };

  accept(root / "project.panel.hpp");

  dialog.open(save);
  dialog.poll();
  send(TextInput, "edited.json");
  openFilters(layout.displayName());
  send(KeyDown);
  send(KeyDown);
  send(KeyEnter);
  openFilters(cSource.displayName());
  send(KeyUp);
  send(KeyEnter);
  accept(root / "edited.hpp");

  open(OpenFile, "layout.json", "json;grc");
  require(listed(dialog, "layout.json") && listed(dialog, "panel.GRC") && !listed(dialog, "notes.txt"));
  accept(root / "layout.json");

  // Filters control the listing. An explicitly typed existing file is still valid.
  open(OpenFile, {}, "json");
  send(TextInput, "discard");
  send(KeySelectAll);
  send(TextInput, "notes.txt");
  accept(root / "notes.txt");

  open(OpenFile, "layout.json");
  require(listed(dialog, "notes.txt"));
  send(TextInput, "forms");
  send(KeyEnter);
  require(dialog.isOpen() && dialog.selectedPath().empty());
  send(TextInput, "caf\xc3\xa9.json");
  accept(root / "forms" / unicodeName);

  open(OpenFile, "missing.json");
  send(KeyEnter);
  require(dialog.isOpen() && dialog.selectedPath().empty());
  const auto cancel = [&] {
    const auto count = results.size();
    send(KeyEscape);
    require(results.size() == count + 1 && results.back() == glacier::DialogCode::Rejected);
  };

  cancel();

  open(Directory);
  accept(root);

  open(SaveFile, "layout.json");
  send(KeyEnter);
  require(dialog.isOpen() && dialog.selectedPath().empty());
  accept(root / "layout.json");
  std::ifstream original(root / "layout.json");
  std::string contents;
  require(bool(original >> contents) && contents == "original");
  original.close();

  open(SaveFile, "layout.json");
  send(TextInput, "new.json");
  accept(root / "new.json");
  require(!fs::exists(root / "new.json", error) && !error);

  open(SaveFile, "layout.json");
  send(KeyEnter);
  cancel();
  open(SaveFile, "layout.json");
  send(KeyEnter);
  require(dialog.isOpen());
  cancel();

  require(fs::remove_all(root, error) > 0 && !error);
}

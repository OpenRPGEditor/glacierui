#pragma once

#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"

namespace glacier {
class Label;
class LineEdit;
class TableView;
class ListWidget;
namespace detail {
class FileBrowser {
public:
  explicit FileBrowser(FileDialog& dialog);
  void open(const FileDialog::Options& options);
  void layout(Rect viewport);
  void drawFilterArrow(render::Renderer& renderer, const Theme& theme) const;
  void handle(const render::InputEvent& event, Rect viewport);
  std::filesystem::path selection;

private:
  struct Entry {
    std::filesystem::path path;
    bool directory{};
    std::uintmax_t size{};
  };
  enum class Focus { Path, List, Name };
  void focus(Focus target);
  void navigate(const std::filesystem::path& path, bool record = true);
  void confirm();
  void resetConfirmation();
  void setFilter(int index);

  FileDialog& m_dialog;
  FileDialog::Options m_options;
  std::filesystem::path m_directory, m_overwrite;
  std::vector<Entry> m_entries;
  std::vector<std::filesystem::path> m_places, m_history;
  int m_index = -1, m_filter = 0;
  Focus m_focus = Focus::Name;
  bool m_replace = false;
  Vec2 m_pointer{};
  DialogButtonBox m_footer;
  LineEdit *m_path, *m_name;
  TableView* m_files;
  ListWidget *m_locations, *m_filters;
  Label *m_message, *m_nameLabel;
  PushButton *m_back, *m_forward, *m_up, *m_hidden, *m_type, *m_confirm, *m_cancel;
};
} // namespace detail
} // namespace glacier

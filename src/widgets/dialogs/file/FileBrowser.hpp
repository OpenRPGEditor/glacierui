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

  enum class Focus {
    Path,
    List,
    Name
  };

  void focus(Focus target);
  void navigate(const std::filesystem::path& path, bool record = true);
  void confirm();
  void resetConfirmation();
  void setFilter(int index);

  FileDialog& m_dialog;
  FileDialog::Options m_options;
  std::filesystem::path m_directory;
  std::filesystem::path m_overwrite;
  std::vector<Entry> m_entries;
  std::vector<std::filesystem::path> m_places;
  std::vector<std::filesystem::path> m_history;
  int m_index = -1;
  int m_filter = 0;
  Focus m_focus = Focus::Name;
  bool m_replace = false;
  Vec2 m_pointer{};
  DialogButtonBox m_footer;
  LineEdit* m_path;
  LineEdit* m_name;
  TableView* m_files;
  ListWidget* m_locations;
  ListWidget* m_filters;
  Label* m_message;
  Label* m_nameLabel;
  PushButton* m_back;
  PushButton* m_forward;
  PushButton* m_up;
  PushButton* m_hidden;
  PushButton* m_type;
  PushButton* m_confirm;
  PushButton* m_cancel;
};
} // namespace detail
} // namespace glacier

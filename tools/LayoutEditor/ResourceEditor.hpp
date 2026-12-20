#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/ToolTip.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>

namespace glacier {

class ResourceEditor {
public:
  explicit ResourceEditor(render::RenderWindow& window);

  void trackToolTips(ToolTip& tips) const {
    tips.track(m_tools);
    tips.track(m_form);
  }

  void translateToolTips() {
    m_new.setToolTip(tr("Create a resource manifest"));
    m_open.setToolTip(tr("Open an existing resource manifest"));
    m_save.setToolTip(tr("Save the resource manifest"));
    m_add.setToolTip(tr("Add a file to the selected group"));
    m_group.setToolTip(tr("Create a group under the current prefix"));
    m_remove.setToolTip(tr("Remove the selected entry from the manifest"));
  }

  bool open(const std::filesystem::path& file);
  bool save();
  bool addFile(const std::filesystem::path& source);
  void addGroup();
  void remove();
  void layout(Rect viewport);
  void handle(const render::InputEvent& event);
  void render(render::Renderer& renderer, const Theme& theme);

  [[nodiscard]] bool modal() const {
    return m_dialog.isOpen();
  }

  [[nodiscard]] bool dirty() const noexcept {
    return m_dirty;
  }

  [[nodiscard]] const std::filesystem::path& file() const noexcept {
    return m_file;
  }

  [[nodiscard]] const std::string& message() const noexcept {
    return m_message;
  }

  [[nodiscard]] bool hasPreview() const {
    return !m_image.isNull();
  }

private:
  using Json = nlohmann::ordered_json;
  using Index = std::vector<std::size_t>;
  enum class Request {
    Open,
    New,
    Add
  };

  void choose(Request request);
  void rebuild(const Index& selection);
  void inspect(int row);
  void edit(const JsonLayoutEvent& event);
  void changed();
  Json& entry(const Index& index);
  Index group() const;
  std::filesystem::path source(const Index& index) const;

  render::RenderWindow& m_window;
  ToolBar m_tools;
  Action m_new;
  Action m_open;
  Action m_save;
  Action m_add;
  Action m_group;
  Action m_remove;
  FileDialog m_dialog;
  Request m_request{};
  TreeView m_tree;
  JsonLayout m_form;
  Image m_image;
  Json m_root;
  std::vector<Index> m_rows;
  Index m_selected;
  std::filesystem::path m_file;
  std::string m_message;
  Rect m_viewport;
  Rect m_preview;
  bool m_dirty{};
  bool m_confirmDiscard{};
};
} // namespace glacier

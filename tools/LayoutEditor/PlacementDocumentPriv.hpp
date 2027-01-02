#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"

#include <filesystem>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace glacier {
class PlacementDocument {
  using Json = nlohmann::ordered_json;
  using Path = std::filesystem::path;

public:
  static bool matches(const Path& file) {
    const auto name = file.filename().string();
    return name.ends_with(".horizontal.ui.json") || name.ends_with(".vertical.ui.json");
  }

  bool open(const Path& path, LayoutEditor& editor, std::string& source) {
    namespace fs = std::filesystem;
    std::error_code error;
    const auto directory = fs::canonical(path.parent_path().empty() ? Path{"."} : path.parent_path(), error);
    if (error) {
      return false;
    }

    m_file = directory / path.filename();
    // Search.android.horizontal.ui.json first uses Search.android.ui.json.
    const auto stem = path.filename().stem().stem().stem();
    auto sibling = directory / stem;
    sibling += ".ui.json";
    if (fs::symlink_status(sibling, error).type() == fs::file_type::not_found && stem.has_extension()) {
      sibling = directory / stem.stem();
      sibling += ".ui.json";
    }

    m_form = sibling;
    m_original = read(m_file);
    m_base = read(m_form);
    if (m_original.empty() || m_base.empty()) {
      return false;
    }

    LayoutEditor preview;
    preview.preview().factory() = editor.preview().factory();
    DiagnosticBag diagnostics(DiagnosticBag::Sink{});
    if (!preview.openSource(m_base, m_form) || !preview.preview().reflow(m_original, diagnostics)) {
      return false;
    }

    auto expanded = parse(m_original);
    if (!transform(expanded, false)) {
      return false;
    }

    source = expanded.dump(2);
    return preview.openSource(source, m_file);
  }

  [[nodiscard]] const Path& file() const noexcept {
    return m_file;
  }

  bool save(LayoutEditor& editor, std::string& message) {
    if (read(m_form) != m_base || read(m_file) != m_original) {
      message = tr("The form or its placement changed on disk. Reload before saving.");
      return false;
    }

    auto placement = parse(editor.source());
    if (!transform(placement, true)) {
      message = tr("Only layout changes can be saved here. Edit controls and connections in the base form.");
      return false;
    }

    // Use the normal editor writer for its size limit and atomic replacement.
    LayoutEditor writer;
    writer.preview().factory() = editor.preview().factory();
    DiagnosticBag diagnostics(DiagnosticBag::Sink{});
    const auto output = placement.dump(2);
    if (!writer.openSource(m_base, m_form) || !writer.preview().reflow(output, diagnostics)) {
      message = tr("The new arrangement does not fit the base form.");
      return false;
    }

    if (!writer.setSource(output) || !writer.save(m_file)) {
      message = writer.error();
      return false;
    }

    m_original = writer.source();
    return true;
  }

private:
  static std::string read(const Path& file) {
    namespace fs = std::filesystem;
    constexpr auto maxBytes = 1024UZ * 1024;
    std::error_code error;
    if (!fs::is_regular_file(fs::symlink_status(file, error))) {
      return {};
    }

    const auto length = fs::file_size(file, error);
    if (error || length > maxBytes) {
      return {};
    }

    std::ifstream input(file, std::ios::binary);
    std::string text(length, '\0');
    if (!input.read(text.data(), static_cast<std::streamsize>(length)) || input.peek() != std::char_traits<char>::eof() || input.bad()) {
      return {};
    }

    return text;
  }

  static Json parse(std::string_view source) {
    auto data = Json::parse(source, nullptr, false);
    if (data.is_array()) {
      return Json{{"children", std::move(data)}};
    }

    return data;
  }

  // Expand only groups explicitly arranged in the placement. On save, compare
  // everything outside those placement fields against the original controls.
  bool transform(Json& document, bool saving) const {
    const auto base = parse(m_base);
    const auto original = parse(m_original);

    struct Node {
      const Json* form;
      const Json* layout;
      Json* edit;
    };

    std::vector<Node> queue{{.form = &base, .layout = &original, .edit = &document}};
    for (size_t index = 0; index < queue.size(); ++index) {
      const auto [form, layout, edit] = queue.at(index);
      if (!form->is_object() || !layout->is_object() || !edit->is_object()) {
        return false;
      }

      const bool group = layout->contains("children");
      Json common = *form;
      Json fields = Json::object();
      const auto transfer = [&](const char* key) {
        common.erase(key);
        if (edit->contains(key)) {
          fields.emplace(key, Json(edit->at(key)));
          edit->erase(key);
        }
      };
      if (index == 0 && edit->contains("id") && edit->at("id") != form->value("id", "")) {
        return false;
      }

      if (index != 0 || layout->contains("id")) {
        transfer("id");
      }

      if (index != 0) {
        for (const auto* key : {"stretch", "x", "y"}) {
          transfer(key);
        }
      }

      if (group) {
        const auto type = form->value("type", "");
        if (type != "GroupBox" && type != "HeaderedGroupBox") {
          transfer("type");
        } else if (!saving && edit->contains("type") && edit->at("type") == type) {
          edit->erase("type");
        }

        for (const auto* key : {"columns", "spacing", "padding", "children"}) {
          transfer(key);
        }
      }

      if ((saving && *edit != common) || (!saving && !edit->empty())) {
        return false;
      }

      *edit = saving ? Json::object() : std::move(common);
      edit->update(fields);
      if (!group) {
        continue;
      }

      if (!form->contains("children") || !edit->contains("children") || !edit->at("children").is_array()) {
        return false;
      }

      const auto& controls = form->at("children");
      auto& children = edit->at("children");
      if (children.size() != controls.size()) {
        return false;
      }

      std::unordered_map<std::string, const Json*> views;
      std::unordered_map<std::string, const Json*> placements;
      for (const auto& control : controls) {
        views.emplace(control.value("id", ""), &control);
      }

      for (const auto& entry : layout->at("children")) {
        placements.emplace(entry.value("id", ""), &entry);
      }

      for (auto& child : children) {
        if (!child.is_object() || !child.contains("id") || !child.at("id").is_string()) {
          return false;
        }

        const auto& id = child.at("id").get_ref<const std::string&>();
        const auto view = views.extract(id);
        const auto slot = placements.find(id);
        if (view.empty() || slot == placements.end()) {
          return false;
        }

        queue.push_back({.form = view.mapped(), .layout = slot->second, .edit = &child});
      }
    }

    return true;
  }

  Path m_file;
  Path m_form;
  std::string m_original;
  std::string m_base;
};
} // namespace glacier

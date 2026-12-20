#pragma once

#include "glacier/widgets/dialogs/Dialog.hpp"
#include <filesystem>
#include <memory>

namespace glacier {
class FileDialog final : public Dialog {
public:
  enum class Mode {
    OpenFile,
    SaveFile,
    Directory
  };

  struct Filter {
    Filter() = default;
    Filter(std::string_view description, std::string_view patterns);
    Filter(std::string_view specification);

    Filter(const char* specification)
    : Filter(std::string_view(specification)) {}

    [[nodiscard]] std::string displayName() const;
    std::string label;
    std::string extensions; // Semicolon-separated extensions without dots, or "*".
  };

  struct Options {
    Mode mode = Mode::OpenFile;
    std::string title;
    std::filesystem::path directory;
    std::filesystem::path fileName;
    std::vector<Filter> filters;
    bool useNative = true;
  };

  explicit FileDialog(Widget* parent = nullptr);
  ~FileDialog() override;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "FileDialog";
  }

  void open(Options options, render::RenderWindow* owner = nullptr);
  void poll();
  void handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme) override;
  [[nodiscard]] bool isNative() const;
  [[nodiscard]] const std::filesystem::path& selectedPath() const;

private:
  class Impl;
  std::unique_ptr<Impl> m_impl;
};
} // namespace glacier

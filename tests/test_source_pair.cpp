#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "LayoutCompiler.hpp"
#include "SourcePair.hpp"

#include <cassert>
#include <chrono>
#include <fstream>

int main(int argc, char** argv) {
  namespace fs = std::filesystem;
  assert(argc == 2);
  auto root = fs::path(argv[1]) / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  fs::create_directories(root / "forms");
  fs::create_directories(root / "generated");
  fs::create_directory(root / ".git");
  const auto layout = root / "forms" / "Panel.ui.json";
  glacier::SourcePair pair(layout);
  glacier::LayoutEditor editor;
  assert(editor.setSource(R"([{"id":"label","text":"Volume"}])"));
  const auto header = root / "generated" / "Panel.hpp";
  const auto name = pair.relativeHeader(header);
  assert(name == "generated/Panel.hpp");
  assert(pair.find(name).empty());
  assert(editor.setSourceHeader(name));
  assert(editor.sourceHeader() == name && editor.preview().widget("label"));
  assert(editor.undo() && editor.sourceHeader().empty());
  assert(editor.redo() && editor.sourceHeader() == name);
  assert(editor.save(layout));
  std::string error;
  assert(glacier::compileLayoutPair(editor.source(), header, "CustomPanel", error));
  assert(glacier::SourcePair::symbol(header) == "CustomPanel");
  assert(pair.find(name) == header);
  assert(pair.find(header.string()).empty() && pair.find("../generated/Panel.hpp").empty());
  assert(pair.find("forms/../generated/Panel.hpp").empty());
  const auto moved = root.parent_path() / (root.filename().string() + "-moved");
  fs::rename(root, moved);
  auto reopened = moved / "forms" / "Panel.ui.json";
  assert(editor.load(reopened));
  glacier::SourcePair relocated(reopened);
  assert(relocated.find(editor.sourceHeader()) == moved / "generated" / "Panel.hpp");
  const auto source = moved / "generated" / "Panel.cpp";
  std::ofstream(source) << "// hand-written";
  assert(relocated.find(name).empty());
  fs::remove(source);
  assert(relocated.find(name).empty());
  auto c = moved / "forms" / "Panel.h";
  assert(glacier::compileLayoutPair(editor.source(), c, "Panel", error));
  assert(relocated.find("") == c);
  assert(glacier::compileLayoutPair(editor.source(), moved / "forms" / "Panel.hpp", "Panel", error));
  assert(relocated.find("").empty());
  assert(editor.setSource(R"({"type":"Label","text":"A"})"));
  assert(editor.setSourceHeader(name));
  editor.addSpring();
  assert(editor.isValid() && editor.sourceHeader() == name);
  fs::remove_all(moved);
}

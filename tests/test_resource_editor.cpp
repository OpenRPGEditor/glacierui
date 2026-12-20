#include "glacier/render/Renderer.hpp"
#include "ResourceEditor.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>

namespace {
void check(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Resource editor check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main(int argc, char** argv) {
  using enum glacier::render::InputEventType;
  namespace fs = std::filesystem;
  using Json = nlohmann::ordered_json;
  check(argc == 3);
  const fs::path manifest = argv[1];
  const fs::path icon = argv[2];
  const auto bad = manifest.parent_path() / "invalid.grc";
  const auto read = [&] {
    std::ifstream input(manifest);
    return Json::parse(input, nullptr, false);
  };

  const auto nested = Json::parse(R"({
    "zMetadata":{"z":1,"a":2},
    "prefix":"/ui",
    "project":"keep",
    "files":[{"prefix":"icons","files":["a.png",{"path":"b.svg","alias":"ok.svg","embed":false}]},
             {"path":"no-file","embed":false}]
  })",
                                  nullptr, false);
  std::ofstream(manifest) << nested;
  std::ofstream(bad) << R"({"files":[{"path":false}]})";
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  glacier::ResourceEditor editor(renderer.window());
  check(editor.open(manifest));
  editor.layout({0, 0, 1000, 700});
  check(editor.save() && read().dump() == nested.dump());
  check(!editor.open(bad) && editor.file() == manifest);
  const auto click = [&](float x, float y) {
    editor.handle({.type = MouseMove, .x = x, .y = y});
    editor.handle({.type = MouseDown, .x = x, .y = y, .button = 1});
    editor.handle({.type = MouseUp, .x = x, .y = y, .button = 1});
  };

  // Toolbar, top margin and header precede the root, group, then first file.
  click(120, 120);
  editor.handle({.type = KeyTab});
  editor.handle({.type = TextInput, .text = ".backup"});
  editor.handle({.type = KeyTab});
  editor.handle({.type = KeySpace});
  check(editor.dirty() && editor.save());
  const auto edited = read();
  const auto& file = edited["files"][0]["files"][0];
  check(file.is_object() && file.value("alias", "") == "a.png.backup" && file["embed"] == "drop");
  check(edited["project"] == "keep" && edited["files"][0]["files"][1] == nested["files"][0]["files"][1]);
  for (const auto* value : {"dev", "embed", "drop"}) {
    editor.handle({.type = KeySpace});
    check(editor.save());
    check(read()["files"][0]["files"][0]["embed"] == value);
  }

  check(read() == edited);
  editor.addGroup();
  check(editor.addFile(icon) && editor.hasPreview());
  check(editor.save());
  const auto grouped = read();
  check(grouped["files"][0]["files"][2]["files"][0]["alias"] == icon.filename().string());
  check(editor.addFile(icon));
  check(!editor.save() && read() == grouped);
  editor.remove();
  editor.remove();
  check(editor.save() && read() == edited);
  check(editor.open(manifest));
  editor.layout({0, 0, 1000, 700});
  click(120, 99);
  editor.handle({.type = KeyLeft});
  editor.handle({.type = KeyDown});
  editor.handle({.type = KeyDelete});
  check(editor.save());
  auto collapsed = edited;
  collapsed["files"].erase(1);
  check(read() == collapsed);
}

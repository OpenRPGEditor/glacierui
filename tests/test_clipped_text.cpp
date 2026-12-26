#include "glacier/core/Font.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include "TestSupport.hpp"
#include <string>
#include <string_view>

namespace {
namespace render = glacier::render;

void compare(render::Renderer& renderer, std::string_view text, const glacier::Rect& clip, glacier::Vec2 origin) {
  const auto theme = glacier::Theme::dark();
  const auto& font = glacier::FontManager::current().defaultFont();
  const auto size = renderer.measureText(text, font);
  CHECK(renderer.measureText(text) == size);
  CHECK(glacier::measureDefaultText(text) == size);
  CHECK(glacier::measureDefaultText(text) == size);

  const auto draw = [&](bool cached, glacier::Color ink) {
    renderer.beginFrame(theme);
    renderer.pushClipRect(clip);
    if (cached) {
      renderer.drawText(origin, text, ink);
    } else {
      renderer.drawText(origin, text, ink, font);
    }

    renderer.popClipRect();
    renderer.endFrame(false);
  };

  draw(true, theme.palette.accent);
  draw(true, theme.palette.textPrimary);
  const auto cached = renderer.drawList();
  draw(false, theme.palette.textPrimary);
  const auto& expected = renderer.drawList();
  CHECK(cached.indices == expected.indices);
  CHECK(cached.vertices.size() == expected.vertices.size());
  for (size_t index = 0; index < expected.vertices.size(); ++index) {
    const auto& vertex = cached.vertices.at(index);
    const auto& other = expected.vertices.at(index);
    CHECK(vertex.position == other.position && vertex.uv == other.uv && vertex.colorABGR == other.colorABGR);
  }
}

void checkTree(render::Renderer& renderer, const std::string& text) {
  const auto theme = glacier::Theme::dark();
  glacier::TreeView tree;
  tree.setHeaders({"Property", "Value"});
  tree.setGeometry({10, 10, 400, 220});
  tree.setFirstColumnWidth(120);
  tree.addRootItem("Hidden").columns = {text};
  tree.addRootItem("Visible").columns = {text};
  const auto row = tree.rowRect(1);
  const glacier::Rect parent{160, row.y + 2, 100, row.height - 4};
  const auto draw = [&](const std::string& content) {
    tree.roots().back().columns = {content};
    renderer.beginFrame(theme);
    renderer.pushClipRect(parent);
    tree.render(renderer, theme);
    CHECK(renderer.currentClipRect() == parent);
    renderer.popClipRect();
    renderer.endFrame(false);
    for (const auto& command : renderer.drawList().commands) {
      const auto& clip = command.clipRect;
      CHECK(clip.x >= parent.x && clip.y >= parent.y && clip.right() <= parent.right() && clip.bottom() <= parent.bottom());
    }

    return renderer.drawList().vertices.size();
  };

  for (const float width : {400.F, 110.F, 340.F}) {
    tree.setGeometry({10, 10, width, 220});
    const auto empty = draw({});
    const auto filled = draw(text);
    CHECK(width > 110 ? filled > empty : filled == empty);
  }
}
} // namespace

int main() {
  render::Renderer renderer({.backend = render::BackendType::Null});
  CHECK(renderer.isValid());
  std::string text;
  for (int index = 0; index < 160; ++index) {
    text += "ffi  á  שלום  لا  日本語  ";
  }

  checkTree(renderer, text);
  auto& fonts = glacier::FontManager::current();
  const auto original = fonts.defaultFont();
  for (const float scale : {1.f, 1.75f, 2.f}) {
    renderer.window().setUserScale(scale);
    constexpr glacier::Rect cell{31, 10, 126, 32};
    constexpr glacier::Vec2 origin{10.5f, 14};
    compare(renderer, text, cell, origin);
    CHECK(!renderer.drawList().vertices.empty());
    compare(renderer, text, cell, {-320.5f, 14});
    compare(renderer, text, cell, origin);

    // A property tree and its focused editor share a run. Selection
    // redraws the editor under changing subclips near the end of the text.
    const glacier::Vec2 tail{.x = cell.right() - renderer.measureText(text).width, .y = 14};
    for (const float inset : {8.5F, 50.F, 12.F, 0.F}) {
      compare(renderer, text, cell, origin);
      compare(renderer, text, cell, tail);
      compare(renderer, text, {.x = cell.x + inset, .y = 13, .width = cell.width - inset, .height = 23}, tail);
      compare(renderer, text, {.x = cell.x - 24, .y = cell.y, .width = cell.width + 24, .height = cell.height}, tail);
    }

    for (const float change : {0.25F, 37.5F, 79.F, 144.75F}) {
      const glacier::Rect resized{change, 10, 160.F - change, 32};
      compare(renderer, text, resized, {-512.F - change, 14.25F});
    }

    // Shrink then grow the clip on one cached run. A combining mark can
    // overlap the right edge even when its pen has already advanced past it.
    for (const float width : {200.F, 1.F, 12.25F, 32.F, 180.F, 300.F}) {
      compare(renderer, text, {.x = 5, .y = 10, .width = width, .height = 32}, origin);
    }

    compare(renderer, text, {0, 90, 128, 40}, origin);
    CHECK(renderer.drawList().vertices.empty());
  }

  auto larger = original;
  larger.pointSize += 4;
  CHECK(fonts.setDefaultFont(larger));
  compare(renderer, text, {31, 10, 126, 32}, {10.5f, 14});
  CHECK(fonts.setDefaultFont(original));
  for (int index = 0; index < 40; ++index) {
    const auto line = std::to_string(index) + text;
    CHECK(renderer.measureText(line) == renderer.measureText(line, original));
  }

  compare(renderer, text, {31, 10, 126, 32}, {10.5f, 14});
}

#ifndef SRC_WIDGETS_INPUT_PLAIN_TEXT_LAYOUT_PRIV_HPP
#define SRC_WIDGETS_INPUT_PLAIN_TEXT_LAYOUT_PRIV_HPP

#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/input/TextCursor.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace glacier::detail {

// The owning widget supplies the text. Soft wraps never modify its bytes.
class PlainTextLayout {
public:
  using Caret = TextCursor;

  enum class Mode : std::uint8_t {
    Paragraphs,
    SingleLine,
  };

  struct Row {
    size_t start;
    size_t end;
    float width;
    float ascent;
    bool rtl;
    bool alignRight;
    bool mixed;
    TextDirection direction;
  };

  explicit PlainTextLayout(const std::string& text, Mode mode = Mode::Paragraphs)
  : m_text(&text)
  , m_mode(mode) {}

  void invalidate();

  void reset();

  void format(Rect bounds, bool wrap, bool scroll, bool rtl);

  [[nodiscard]] size_t count() const {
    return m_rows.size();
  }

  [[nodiscard]] size_t first() const {
    return static_cast<size_t>(m_first);
  }

  [[nodiscard]] const Row& row(size_t line) const {
    return m_rows.at(line);
  }

  [[nodiscard]] float preferredLineHeight() const;

  [[nodiscard]] float height() const {
    return m_height;
  }

  [[nodiscard]] float width() const {
    return m_width;
  }

  [[nodiscard]] Rect bounds() const {
    return m_clip;
  }

  [[nodiscard]] size_t snap(size_t offset) const;

  [[nodiscard]] size_t step(size_t offset, bool right) const;

  [[nodiscard]] Caret horizontal(Caret caret, Caret& anchor, const render::InputEvent& event) const;

  [[nodiscard]] size_t lineAt(Caret caret) const;

  [[nodiscard]] float column(Caret caret) const;

  [[nodiscard]] Caret at(size_t line, float column) const;

  [[nodiscard]] Caret hit(Vec2 point) const;

  [[nodiscard]] std::pair<size_t, size_t> wordAt(Caret caret) const;

  void reveal(Caret caret);

  void rewind() {
    m_shift = 0;
  }

  void scrollBy(int rows);

  bool scroll(const render::InputEvent& event, bool hovered);

  void paint(render::Renderer& renderer, const Theme& theme, Color ink, Caret caret, size_t anchor, bool showCaret) const;

private:
  struct Cluster {
    size_t offset{};
    std::uint8_t level{};
    float start{};
    float end{};
  };

  void split();

  void wrapRows(float width);

  [[nodiscard]] size_t fit(size_t start, size_t end, float width) const;

  void shape(size_t start, size_t end, TextDirection paragraph);

  [[nodiscard]] float position(const Row& row, size_t pos, Caret::Edge edge = Caret::Edge::Primary) const;

  [[nodiscard]] Caret adjacent(size_t line, Caret caret, bool right, bool word) const;

  [[nodiscard]] size_t index(size_t offset) const;

  [[nodiscard]] float origin(const Row& row) const;

  [[nodiscard]] ViewScrollBar::Track track() const;

  const std::string* m_text;
  Mode m_mode;
  std::vector<Cluster> m_clusters;
  std::vector<Row> m_rows;
  ViewScrollBar m_bar;
  Rect m_bounds;
  Rect m_clip;
  std::uint64_t m_revision{};
  float m_height{};
  float m_ascent{};
  float m_width{};
  float m_shift{};
  float m_wheel{};
  int m_first{};
  int m_page = 1;
  bool m_rtl{};
  bool m_wrap{};
  bool m_scroll{};
};
} // namespace glacier::detail

#endif

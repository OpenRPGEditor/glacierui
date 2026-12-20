#pragma once
#include <string_view>
#include <vector>

namespace glacier {
enum class CssKind {
  Identifier,
  Hash,
  String,
  Number,
  Dimension,
  Percentage,
  Star,
  Colon,
  Semicolon,
  Comma,
  Child,
  OpenBrace,
  CloseBrace,
  OpenParen,
  CloseParen,
  Delimiter,
  Invalid,
  End
};

struct CssToken {
  CssKind kind;
  std::string_view text;
  size_t offset;
  bool spaced;
};

// Token views borrow the input for the duration of parsing.
class CssLexer {
public:
  explicit CssLexer(std::string_view source)
  : m_source(source) {}

  CssToken next();

private:
  std::string_view m_source;
  size_t m_pos = 0;
};
} // namespace glacier

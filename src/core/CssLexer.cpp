#include "glacier/core/CssLexer.hpp"
#include <cctype>

namespace glacier {
CssToken CssLexer::next() {
  using enum CssKind;
  bool space = false;
  auto peek = [&](size_t ahead = 0) {
    return m_pos + ahead < m_source.size() ? m_source[m_pos + ahead] : '\0';
  };

  for (;;) {
    if (std::isspace(static_cast<unsigned char>(peek()))) {
      space = true;
      ++m_pos;
      continue;
    }

    if (peek() != '/' || peek(1) != '*') {
      break;
    }

    auto end = m_source.find("*/", m_pos + 2);
    if (end == std::string_view::npos) {
      auto start = m_pos;
      m_pos = m_source.size();
      return {Invalid, m_source.substr(start), start, space};
    }

    m_pos = end + 2;
  }

  const size_t start = m_pos;
  auto token = [&](CssKind kind) {
    return CssToken{kind, m_source.substr(start, m_pos - start), start, space};
  };

  if (m_pos == m_source.size()) {
    return token(End);
  }

  char c = m_source[m_pos++];
  auto name = [](unsigned char c) {
    return std::isalnum(c) || c == '_' || c == '-' || c >= 128;
  };

  switch (c) {
  case '{':
    return token(OpenBrace);
  case '}':
    return token(CloseBrace);
  case '(':
    return token(OpenParen);
  case ')':
    return token(CloseParen);
  case ':':
    return token(Colon);
  case ';':
    return token(Semicolon);
  case ',':
    return token(Comma);
  case '>':
    return token(Child);
  case '*':
    return token(Star);
  case '#':
    while (name(peek())) {
      ++m_pos;
    }

    return token(m_pos > start + 1 ? Hash : Invalid);
  case '"':
  case '\'':
    while (m_pos < m_source.size()) {
      char part = m_source[m_pos++];
      if (part == c) {
        return token(String);
      }

      if (part == '\n' || part == '\r') {
        break;
      }

      if (part == '\\' && m_pos < m_source.size()) {
        ++m_pos;
      }
    }

    return token(Invalid);
  }

  auto digit = [](char c) {
    return c >= '0' && c <= '9';
  };

  if (digit(c) || (c == '.' && digit(peek())) || ((c == '-' || c == '+') && (digit(peek()) || (peek() == '.' && digit(peek(1)))))) {
    while (digit(peek())) {
      ++m_pos;
    }

    if (c != '.' && peek() == '.' && digit(peek(1))) {
      ++m_pos;
      while (digit(peek())) {
        ++m_pos;
      }
    }

    if (peek() == '%') {
      ++m_pos;
      return token(Percentage);
    }

    if (!name(peek())) {
      return token(Number);
    }

    while (name(peek())) {
      ++m_pos;
    }

    return token(Dimension);
  }

  if (name(c)) {
    while (name(peek())) {
      ++m_pos;
    }

    return token(Identifier);
  }

  return token(Delimiter);
}
} // namespace glacier

#include "TranslationCompiler.hpp"
#include "Format.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <utility>

namespace glacier::translation {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t gkMaxBytes = 64UZ * 1024 * 1024;

std::string_view trim(std::string_view s) {
  const auto start = s.find_first_not_of(" \t\r");
  if (start == s.npos) {
    return {};
  }

  return s.substr(start, s.find_last_not_of(" \t\r") - start + 1);
}

bool number(std::string_view text, unsigned& value, int base = 10) {
  if (text.empty()) {
    return false;
  }

  const auto last = text.data() + text.size();
  const auto [end, error] = std::from_chars(text.data(), last, value, base);
  return end == last && error == std::errc{};
}

bool unquote(std::string_view text, std::string& output) {
  if (text.size() < 2 || text.front() != '"' || text.back() != '"') {
    return false;
  }

  text = text.substr(1, text.size() - 2);
  while (!text.empty()) {
    const char c = text.front();
    text.remove_prefix(1);
    if (c == '"' || !c) {
      return false;
    }

    if (c != '\\') {
      output += c;
      continue;
    }

    if (text.empty()) {
      return false;
    }

    constexpr std::string_view escapes = "abfnrtv\\\"'?";
    const auto index = escapes.find(text.front());
    if (index != escapes.npos) {
      output += "\a\b\f\n\r\t\v\\\"'?"[index];
      text.remove_prefix(1);
      continue;
    }

    const bool hex = text.front() == 'x';
    if (hex) {
      text.remove_prefix(1);
    }

    const auto end = text.find_first_not_of(hex ? "0123456789abcdefABCDEF" : "01234567");
    const auto digits = text.substr(0, hex ? end : std::min<size_t>(3, end));
    unsigned value{};
    if (!number(digits, value, hex ? 16 : 8) || !value || value > 255) {
      return false;
    }

    output += static_cast<char>(value);
    text.remove_prefix(digits.size());
  }

  return true;
}

struct Message {
  std::string id;
  std::optional<std::string> context;
  std::optional<std::string> plural;
  std::map<unsigned, std::string> translations;
  size_t line{};
  bool fuzzy{};
  Format format{};
};

class Catalog {
public:
  Catalog(std::string_view name, std::string& error)
  : m_name(name)
  , m_error(error) {}

  bool parsePo(std::string_view text);
  bool parseJson(std::string_view text);
  bool encode(std::string& output);

private:
  bool add(Message entry);

  bool fail(size_t line, std::string_view reason) {
    m_error = std::format("{}:{}: {}", m_name, line, reason);
    return false;
  }

  std::string_view m_name;
  std::string& m_error;
  std::map<std::string, size_t> m_lines;
  std::map<std::string, std::string> m_entries;
  std::optional<unsigned> m_forms;
};

bool Catalog::add(Message entry) {
  if (entry.fuzzy) {
    return true;
  }

  std::string key = entry.context ? *entry.context + '\4' + entry.id : entry.id;
  const auto [prior, inserted] = m_lines.emplace(key, entry.line);
  if (!inserted) {
    return fail(entry.line, std::format("duplicate message '{}' (first defined on line {})", entry.id, prior->second));
  }

  if (entry.translations.empty()) {
    return fail(entry.line, "missing msgstr");
  }

  if (key.empty()) {
    if (entry.plural) {
      return fail(entry.line, "the catalog header cannot be plural");
    }

    const std::string_view metadata = entry.translations.begin()->second;
    if (const auto pos = metadata.find("nplurals="); pos != metadata.npos) {
      const auto field = metadata.substr(pos + 9);
      unsigned count{};
      if (!number(trim(field.substr(0, field.find_first_of(";\n"))), count) || !count || count > 256) {
        return fail(entry.line, "invalid nplurals in catalog header");
      }

      if (m_forms && count != *m_forms) {
        return fail(entry.line, "plural count disagrees with earlier entries");
      }

      m_forms = count;
    }
  }

  if (entry.plural) {
    if (entry.plural->empty()) {
      return fail(entry.line, "empty msgid_plural");
    }

    if (entry.translations.rbegin()->first + 1 != entry.translations.size()) {
      return fail(entry.line, "plural translation indices must be contiguous from zero");
    }

    if (m_forms && entry.translations.size() != *m_forms) {
      return fail(entry.line, std::format("expected {} plural translations for '{}'", *m_forms, entry.id));
    }

    m_forms = static_cast<unsigned>(entry.translations.size());
    key += '\0';
    key += *entry.plural;
  }

  std::string translated;
  for (const auto& [index, value] : entry.translations) {
    if (value.empty()) {
      return true;
    }

    const auto& original = index ? *entry.plural : entry.id;
    if (!entry.id.empty() && !matchingArguments(original, value, entry.format)) {
      return fail(entry.line, std::format("format placeholders do not match '{}'", original));
    }

    if (index) {
      translated += '\0';
    }

    translated += value;
  }

  m_entries.emplace(std::move(key), std::move(translated));
  return true;
}

bool Catalog::parsePo(std::string_view text) {
  Message current;
  size_t lineNumber = 0;
  std::string* active = nullptr;
  const auto flush = [&] {
    if (current.context && !current.line) {
      return fail(lineNumber, "expected msgid after msgctxt");
    }

    if (current.line && !add(std::move(current))) {
      return false;
    }

    current = {};
    active = nullptr;
    return true;
  };

  while (!text.empty()) {
    ++lineNumber;
    const auto end = text.find('\n');
    const auto line = trim(text.substr(0, end));
    text.remove_prefix(end == text.npos ? text.size() : end + 1);
    if (line.empty() || line.starts_with('#')) {
      if ((current.line || current.context || line.empty() || line.starts_with("#~")) && !flush()) {
        return false;
      }

      if (line.starts_with("#,")) {
        auto flags = line.substr(2);
        while (!flags.empty()) {
          const auto comma = flags.find(',');
          const auto flag = trim(flags.substr(0, comma));
          if (flag == "fuzzy") {
            current.fuzzy = true;
          } else if (flag == "c++-format") {
            current.format = Format::Braces;
          } else if (flag == "c-format") {
            current.format = Format::Printf;
          } else if (flag == "no-c-format" || flag == "no-c++-format") {
            current.format = Format::Literal;
          }

          flags.remove_prefix(comma == flags.npos ? flags.size() : comma + 1);
        }
      }

      continue;
    }

    if (line.front() == '"') {
      if (!active || !unquote(line, *active)) {
        return fail(lineNumber, "invalid continued string or escape");
      }

      continue;
    }

    const auto space = line.find_first_of(" \t");
    if (space == line.npos) {
      return fail(lineNumber, "expected a quoted string");
    }

    const auto keyword = line.substr(0, space);
    if ((keyword == "msgctxt" || keyword == "msgid") && current.line && !flush()) {
      return false;
    }

    if (keyword == "msgctxt" && !current.context) {
      active = &current.context.emplace();
    } else if (keyword == "msgid") {
      current.line = lineNumber;
      active = &current.id;
    } else if (keyword == "msgid_plural" && current.line && !current.plural && current.translations.empty()) {
      active = &current.plural.emplace();
    } else if (keyword.starts_with("msgstr") && current.line) {
      unsigned index{};
      if (current.plural) {
        if (!keyword.starts_with("msgstr[") || !keyword.ends_with(']') || !number(keyword.substr(7, keyword.size() - 8), index) || index > 255) {
          return fail(lineNumber, "expected msgstr[plural index]");
        }
      } else if (keyword != "msgstr") {
        return fail(lineNumber, "indexed msgstr requires msgid_plural");
      }

      auto [translation, inserted] = current.translations.try_emplace(index);
      if (!inserted) {
        return fail(lineNumber, "duplicate translation");
      }

      active = &translation->second;
    } else {
      return fail(lineNumber, std::format("unexpected '{}'", keyword));
    }

    if (!unquote(trim(line.substr(space)), *active)) {
      return fail(lineNumber, "invalid quoted string or escape");
    }
  }

  return flush();
}

// The JSON shorthand is a flat object. Read one string token at a time so
// duplicate keys retain their locations instead of silently overwriting.
bool Catalog::parseJson(std::string_view text) {
  size_t line = 1;
  const auto whitespace = [&] {
    while (!text.empty() && std::string_view(" \t\r\n").contains(text.front())) {
      line += text.front() == '\n';
      text.remove_prefix(1);
    }
  };

  const auto consume = [&](char c) {
    whitespace();
    if (!text.starts_with(c)) {
      return false;
    }

    text.remove_prefix(1);
    return true;
  };

  if (!consume('{')) {
    return fail(line, "expected a JSON object of source and translated strings");
  }

  const auto string = [&](std::string& out) {
    whitespace();
    if (!text.starts_with('"')) {
      return false;
    }

    for (size_t i = 1; i < text.size(); ++i) {
      if (text[i] == '\\') {
        ++i;
      } else if (text[i] == '"') {
        const auto value = nlohmann::ordered_json::parse(text.substr(0, i + 1), nullptr, false);
        if (!value.is_string()) {
          return false;
        }

        out = value.get_ref<const std::string&>();
        text.remove_prefix(i + 1);
        return !out.contains('\0');
      }
    }

    return false;
  };

  if (!consume('}')) {
    do {
      whitespace();
      Message entry;
      entry.line = line;
      if (!string(entry.id) || !consume(':') || !string(entry.translations[0])) {
        return fail(line, "expected a quoted source and translation separated by ':'");
      }

      if (!add(std::move(entry))) {
        return false;
      }
    } while (consume(','));
    if (!consume('}')) {
      return fail(line, "expected ',' or '}'");
    }
  }

  whitespace();
  return text.empty() || fail(line, "unexpected text after JSON object");
}

bool Catalog::encode(std::string& output) {
  // GNU MO revision 0, little endian, no optional hash table. The index is
  // sorted by original bytes, independent of source order and build locale.
  m_entries.try_emplace("", "Content-Type: text/plain; charset=UTF-8\n");
  size_t size = 28 + m_entries.size() * 16;
  for (const auto& [key, value] : m_entries) {
    size += key.size() + value.size() + 2;
  }

  if (size > gkMaxBytes) {
    return fail(1, "compiled catalog exceeds 64 MiB");
  }

  std::string bytes;
  bytes.reserve(size);
  const auto word = [&](size_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
      bytes += static_cast<char>((value >> shift) & 255);
    }
  };

  word(0x950412de);
  word(0);
  word(m_entries.size());
  word(28);
  word(28 + m_entries.size() * 8);
  word(0);
  word(0);
  size_t offset = 28 + m_entries.size() * 16;
  for (bool original : {true, false}) {
    for (const auto& [key, value] : m_entries) {
      const auto length = original ? key.size() : value.size();
      word(length);
      word(offset);
      offset += length + 1;
    }
  }

  for (bool original : {true, false}) {
    for (const auto& [key, value] : m_entries) {
      bytes += original ? key : value;
      bytes += '\0';
    }
  }

  output.swap(bytes);
  return true;
}
} // namespace

bool compile(std::string_view text, std::string_view filename, std::string& bytes, std::string& error) {
  error.clear();
  if (text.size() > gkMaxBytes) {
    error = std::format("{}:1: catalog exceeds 64 MiB", filename);
    return false;
  }

  if (text.starts_with("\xef\xbb\xbf")) {
    text.remove_prefix(3);
  }

  Catalog catalog(filename, error);
  return (filename.ends_with(".json") ? catalog.parseJson(text) : catalog.parsePo(text)) && catalog.encode(bytes);
}

bool compileFile(const fs::path& source, const fs::path& destination, std::string& error) {
  std::ifstream input(source, std::ios::binary | std::ios::ate);
  const std::streamoff length = input.tellg();

  if (length < 0 || std::cmp_greater(length, gkMaxBytes)) {
    error = source.string() + ": cannot open catalog or size exceeds 64 MiB";
    return false;
  }

  std::string text(static_cast<size_t>(length), '\0');
  if (!input.seekg(0).read(text.data(), length)) {
    error = source.string() + ": cannot read catalog";
    return false;
  }

  std::string bytes;
  if (!compile(text, source.string(), bytes, error)) {
    return false;
  }

  if (destination.empty()) {
    return true;
  }

  std::error_code ec;
  if (fs::equivalent(source, destination, ec)) {
    error = source.string() + ": input and output must be different files";
    return false;
  }

  auto temporary = destination;
  temporary += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
  if (!output) {
    error = destination.string() + ": cannot create temporary file";
    return false;
  }

  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  if (output) {
    fs::rename(temporary, destination, ec);
  }

  if (!output || ec) {
    error = destination.string() + ": " + (ec ? ec.message() : "cannot write catalog");
    fs::remove(temporary, ec);
    return false;
  }

  return true;
}
} // namespace glacier::translation

#include "LayoutCompiler.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "widgets/containers/LayoutDecoder.hpp"
#include "widgets/containers/LayoutFields.hpp"

#include <cstddef>
#include <ios>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <ostream>
#include <system_error>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

std::string guic::defaultSymbol(std::string_view stem) {
  constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  constexpr std::string_view lowercase = "abcdefghijklmnopqrstuvwxyz";
  constexpr std::string_view uppercase = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  if (stem.starts_with("gk") && stem.size() > 2 && uppercase.contains(stem.at(2)) && stem.find_first_not_of(letters) == std::string_view::npos) {
    return std::string(stem);
  }

  std::string symbol = "gk";
  while (!stem.empty()) {
    const auto start = stem.find_first_of(letters);
    if (start == std::string_view::npos) {
      break;
    }

    stem.remove_prefix(start);
    const auto word = stem.substr(0, stem.find_first_not_of(letters));
    const auto first = lowercase.find(word.front());
    symbol += first == std::string_view::npos ? word.front() : uppercase.at(first);
    const bool acronym = word.find_first_of(lowercase) == std::string_view::npos;
    for (const auto letter : word.substr(1)) {
      const auto index = uppercase.find(letter);
      symbol += acronym && index != std::string_view::npos ? lowercase.at(index) : letter;
    }

    stem.remove_prefix(word.size());
  }

  return symbol == "gk" ? "gkExportedLayout" : symbol;
}

bool guic::validSymbol(std::string_view name) {
  constexpr std::string_view keywords =
      " alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t char32_t class compl concept const consteval constexpr constinit const_cast "
      "continue co_await co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable "
      "namespace new noexcept not not_eq nullptr operator or or_eq private protected public register reinterpret_cast requires return short signed sizeof static static_assert "
      "static_cast struct switch template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while xor xor_eq ";
  constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  return !name.empty() && letters.contains(name.front()) && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string_view::npos &&
         !name.contains("__") && !keywords.contains(std::format(" {} ", name));
}

namespace {
// Encode bytes independently of the compiler's source and execution encodings.
// Fixed-width octal escapes also keep adjacent digits unambiguous.
std::string literal(const std::string& text) {
  std::string result = "\"";
  for (unsigned char byte : text) {
    if (byte < 32 || byte > 126 || byte == '?') {
      result += std::format("\\{:03o}", byte);
    } else {
      if (byte == '"' || byte == '\\') {
        result += '\\';
      }

      result += static_cast<char>(byte);
    }
  }

  result += '"';
  if (text.contains('\0')) {
    return std::format("::std::string{{{}, {}}}", result, text.size());
  }

  return result;
}

// Only C++ supports raw strings. Keep the byte escapes for non-ASCII data.
std::string propertyLiteral(const std::string& text) {
  if (text.contains(")\"") || std::ranges::any_of(text, [](unsigned char byte) {
        return byte < 32 || byte > 126 || byte == '?';
      })) {
    return literal(text);
  }

  return "R\"(" + text + ")\"";
}

std::string literal(float value) {
  std::string number = std::format("{}", value);
  if (number.find_first_of(".eE") == std::string::npos) {
    number += ".0";
  }

  return number + 'F';
}

std::string literal(int value) {
  return std::to_string(value);
}

std::string literal(bool value) {
  return value ? "true" : "false";
}

// Build each child in its final slot. Nested initializer lists copy whole
// subtrees and force tools to traverse deeply nested aggregate expressions.
void writeTree(std::ostream& output, const glacier::LayoutNode& root) {
  struct Entry {
    const glacier::LayoutNode* node;
    std::string access;
  };

  std::vector<Entry> nodes{{.node = &root, .access = {}}};
  output << "[] {\n    ::glacier::LayoutNode root{};\n";
  for (std::size_t index = 0; index < nodes.size(); ++index) {
    const auto& node = *nodes.at(index).node;
    const auto name = index == 0 ? "root" : std::format("node{}", index);
    bool declared = index == 0;
    const auto declare = [&] {
      if (!declared) {
        output << "    auto& " << name << " = " << nodes.at(index).access << ";\n";
        declared = true;
      }
    };

    glacier::layout_detail::visitFields(node, [&](std::string_view field, const auto& value) {
      declare();
      output << "    " << name << '.' << field << " = " << (field == "properties" ? propertyLiteral(node.properties) : literal(value)) << ";\n";
    });

    if (node.children.empty()) {
      continue;
    }

    declare();
    output << "    " << name << ".children.resize(" << node.children.size() << ");\n";
    for (std::size_t child = 0; child < node.children.size(); ++child) {
      nodes.push_back({.node = &node.children.at(child), .access = std::format("{}.children.at({})", name, child)});
    }
  }

  output << "    return root;\n  }()";
}

constexpr std::string_view gkCppHeader =
    "// Generated by guic. Edit the source layout instead.\n#pragma once\n\n"
    "#include \"glacier/widgets/containers/LayoutDefinition.hpp\"\n\n";

void writeCppDefinition(std::ostream& output, const glacier::LayoutDefinition& layout, std::string_view symbol, bool standalone) {
  output << "namespace glacier::generated {\n";
  if (standalone) {
    output << "inline ";
  }

  output << "const ::glacier::LayoutDefinition " << symbol << "{\n  .root = ";
  writeTree(output, layout.root);
  output << ",\n";
  if (!layout.connections.empty()) {
    output << "  .connections = {\n";
    for (const auto& link : layout.connections) {
      output << "    {.sender = " << literal(link.sender) << ", .signal = " << literal(link.signal) << ", .receiver = " << literal(link.receiver) << ", .slot = " << literal(link.slot);
      if (link.value) {
        output << ", .value = " << literal(*link.value);
      }

      output << "},\n";
    }

    output << "  },\n";
  }

  output << "};\n} // namespace glacier::generated\n";
}

constexpr std::string_view gkCTypes = R"(// Generated by guic. Edit the source layout instead.
#pragma once

#ifndef GLACIER_LAYOUT_TYPES_V1
#define GLACIER_LAYOUT_TYPES_V1
#include <stdbool.h>
#include <stddef.h>

typedef enum {
  GLACIER_STRING,
  GLACIER_BOOLEAN,
  GLACIER_INTEGER,
  GLACIER_NUMBER
} GlacierLayoutKind;

typedef struct {
  const char *key;
  GlacierLayoutKind kind;
  union {
    const char *string;
    bool boolean;
    int integer;
    float number;
  } value;
} GlacierLayoutAttribute;

typedef struct {
  int parent;
  const char *type;
  const char *id;
  const char *text;
  const GlacierLayoutAttribute *attributes;
  size_t attributeCount;
} GlacierLayoutNode;

typedef struct {
  const char *sender;
  const char *signal;
  const char *receiver;
  const char *slot;
  const char *value;
} GlacierLayoutConnection;

typedef struct {
  const GlacierLayoutNode *nodes;
  size_t nodeCount;
  const GlacierLayoutConnection *connections;
  size_t connectionCount;
} GlacierLayoutDefinition;
#endif

)";

std::string cValue(const std::string& value) {
  return "GLACIER_STRING, {.string = " + literal(value) + "}";
}

std::string cValue(bool value) {
  return "GLACIER_BOOLEAN, {.boolean = " + literal(value) + "}";
}

std::string cValue(int value) {
  return "GLACIER_INTEGER, {.integer = " + literal(value) + "}";
}

std::string cValue(float value) {
  return "GLACIER_NUMBER, {.number = " + literal(value) + "}";
}

std::string nodeType(const glacier::LayoutNode& node) {
  if (!node.type.empty()) {
    return node.type;
  }

  if (node.text) {
    return "Label";
  }

  return std::ranges::any_of(node.children,
                             [](const auto& child) {
                               return child.x || child.y;
                             })
             ? "Canvas"
             : "VBox";
}

void writeCDefinition(std::ostream& output, const glacier::LayoutDefinition& layout, const std::string& symbol, bool standalone) {
  auto prefix = guic::defaultSymbol(symbol);
  prefix.front() = 's';

  std::ostringstream nodes;
  int count = 0;
  const auto visit = [&](const auto& self, const glacier::LayoutNode& node, int parent) -> void {
    const int index = count++;
    const auto attributes = std::format("{}Attributes{}", prefix, index);
    size_t fields = 0;
    glacier::layout_detail::visitFields(node, [&](std::string_view key, const auto& value) {
      if (key == "type" || key == "id" || key == "text") {
        return;
      }

      if (fields == 0) {
        output << "static const GlacierLayoutAttribute " << attributes << "[] = {\n";
      }

      ++fields;
      output << "  {\"" << key << "\", " << cValue(value) << "},\n";
    });

    if (fields) {
      output << "};\n\n";
    }

    nodes << "  {" << parent << ", " << literal(nodeType(node)) << ", " << literal(node.id) << ", " << (node.text ? literal(*node.text) : "NULL") << ", " << (fields ? attributes : "NULL") << ", "
          << fields << "},\n";
    for (const auto& child : node.children) {
      self(self, child, index);
    }
  };

  visit(visit, layout.root, -1);
  output << "static const GlacierLayoutNode " << prefix << "Nodes[] = {\n" << nodes.view() << "};\n\n";
  if (!layout.connections.empty()) {
    output << "static const GlacierLayoutConnection " << prefix << "Connections[] = {\n";
    for (const auto& link : layout.connections) {
      output << "  {" << literal(link.sender) << ", " << literal(link.signal) << ", " << literal(link.receiver) << ", " << literal(link.slot) << ", " << (link.value ? literal(*link.value) : "NULL")
             << "},\n";
    }

    output << "};\n\n";
  }

  if (standalone) {
    output << "static ";
  }

  output << "const GlacierLayoutDefinition " << symbol << " = {\n  " << prefix << "Nodes, " << count << ", " << (layout.connections.empty() ? "NULL" : prefix + "Connections") << ", "
         << layout.connections.size() << "\n};\n";
}

bool containsNullByte(const nlohmann::ordered_json& value) {
  if (value.is_string()) {
    return value.get_ref<const std::string&>().contains('\0');
  }

  return value.is_structured() && std::ranges::any_of(value, containsNullByte);
}

namespace fs = std::filesystem;

bool parseLayout(glacier::LayoutDefinition& layout, std::string_view json, const std::filesystem::path& output, std::string_view symbol, std::string& error) {
  error.clear();
  const bool emitC = output.extension() == ".h";
  if (!emitC && output.extension() != ".hpp") {
    error = "Expected a .h or .hpp output path";
    return false;
  }

  if (!guic::validSymbol(symbol) || (emitC && (symbol == "restrict" || symbol == "NULL" || symbol == "size_t"))) {
    error = std::format("Invalid layout symbol '{}'", symbol);
    return false;
  }

  const auto document = nlohmann::ordered_json::parse(json, nullptr, false);
  if (document.is_discarded()) {
    error = "Invalid JSON";
    return false;
  }

  if (!glacier::decodeLayout(document, layout, error)) {
    return false;
  }

  if (emitC && containsNullByte(document)) {
    error = "C layout strings cannot contain embedded null bytes";
    return false;
  }

  return true;
}

bool save(const fs::path& path, std::string_view contents, std::string& error) {
  std::ofstream file(path, std::ios::binary);
  file << contents;
  file.close();
  if (!file) {
    error = "Cannot write " + path.string();
    return false;
  }

  return true;
}

// Both new files and any originals live on the same filesystem. Keep the
// originals until both renames succeed so a failed second rename can roll back.
struct ExportFile {
  fs::path destination;
  fs::path staged;
  fs::path backup;
  bool saved{};
  bool installed{};
};

bool publish(std::array<ExportFile, 2>& files, std::string& error) {
  std::error_code ec;
  for (auto& file : files) {
    if (fs::exists(file.destination, ec)) {
      fs::rename(file.destination, file.backup, ec);
      file.saved = !ec;
    }

    if (!ec) {
      fs::rename(file.staged, file.destination, ec);
      file.installed = !ec;
    }

    if (ec) {
      error = std::format("Cannot replace {} ({})", file.destination.string(), ec.message());
      return false;
    }
  }

  return true;
}

bool writePair(const fs::path& header, const fs::path& source, std::string_view declaration, std::string_view definition, std::string& error) {
  std::error_code ec;
  for (const auto& path : {header, source}) {
    const auto status = fs::symlink_status(path, ec);
    if (status.type() != fs::file_type::not_found && !fs::is_regular_file(status)) {
      error = "Expected a regular output file at " + path.string();
      return false;
    }
  }

  if (fs::equivalent(header, source, ec)) {
    error = "Header and source must be different files";
    return false;
  }

  auto staging = header;
  staging += ".guic.tmp";
  if (!fs::create_directory(staging, ec)) {
    error = "Cannot stage export in " + staging.string();
    return false;
  }

  std::array files{
      ExportFile{.destination = header, .staged = staging / "header", .backup = staging / "old-header"},
      ExportFile{.destination = source, .staged = staging / "source", .backup = staging / "old-source"},
  };
  const bool done = save(files.front().staged, declaration, error) && save(files.back().staged, definition, error) && publish(files, error);
  if (!done) {
    bool restored = true;
    for (const auto& file : files) {
      if (file.saved) {
        fs::rename(file.backup, file.destination, ec);
      } else if (file.installed) {
        fs::remove(file.destination, ec);
      } else {
        continue;
      }

      if (ec) {
        restored = false;
      }
    }

    if (!restored) {
      error += ". Recovery files remain in " + staging.string();
      return false;
    }
  }

  fs::remove_all(staging, ec);
  return done;
}
} // namespace

bool glacier::compileLayout(std::string_view json, const fs::path& output, std::string_view symbol, std::string& error) {
  LayoutDefinition layout;
  if (!parseLayout(layout, json, output, symbol, error)) {
    return false;
  }

  std::ostringstream file;
  if (output.extension() == ".h") {
    file << gkCTypes;
    writeCDefinition(file, layout, std::string(symbol), true);
  } else {
    file << gkCppHeader;
    writeCppDefinition(file, layout, symbol, true);
  }

  return save(output, file.view(), error);
}

bool glacier::compileLayoutPair(std::string_view json, const fs::path& outputHeader, std::string_view symbol, std::string& error) {
  LayoutDefinition layout;
  if (!parseLayout(layout, json, outputHeader, symbol, error)) {
    return false;
  }

  const auto filename = outputHeader.filename().string();
  if (filename.find_first_of("\"\r\n\\") != std::string::npos || filename.contains("??")) {
    error = "Invalid header name for an include directive";
    return false;
  }

  const bool emitC = outputHeader.extension() == ".h";
  auto source = outputHeader;
  source.replace_extension(emitC ? ".c" : ".cpp");
  std::ostringstream definition;
  definition << "// Generated by guic. Edit the source layout instead.\n#include \"" << filename << "\"\n";
  std::ostringstream declaration;
  if (emitC) {
    definition << '\n';
    declaration << gkCTypes << "#ifdef __cplusplus\nextern \"C\" {\n#endif\nextern const GlacierLayoutDefinition " << symbol << ";\n#ifdef __cplusplus\n}\n#endif\n";
    writeCDefinition(definition, layout, std::string(symbol), false);
  } else {
    definition << "#include \"glacier/widgets/containers/LayoutDefinition.hpp\"\n\n";
    declaration << gkCppHeader << "namespace glacier::generated {\nextern const ::glacier::LayoutDefinition " << symbol << ";\n} // namespace glacier::generated\n";
    writeCppDefinition(definition, layout, symbol, false);
  }

  return writePair(outputHeader, source, declaration.view(), definition.view(), error);
}

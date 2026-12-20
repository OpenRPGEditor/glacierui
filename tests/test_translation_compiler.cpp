#include "glacier/core/Translation.hpp"
#include "TranslationCompiler.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using std::string_literals::operator""s;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Translation compiler check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

std::string readFile(const fs::path& path) {
  std::ifstream stream(path, std::ios::binary);
  require(stream.good());
  return {std::istreambuf_iterator<char>(stream), {}};
}

void checkCatalog() {
  constexpr auto source = R"(msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\n"
"Plural-Forms: nplurals=2; plural=(n != 1);\n"

msgctxt "menu"
msgid "Open"
msgstr "Öffnen"

msgid "Open"
msgstr "Offen"

msgid "{} file"
msgid_plural "{} files"
msgstr[1] "{} Dateien"
msgstr[0] "{} Datei"

msgid "One "
"line\n"
msgstr "multi\t"
"\x41\102\"\\\n"

#, fuzzy, c++-format
msgid "Old {}"
msgstr "Wrong"

#~ msgid "Obsolete"
#~ msgstr "Unused"

msgid "Pending"
msgstr ""
)";
  std::string bytes;
  std::string error;
  require(glacier::translation::compile(source, "test.po", bytes, error));
  require(error.empty());
  require(bytes.starts_with("\xde\x12\x04\x95"));
  require(bytes.contains("menu\004Open"));
  require(bytes.contains("{} file\0{} files\0"s));
  require(bytes.contains("{} Datei\0{} Dateien\0"s));
  require(bytes.contains("One line\n") && bytes.contains("multi\tAB\"\\\n"));
  require(!bytes.contains("Old") && !bytes.contains("Obsolete") && !bytes.contains("Pending"));

  std::string ordered;
  require(glacier::translation::compile("msgid \"A\"\nmsgstr \"一\"\nmsgid \"B\"\nmsgstr \"二\"", "test.po", ordered, error));
  std::string reversed;
  require(glacier::translation::compile(R"({"B":"二","A":"\u4e00"})", "test.json", reversed, error));
  require(ordered == reversed);
}

void checkDiagnostics() {
  std::string bytes = "unchanged";
  std::string error;
  const auto reject = [&](std::string_view text, size_t line, std::string_view filename = "broken.po") {
    require(!glacier::translation::compile(text, filename, bytes, error));
    require(bytes == "unchanged");
    require(error.starts_with(std::string(filename) + ":" + std::to_string(line) + ":"));
  };

  reject("msgid \"Save\"\nmsgstr \"A\"\n\nmsgid \"Save\"\nmsgstr \"B\"", 4);
  reject("msgid \"A\"\nmsgstr \"bad\\q\"", 2);
  reject("msgid \"missing\"", 1);
  reject("msgid \"x\"\nmsgstr \"Y\"\nmsgstr \"Z\"", 3);
  reject("msgid \"x\"\nmsgid_plural \"xs\"\nmsgstr[1] \"Y\"", 1);
  reject("msgid \"\"\nmsgstr \"Plural-Forms: nplurals=2;\\n\"\nmsgid \"x\"\nmsgid_plural \"xs\"\nmsgstr[0] \"Y\"", 3);
  reject("#, c++-format\nmsgid \"{}\"\nmsgstr \"{1}\"", 2);
  reject("msgid \"{} files\"\nmsgstr \"Dateien\"", 1);
  reject("msgid \"{0}\"\nmsgstr \"{0\"", 1);
  reject("#, c-format\nmsgid \"%d\"\nmsgstr \"%s\"", 2);
  reject("{\"A\":\"X\",\n\"A\":\"Y\"}", 2, "bad.json");
  reject("{\"A\":false}", 1, "bad.json");
  reject(R"({"Hello":"Hello {}"})", 1, "bad.json");
  reject(R"({"No format":"%n"})", 1, "bad.json");
  reject(R"({"{:{}}":"{:d}"})", 1, "bad.json");
  require(glacier::translation::compile(R"json({"{}: {}":"{1} - {0}", "Name: %s (%d)":"%2$d %1$s"})json", "good.json", bytes, error));
}

void checkFileOutput() {
  std::error_code ec;
  const auto dir = fs::temp_directory_path(ec) / ("gmo-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  require(!ec && fs::create_directory(dir, ec));
  const auto input = dir / "test.po";
  require(bool(std::ofstream(input) << "msgid \"Open\"\nmsgstr \"Öffnen\"\n"));
  const auto output = dir / "test.mo";
  std::string error;
  require(glacier::translation::compileFile(input, {}, error) && !fs::exists(output, ec));
  require(glacier::translation::compileFile(input, output, error));
  const auto bytes = readFile(output);
  require(glacier::translation::compileFile(input, output, error) && readFile(output) == bytes);
  glacier::TranslationCatalog loaded;
  require(glacier::moloader::merge(output, loaded));
  require(loaded.size() == 1 && loaded["Open"] == "Öffnen");
  require(!glacier::translation::compileFile(input, input, error));
  require(!glacier::translation::compileFile(input, dir, error));
  require(bool(std::ofstream(input) << "msgid \"Broken\""));
  require(!glacier::translation::compileFile(input, output, error));
  require(readFile(output) == bytes);
  require(fs::remove_all(dir, ec) == 3 && !ec);
}
} // namespace

int main() {
  checkCatalog();
  checkDiagnostics();
  checkFileOutput();
}

#include "glacier/core/String.hpp"
#include "glacier/core/Translation.hpp"

#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Translation check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

void word(std::string& bytes, size_t offset, std::uint32_t value, std::endian order = std::endian::little) {
  for (size_t i = 0; i < 4; ++i) {
    bytes[offset + (order == std::endian::little ? i : 3 - i)] = static_cast<char>(value & 0xff);
    value >>= 8;
  }
}

// Revision 0, with the optional hash table omitted. Each descriptor holds a
// byte count excluding the terminator and an absolute offset into the file.
std::string catalog(const glacier::TranslationCatalog& entries, std::endian order = std::endian::little) {
  const auto count = static_cast<std::uint32_t>(entries.size());
  constexpr std::uint32_t originals = 28;
  const auto translations = originals + count * 8;
  std::string bytes(translations + count * 8, '\0');
  word(bytes, 0, 0x950412de, order);
  word(bytes, 8, count, order);
  word(bytes, 12, originals, order);
  word(bytes, 16, translations, order);
  auto append = [&](size_t descriptor, const std::string& text) {
    word(bytes, descriptor, static_cast<std::uint32_t>(text.size()), order);
    word(bytes, descriptor + 4, static_cast<std::uint32_t>(bytes.size()), order);
    bytes += text;
    bytes += '\0';
  };

  size_t offset = 0;
  for (const auto& [source, translation] : entries) {
    append(originals + offset, source);
    append(translations + offset, translation);
    offset += 8;
  }

  return bytes;
}

void writeCatalog(const fs::path& file, const std::string& bytes) {
  std::ofstream output(file, std::ios::binary);
  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  require(output.good());
}

void malformedCatalogs(const fs::path& file) {
  const glacier::TranslationCatalog original{{"Keep", "Unchanged"}, {"Open", "Ouvrir"}};
  auto destination = original;
  const auto reject = [&](const std::string& bytes) {
    writeCatalog(file, bytes);
    require(!glacier::moloader::merge(file, destination));
    require(destination == original);
  };

  reject("");
  const auto valid = catalog({{"Open", "Abrir"}, {"Save", "Guardar"}});
  glacier::TranslationCatalog decoded;
  require(glacier::moloader::mergeBytes(valid, decoded));
  require(!glacier::moloader::mergeBytes("invalid", decoded) && decoded.at("Open") == "Abrir");
  reject(valid.substr(0, 27));
  reject(valid.substr(0, valid.size() - 1));
  auto unterminated = valid;
  unterminated.back() = 'X';
  reject(unterminated);
  // Corrupt both tables and the final entry after one valid override.
  for (size_t field : {0, 4, 8, 12, 16, 36, 40, 52, 56}) {
    auto corrupt = valid;
    word(corrupt, field, 0xffffffffu);
    reject(corrupt);
  }
}

void reloadCatalogs(const fs::path& base, const fs::path& overlay, const fs::path& invalid) {
  using std::chrono_literals::operator""s;
  glacier::Translations service;
  service.setLocale("es_MX");
  require(service.locale() == "es_MX");
  int changes = 0;
  auto listener = service.changed.connectScoped([&] {
    ++changes;
  });

  require(service.load({base}) && changes == 1);
  require(service.merge(overlay) && changes == 2);
  require(service.translate("Open") == "Abrir" && service.translate("Save") == "Enregistrer");
  require(!service.merge(invalid) && !service.load({overlay, invalid}));
  require(changes == 2 && service.translate("Open") == "Abrir" && !service.poll());

  // Advance the modification time explicitly so the test also works on
  // filesystems with coarse timestamps, without waiting between writes.
  std::error_code ec;
  const auto timestamp = fs::last_write_time(overlay, ec);
  require(!ec);
  writeCatalog(overlay, "incomplete");
  fs::last_write_time(overlay, timestamp + 4s, ec);
  require(!ec && !service.poll() && changes == 2);
  require(service.translate("Open") == "Abrir");
  writeCatalog(overlay, catalog({{"Close", "Cerrar"}}));
  fs::last_write_time(overlay, timestamp + 4s, ec);
  require(!ec && service.poll() && changes == 3);
  require(service.translate("Close") == "Cerrar" && service.translate("Open") == "Ouvrir");
  require(!service.poll() && changes == 3);
  require(service.reload() && changes == 4);
  require(fs::remove(overlay, ec));
  require(!service.reload() && changes == 4 && service.translate("Close") == "Cerrar");
  require(service.load({}) && changes == 5 && service.translate("Open") == "Open");
}
} // namespace

int main(int argc, char** argv) {
  using std::string_literals::operator""s;
  if (argc != 2) {
    return 2;
  }

  std::error_code ec;
  const auto dir = fs::path(argv[1]) / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  require(fs::create_directories(dir, ec));
  const auto invalid = dir / "invalid.mo";
  malformedCatalogs(invalid);
  const auto base = dir / "base.mo";
  writeCatalog(base, catalog({{"", "Content-Type: text/plain; charset=UTF-8\n"},
                              {"Empty", ""},
                              {"Open", "Ouvrir"},
                              {"Save", "Enregistrer"},
                              {"file\0files"s, "fichier\0fichiers"s},
                              {"{} of {}", "{1} éléments, {0} sélectionnés"}}));
  const auto overlay = dir / "overlay.mo";
  writeCatalog(overlay, catalog({{"Open", "Abrir"}, {"Close", "Cerrar"}}, std::endian::big));
  glacier::TranslationCatalog merged{{"Keep", "Unchanged"}};
  require(glacier::moloader::merge(base, merged));
  require(!merged.contains("") && !merged.contains("Empty"));
  require(merged["file"] == "fichier");
  require(glacier::moloader::merge(overlay, merged));
  require(merged["Keep"] == "Unchanged" && merged["Open"] == "Abrir" && merged["Save"] == "Enregistrer");

  auto& service = glacier::translations();
  require(service.load({base, overlay}));
  require(service.lookup(nullptr) == nullptr);
  require(std::string_view(service.lookup("Open")) == "Abrir");
  require(glacier::tr(std::string_view("xxOpen!").substr(2, 4)) == "Abrir");
  require(glacier::tr(std::string_view("xxMissing!").substr(2, 7)) == "Missing");
  require(glacier::trFormat("{} of {}", 3, 12) == "12 éléments, 3 sélectionnés");
  require(glacier::trFormat("Page {:02}", 4) == "Page 04");
  const glacier::String name("Open");
  const auto title = glacier::String::tr("Open");
  require(name.str() == "Open" && title.str() == "Abrir");
  require(glacier::String::tr("{} of {}").format(3, 12) == glacier::trFormat("{} of {}", 3, 12));
  std::string caption;
  auto binding = glacier::String::tr("Page").bind([&](std::string text) {
    caption = std::move(text);
  });

  require(caption == "Page");
  int changes = 0;
  auto observer = service.changed.connectScoped([&] {
    ++changes;
  });

  service.setPseudoTranslationEnabled(true);
  service.setPseudoTranslationEnabled(true);
  require(caption == "[Pàgë]" && name.str() == "Open");
  require(changes == 1 && glacier::tr("Open") == "Abrir" && glacier::tr("") == "");
  require(glacier::trFormat("Page {:02}", 4) == "[Pàgë 04]");
  require(glacier::trFormat("Name: {}", "Alice") == "[Nàmë: Alice]");
  require(glacier::tr("&Open %i") == "[&Opën %i]");
  require(glacier::tr("Empty") == service.lookup("Empty"));
  service.setPseudoTranslationEnabled(false);
  require(caption == "Page");
  require(changes == 2 && glacier::tr("Empty") == "Empty");
  require(service.load({}));
  reloadCatalogs(base, overlay, invalid);
  require(fs::remove(base, ec));
  require(fs::remove(invalid, ec));
  require(fs::remove(dir, ec));
}

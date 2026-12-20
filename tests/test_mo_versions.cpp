#include "glacier/core/Translation.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <source_location>

namespace {
namespace fs = std::filesystem;

void check(bool ok, std::source_location caller = std::source_location::current()) {
  if (!ok) {
    std::cerr << "MO revision check failed on line " << caller.line() << std::endl;
    std::exit(EXIT_FAILURE);
  }
}

// Place the two descriptor tables at distinct, non-default offsets. Leave
// unused space for opaque extensions between the common header and the tables.
std::string fixture(std::uint32_t revision, bool bigEndian) {
  std::string bytes;
  const auto append = [&](std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      bytes.push_back(static_cast<char>((value >> (bigEndian ? 24 - 8 * i : 8 * i)) & 255));
    }
  };

  append(0x950412de);
  append(revision);
  append(1);
  append(52);
  append(68);
  bytes.resize(52);
  append(9);
  append(80);
  bytes.resize(68);
  append(6);
  append(90);
  bytes.resize(80);
  bytes.append("menu\004Open\0Ouvrir", 17);
  return bytes;
}

void run(const fs::path& file, bool bigEndian) {
  const glacier::TranslationCatalog before{{"Open", "Keep"}, {"menu\004Open", "Replace"}};
  const glacier::TranslationCatalog after{{"Open", "Keep"}, {"menu\004Open", "Ouvrir"}};
  const auto verify = [&](const std::string& bytes, bool accepted) {
    std::ofstream stream(file, std::ios::binary);
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    stream.close();
    check(stream.good());
    auto actual = before;
    check(glacier::moloader::merge(file, actual) == accepted);
    check(actual == (accepted ? after : before));
  };

  for (auto version : {0u, 1u, 0x10000u, 0x10001u, 0xffffu, 0x1ffffu}) {
    auto bytes = fixture(version, bigEndian);
    verify(bytes, true);
    bytes.pop_back();
    verify(bytes, false);
  }

  verify(fixture(0x20000u, bigEndian), false);
  verify(fixture(0xffff0001u, bigEndian), false);
  auto invalid = fixture(0x10001u, bigEndian);
  invalid.replace(20, 4, 4, '\xff');
  verify(invalid, false);
}
} // namespace

int main(int argc, char** argv) {
  std::error_code error;
  const auto dir = argc == 2 ? fs::path(argv[1]) : fs::temp_directory_path(error);
  check(!error);
  fs::create_directories(dir, error);
  check(!error);
  const auto file = dir / ("revision-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".mo");
  run(file, false);
  run(file, true);
  check(fs::remove(file, error) && !error);
}

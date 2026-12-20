#include "LayoutCompiler.hpp"
#include "WidgetScanner.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
  const bool pair = argc > 1 && std::string_view(argv[1]) == "--pair";
  if (argc != (pair ? 5 : 4)) {
    std::cerr << "Usage: guic [--pair] input.json output.hpp|output.h symbol\n       guic --widgets output.hpp input-list.txt\n";
    return 1;
  }

  if (std::string_view(argv[1]) == "--widgets") {
    return guic::generateWidgets(argv[2], argv[3]) ? 0 : 1;
  }

  const auto* inputPath = argv[pair ? 2 : 1];
  std::ifstream input(inputPath, std::ios::binary);
  if (!input) {
    std::cerr << "Cannot open " << inputPath << '\n';
    return 1;
  }

  const std::filesystem::path header = argv[pair ? 3 : 2];
  auto source = header;
  source.replace_extension(header.extension() == ".h" ? ".c" : ".cpp");
  std::error_code ec;
  if (std::filesystem::equivalent(inputPath, header, ec) || (pair && std::filesystem::equivalent(inputPath, source, ec))) {
    std::cerr << "The input and output files must be different\n";
    return 1;
  }

  std::ostringstream json;
  json << input.rdbuf();
  if (!json) {
    std::cerr << "Cannot read layout from " << inputPath << '\n';
    return 1;
  }

  std::string error;
  const auto compile = pair ? glacier::compileLayoutPair : glacier::compileLayout;
  const auto* symbol = argv[pair ? 4 : 3];
  if (!compile(json.view(), header, symbol, error)) {
    std::cerr << inputPath << ": " << error << '\n';
    return 1;
  }

  return 0;
}

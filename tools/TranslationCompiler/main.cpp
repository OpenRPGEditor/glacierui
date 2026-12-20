#include "TranslationCompiler.hpp"
#include <iostream>

int main(int argc, char** argv) {
  constexpr auto usage = "Usage: gmo input.po|input.json -o output.mo\n       gmo --check input.po|input.json\n";
  std::filesystem::path input;
  std::filesystem::path output;
  bool check = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::cout << usage;
      return 0;
    }

    if (arg == "--check") {
      check = true;
    } else if (arg == "-o" && i + 1 < argc && output.empty()) {
      output = argv[++i];
    } else if (!arg.starts_with('-') && input.empty()) {
      input = argv[i];
    } else if (!arg.starts_with('-') && output.empty()) {
      output = argv[i];
    } else {
      std::cerr << usage;
      return 2;
    }
  }

  if (input.empty() || check != output.empty()) {
    std::cerr << usage;
    return 2;
  }

  std::string error;
  if (!glacier::translation::compileFile(input, output, error)) {
    std::cerr << error << '\n';
    return 1;
  }

  return 0;
}

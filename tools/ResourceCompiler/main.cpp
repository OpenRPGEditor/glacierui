#include <nlohmann/json.hpp>
#include <zlib.h>

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

struct Options {
  fs::path output;
  fs::path depfile;
  std::string prefix;
  std::vector<fs::path> inputs;
  std::vector<fs::path> manifests;
  bool help = false;
};

Options parseOptions(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    const auto nextValue = [&]() {
      if (++i == argc) {
        throw std::runtime_error("Missing value for " + argument);
      }
      return argv[i];
    };

    if (argument == "--help") {
      options.help = true;
      return options;
    }
    if (argument == "-o") {
      options.output = nextValue();
    } else if (argument == "--depfile") {
      options.depfile = nextValue();
    } else if (argument == "--prefix") {
      options.prefix = nextValue();
    } else if (argument == "--manifest" || argument == "-m") {
      options.manifests.emplace_back(nextValue());
    } else if (argument.starts_with('-')) {
      throw std::runtime_error("Unknown option " + argument);
    } else if (argument.ends_with(".grc")) {
      options.manifests.emplace_back(argument);
    } else {
      options.inputs.emplace_back(argument);
    }
  }
  if (options.output.empty()) {
    throw std::runtime_error("Specify an output file with -o");
  }
  return options;
}

std::string resourcePath(std::string prefix, const std::string& alias) {
  if (prefix.starts_with('/')) {
    prefix.erase(0, 1);
  }
  if (!prefix.empty() && !prefix.ends_with('/')) {
    prefix += '/';
  }

  const auto name = prefix + alias;
  if (alias.empty() || alias.front() == '/' || name.ends_with('/') || name.contains("//") || name.find_first_of("\\:") != std::string::npos) {
    throw std::runtime_error("Invalid resource path " + name);
  }
  for (unsigned char ch : name) {
    if (ch < 32) {
      throw std::runtime_error("Control character in resource path");
    }
  }
  for (const auto& part : fs::path(name)) {
    if (part == "." || part == "..") {
      throw std::runtime_error("Invalid resource path " + name);
    }
  }
  return ":/" + name;
}

// Use the virtual path as the sort key so directory traversal order cannot change the generated file.
struct Archive {
  std::map<std::string, fs::path> files;
  std::set<fs::path> dependencies;

  void add(const fs::path& source, const std::string& prefix, const std::string& alias) {
    const auto name = resourcePath(prefix, alias);
    if (!fs::is_regular_file(source)) {
      throw std::runtime_error("Missing input " + source.string());
    }
    if (!files.emplace(name, source).second) {
      throw std::runtime_error("Duplicate resource " + name);
    }
    dependencies.insert(fs::canonical(source));
  }

  void addInput(const fs::path& source, const std::string& prefix) {
    if (!fs::is_directory(source)) {
      add(source, prefix, source.filename().generic_string());
      return;
    }
    for (const auto& item : fs::recursive_directory_iterator(source)) {
      if (item.is_regular_file() && !item.is_symlink()) {
        const auto relative = item.path().lexically_relative(source);
        add(item.path(), prefix, relative.generic_string());
      }
    }
  }

  void addEntries(const Json& entries, const fs::path& base, const std::string& prefix) {
    if (!entries.is_array()) {
      throw std::runtime_error("Expected a files array under " + prefix);
    }
    for (const auto& entry : entries) {
      if (entry.is_object() && !entry.value("embed", true))
        continue;
      if (entry.is_string()) {
        const auto path = entry.get<std::string>();
        add(base / path, prefix, path);
      } else if (entry.contains("files")) {
        const auto path = entry.value("path", "");
        const auto name = entry.value("prefix", entry.value("alias", path));
        const auto nested = name.empty() ? prefix : resourcePath(prefix, name).substr(2);
        addEntries(entry.at("files"), base / path, nested);
      } else {
        const auto path = entry.at("path").get<std::string>();
        add(base / path, prefix, entry.value("alias", path));
      }
    }
  }

  void addManifest(const fs::path& manifest) {
    dependencies.insert(fs::canonical(manifest));
    std::ifstream input(manifest);
    const auto root = Json::parse(input);
    addEntries(root.at("files"), manifest.parent_path(), root.value("prefix", ""));
  }
};

struct CompressedFile {
  std::vector<unsigned char> bytes;
  std::size_t originalSize;
};

CompressedFile compressFile(const fs::path& path) {
  const auto size = fs::file_size(path);
  if (size > std::numeric_limits<uLong>::max() || size > std::numeric_limits<std::streamsize>::max()) {
    throw std::runtime_error("Input too large for zlib " + path.string());
  }

  std::ifstream input(path, std::ios::binary);
  std::vector<unsigned char> bytes(size);
  if (!input || (size && !input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))) {
    throw std::runtime_error("Cannot read " + path.string());
  }

  const auto length = static_cast<uLong>(size);
  auto capacity = compressBound(length);
  std::vector<unsigned char> compressed(capacity);
  if (compress2(compressed.data(), &capacity, bytes.data(), length, Z_BEST_COMPRESSION) != Z_OK) {
    throw std::runtime_error("Compression failed for " + path.string());
  }
  compressed.resize(capacity);
  return {std::move(compressed), bytes.size()};
}

void writeBytes(std::ostream& output, const std::string& symbol, const std::vector<unsigned char>& bytes) {
  constexpr std::size_t bytesPerLine = 24;
  output << "constexpr std::uint8_t " << symbol << "[] = {";
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    if (i % bytesPerLine == 0) {
      output << "\n  ";
    }
    output << static_cast<unsigned>(bytes[i]) << ", ";
  }
  output << "\n};\n\n";
}

void writeSource(const Archive& archive, const fs::path& path) {
  std::ofstream output;
  output.exceptions(std::ios::failbit | std::ios::badbit);
  output.open(path, std::ios::binary);
  output << "// Generated by grc.\n";
  if (archive.files.empty()) {
    output.close();
    return;
  }

  output << "#include \"glacier/core/Resource.hpp\"\n\nnamespace {\n";
  std::ostringstream index;
  unsigned number = 0;
  for (const auto& [name, file] : archive.files) {
    const auto compressed = compressFile(file);
    const auto symbol = "resource" + std::to_string(number++);
    writeBytes(output, symbol, compressed.bytes);
    index << "  {" << std::quoted(name) << ", " << symbol << ", " << compressed.originalSize << "},\n";
  }
  output << "constexpr glacier::Resource::Entry entries[] = {\n" << index.str() << "};\n\n";
  output << "const bool mounted = glacier::Resource::mount(entries);\n";
  output << "} // namespace\n";
  output.close();
}

// Ninja and Make consume the same Make-style dependency list.
std::string escapeDependency(const fs::path& path) {
  std::string result;
  for (char ch : path.generic_string()) {
    if (ch == ' ' || ch == '#') {
      result += '\\';
    } else if (ch == '$') {
      result += '$';
    }
    result += ch;
  }
  return result;
}

void writeDependencies(const Archive& archive, const Options& options) {
  std::ofstream output(options.depfile);
  output.exceptions(std::ios::failbit | std::ios::badbit);
  output << escapeDependency(options.output) << ':';
  for (const auto& input : archive.dependencies) {
    output << ' ' << escapeDependency(input);
  }
  output << '\n';
  output.close();
}
} // namespace

int main(int argc, char** argv) try {
  const auto options = parseOptions(argc, argv);
  if (options.help) {
    std::cout << "grc -o output.cpp [--prefix /path] [--manifest file.grc] [files or directories...]\n";
    return 0;
  }

  Archive archive;
  for (const auto& input : options.inputs) {
    archive.addInput(input, options.prefix);
  }
  for (const auto& manifest : options.manifests) {
    archive.addManifest(manifest);
  }

  for (const auto& path : {options.output, options.depfile}) {
    if (!path.empty() && archive.dependencies.contains(fs::weakly_canonical(fs::absolute(path)))) {
      throw std::runtime_error("Output would overwrite an input " + path.string());
    }
  }
  writeSource(archive, options.output);
  if (!options.depfile.empty()) {
    writeDependencies(archive, options);
  }
  return 0;
} catch (const std::exception& error) {
  std::cerr << "grc " << error.what() << '\n';
  return 1;
}

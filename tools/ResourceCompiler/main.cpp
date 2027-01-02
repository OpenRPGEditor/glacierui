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
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

bool fail(std::string_view message) {
  std::cerr << "grc " << message << '\n';
  return false;
}

struct Input {
  fs::path path;
  std::string prefix;
};

struct Options {
  fs::path output;
  fs::path depfile;
  std::vector<Input> inputs;
  std::vector<fs::path> manifests;
  bool help = false;
  bool debug = false;
};

bool parseOptions(int argc, char** argv, Options& options) {
  std::string prefix;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--help") {
      options.help = true;
      return true;
    }

    if (!argument.starts_with('-')) {
      if (argument.ends_with(".grc")) {
        options.manifests.emplace_back(argument);
      } else {
        options.inputs.push_back({argument, prefix});
      }

      continue;
    }

    if (++i == argc) {
      return fail("Missing value for " + argument);
    }

    if (argument == "-o") {
      options.output = argv[i];
    } else if (argument == "--depfile") {
      options.depfile = argv[i];
    } else if (argument == "--prefix") {
      prefix = argv[i];
    } else if (argument == "--config") {
      options.debug = std::string_view(argv[i]) == "Debug";
    } else if (argument == "--manifest" || argument == "-m") {
      options.manifests.emplace_back(argv[i]);
    } else {
      return fail("Unknown option " + argument);
    }
  }

  return !options.output.empty() || fail("Specify an output file with -o");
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
    return {};
  }

  for (unsigned char ch : name) {
    if (ch < 32) {
      return {};
    }
  }

  for (const auto& part : fs::path(name)) {
    if (part == "." || part == "..") {
      return {};
    }
  }

  return name;
}

enum class Embed {
  Always,
  Debug,
  Never,
  Invalid
};

Embed embedMode(const Json& entry) {
  const auto mode = entry.find("embed");
  if (mode == entry.end() || *mode == true || *mode == "embed") {
    return Embed::Always;
  }

  if (*mode == false || *mode == "drop") {
    return Embed::Never;
  }

  if (*mode == "dev") {
    return Embed::Debug;
  }

  return Embed::Invalid;
}

// Use the virtual path as the sort key so directory traversal order cannot change the generated file.
struct Archive {
  std::multimap<std::string, fs::path> files;
  std::set<fs::path> dependencies;

  bool depend(const fs::path& source) {
    std::error_code ec;
    const auto path = fs::canonical(source, ec);
    if (ec) {
      return fail("Cannot resolve " + source.string());
    }

    dependencies.insert(path);
    return true;
  }

  bool add(const fs::path& source, const std::string& prefix, const std::string& alias) {
    const auto path = resourcePath(prefix, alias);
    if (path.empty()) {
      return fail("Invalid resource path " + prefix + "/" + alias);
    }

    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) {
      return fail("Missing input " + source.string());
    }

    files.emplace(":/" + path, source);
    return depend(source);
  }

  bool addInput(const fs::path& source, const std::string& prefix) {
    std::error_code ec;
    if (!fs::is_directory(source, ec)) {
      return add(source, prefix, source.filename().generic_string());
    }

    for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
      const auto status = it->symlink_status(ec);
      if (ec) {
        break;
      }

      if (fs::is_regular_file(status) && !add(it->path(), prefix, it->path().lexically_relative(source).generic_string())) {
        return false;
      }
    }

    return !ec || fail("Cannot scan " + source.string());
  }

  bool addEntries(const Json& entries, const fs::path& base, const std::string& prefix, bool debug) {
    const auto location = prefix.empty() ? base.generic_string() : prefix;
    if (!entries.is_array()) {
      return fail("Expected a files array under " + location);
    }

    for (const auto& entry : entries) {
      if (entry.is_string()) {
        const auto& path = entry.get_ref<const std::string&>();
        if (!add(base / path, prefix, path)) {
          return false;
        }

        continue;
      }

      if (!entry.is_object()) {
        return fail("Expected a string or object under " + location);
      }

      // Excluded groups prune their entire subtree before resolving inputs.
      const auto mode = embedMode(entry);
      if (mode == Embed::Invalid) {
        return fail("Invalid embed mode (expected embed, dev, drop, true or false) under " + location);
      }

      if (mode == Embed::Never || (mode == Embed::Debug && !debug)) {
        continue;
      }

      for (const char* key : {"path", "alias", "prefix"}) {
        if (entry.contains(key) && !entry[key].is_string()) {
          return fail(std::string("Expected a string for ") + key + " under " + location);
        }
      }

      const auto path = entry.value("path", "");
      const auto alias = entry.value("alias", path);
      if (entry.contains("files")) {
        const auto name = entry.value("prefix", alias);
        const auto nested = name.empty() ? prefix : resourcePath(prefix, name);
        if (!name.empty() && nested.empty()) {
          return fail("Invalid group path " + name);
        }

        if (!addEntries(entry["files"], base / path, nested, debug)) {
          return false;
        }
      } else if (path.empty()) {
        return fail("Missing file path under " + location);
      } else if (!add(base / path, prefix, alias)) {
        return false;
      }
    }

    return true;
  }

  bool addManifest(const fs::path& manifest, bool debug) {
    if (!depend(manifest)) {
      return false;
    }

    std::ifstream input(manifest);
    if (!input) {
      return fail("Cannot open " + manifest.string());
    }

    const auto root = Json::parse(input, nullptr, false);
    if (input.bad() || !root.is_object() || !root.contains("files") || (root.contains("prefix") && !root["prefix"].is_string())) {
      return fail("Invalid manifest " + manifest.string());
    }

    return addEntries(root["files"], manifest.parent_path(), root.value("prefix", ""), debug);
  }
};

struct CompressedFile {
  std::vector<unsigned char> bytes;
  std::size_t originalSize;
};

bool compressFile(const fs::path& path, CompressedFile& result) {
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec) {
    return fail("Cannot read " + path.string());
  }

  if (size > std::numeric_limits<uLong>::max() || size > std::numeric_limits<std::streamsize>::max()) {
    return fail("Input too large for zlib " + path.string());
  }

  std::ifstream input(path, std::ios::binary);
  std::vector<unsigned char> bytes(size);
  if (!input || (size && !input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))) {
    return fail("Cannot read " + path.string());
  }

  const auto length = static_cast<uLong>(size);
  auto capacity = compressBound(length);
  std::vector<unsigned char> compressed(capacity);
  if (compress2(compressed.data(), &capacity, bytes.data(), length, Z_BEST_COMPRESSION) != Z_OK) {
    return fail("Compression failed for " + path.string());
  }

  compressed.resize(capacity);
  result = {std::move(compressed), bytes.size()};
  return true;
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

bool writeSource(const Archive& archive, const fs::path& path) {
  // Equal files share a single byte array even when their virtual paths differ.
  // Validate every alias before opening the output so conflicts leave it intact.
  std::map<std::vector<unsigned char>, unsigned> payloads;

  struct Payload {
    unsigned id;
    std::size_t size;
  };

  std::map<fs::path, Payload> sources;
  std::ostringstream index;
  std::map<std::string_view, decltype(sources)::iterator> aliases;
  for (const auto& [name, file] : archive.files) {
    auto [source, inserted] = sources.try_emplace(file);
    if (inserted) {
      CompressedFile compressed;
      if (!compressFile(file, compressed)) {
        return false;
      }

      const auto payload = payloads.try_emplace(std::move(compressed.bytes), payloads.size()).first;
      source->second = {payload->second, compressed.originalSize};
    }

    const auto [id, size] = source->second;
    const auto [alias, unique] = aliases.emplace(name, source);
    if (!unique) {
      const auto original = alias->second;
      if (id != original->second.id) {
        return fail("Conflicting resource " + name + " from " + original->first.string() + " and " + file.string());
      }

      continue;
    }

    index << "  {" << std::quoted(name) << ", gkResource" << id << ", " << size << "},\n";
  }

  std::ofstream output(path, std::ios::binary);
  if (!output) {
    return fail("Cannot open " + path.string());
  }

  output << "// Generated by grc.\n";
  if (archive.files.empty()) {
    output.close();
    return output.good() || fail("Cannot write " + path.string());
  }

  output << "#include \"glacier/core/Resource.hpp\"\n\nnamespace {\n";
  for (const auto& [bytes, id] : payloads) {
    writeBytes(output, "gkResource" + std::to_string(id), bytes);
  }

  output << "constexpr glacier::Resource::Entry gkEntries[] = {\n" << index.str() << "};\n\n";
  output << "const bool gkMounted = glacier::Resource::mount(gkEntries);\n";
  output << "} // namespace\n";
  output.close();
  return output.good() || fail("Cannot write " + path.string());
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

bool writeDependencies(const Archive& archive, const Options& options) {
  std::ofstream output(options.depfile);
  output << escapeDependency(options.output) << ':';
  for (const auto& input : archive.dependencies) {
    output << ' ' << escapeDependency(input);
  }

  output << '\n';
  output.close();
  return output.good() || fail("Cannot write " + options.depfile.string());
}

bool compile(const Options& options) {
  Archive archive;
  for (const auto& input : options.inputs) {
    if (!archive.addInput(input.path, input.prefix)) {
      return false;
    }
  }

  for (const auto& manifest : options.manifests) {
    if (!archive.addManifest(manifest, options.debug)) {
      return false;
    }
  }

  for (const auto& path : {options.output, options.depfile}) {
    if (path.empty()) {
      continue;
    }

    std::error_code ec;
    const auto absolute = fs::absolute(path, ec);
    if (ec) {
      return fail("Cannot resolve " + path.string());
    }

    const auto destination = fs::weakly_canonical(absolute, ec);
    if (ec) {
      return fail("Cannot resolve " + path.string());
    }

    if (archive.dependencies.contains(destination)) {
      return fail("Output would overwrite an input " + path.string());
    }
  }

  return writeSource(archive, options.output) && (options.depfile.empty() || writeDependencies(archive, options));
}
} // namespace

int main(int argc, char** argv) {
  Options options;
  if (!parseOptions(argc, argv, options)) {
    return 1;
  }

  if (options.help) {
    std::cout << "grc -o output.cpp [--config Debug|Release] [--prefix /path] [--manifest file.grc] [files or directories...]\n"
                 "Each --prefix applies to following files and directories. Manifests use their own prefixes.\n"
                 "Entries marked dev are embedded only with --config Debug. The default is Release.\n";
    return 0;
  }

  return compile(options) ? 0 : 1;
}

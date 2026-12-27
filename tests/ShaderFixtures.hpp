#ifndef GLACIER_TEST_SHADER_FIXTURES_HPP
#define GLACIER_TEST_SHADER_FIXTURES_HPP

#ifdef GLACIER_TEST_SHADER_ROOT
#include <filesystem>
#include <fstream>
#include <iterator>
#else
#include "glacier/core/Resource.hpp"
#endif
#include <string>

namespace glacier::test {
inline std::string shaderSource(const std::string& name) {
#ifdef GLACIER_TEST_SHADER_ROOT
  namespace fs = std::filesystem;
  std::ifstream file(fs::path(GLACIER_TEST_SHADER_ROOT) / name, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
#else
  const auto data = Resource::read(":/test/shaders/" + name);
  if (!data) {
    return {};
  }

  return {data->begin(), data->end()};
#endif
}
} // namespace glacier::test

#endif

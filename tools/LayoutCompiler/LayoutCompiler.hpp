#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace glacier {
// Write a standalone C11 data table (.h) or a GlacierUI LayoutDefinition (.hpp).
[[nodiscard]] bool compileLayout(std::string_view json, const std::filesystem::path& output, std::string_view symbol, std::string& error);

// Write an extern declaration and its matching .c or .cpp definition.
[[nodiscard]] bool compileLayoutPair(std::string_view json, const std::filesystem::path& outputHeader, std::string_view symbol, std::string& error);
} // namespace glacier

namespace guic {
[[nodiscard]] std::string defaultSymbol(std::string_view stem);
[[nodiscard]] bool validSymbol(std::string_view name);
} // namespace guic

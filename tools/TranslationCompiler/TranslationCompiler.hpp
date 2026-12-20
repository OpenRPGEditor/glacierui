#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace glacier::translation {
// The filename selects the input format and labels diagnostics. Failure leaves the previous output intact.
[[nodiscard]] bool compile(std::string_view text, std::string_view filename, std::string& bytes, std::string& error);
[[nodiscard]] bool compileFile(const std::filesystem::path& source, const std::filesystem::path& destination, std::string& error);
} // namespace glacier::translation

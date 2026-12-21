#include "glacier/core/Translation.hpp"

#include <filesystem>
#include <iostream>
#include <source_location>

int main(int argc, const char* argv[]) {
  bool passed = true;
  const auto require = [&passed](bool condition, const std::source_location location = std::source_location::current()) {
    if (!condition) {
      std::cerr << "Catalog check failed at " << location.file_name() << ':' << location.line() << '\n';
      passed = false;
    }
  };

  if (argc != 2) {
    return 2;
  }

  const std::filesystem::path root(argv[1]);
  const auto common = root / "glacier.ja.mo";
  const auto designer = root / "glacier-designer.ja.mo";
  glacier::TranslationCatalog core;
  glacier::TranslationCatalog tools;
  require(glacier::moloader::merge(common, core));
  require(glacier::moloader::merge(designer, tools));
  require(core["Save"] == "保存" && core["Select All"] == "すべて選択");
  require(!core.contains("Tab order") && !core.contains("GlacierUI Layout Editor") && !core.contains("Hello, Glacier!"));
  require(tools["Tab order"] == "タブ順" && tools["Buddies"] == "ラベルの関連付け");
  for (const auto& [key, value] : tools) {
    require(!core.contains(key) && !value.empty());
  }

  auto& service = glacier::translations();
  require(service.load({common}));
  require(glacier::tr("Back") == "戻る" && glacier::tr("Properties") == "Properties");
  require(service.merge(designer));
  require(glacier::tr("Properties") == "プロパティ" && glacier::tr("Back") == "戻る");
  require(glacier::trFormat("Updated {} and {}", "Window.hpp", "Window.cpp") == "Window.hpp と Window.cpp を更新しました");
  require(service.reload() && glacier::tr("Tab order") == "タブ順");
  require(service.load({common}));
  require(glacier::tr("Tab order") == "Tab order");
  return passed ? 0 : 1;
}

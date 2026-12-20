#include "glacier/core/SettingsManager.hpp"

#include <cassert>
#include <chrono>
#include <deque>
#include <fstream>
#include <limits>

using namespace glacier;
namespace fs = std::filesystem;

int main() {
  enum class Mode : std::uint8_t { Map, Event };
  SettingsManager manager("Test", "Glacier");
  std::error_code error;
  const auto root = fs::temp_directory_path(error) / ("glacier-settings-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(!error && fs::create_directory(root, error));
  manager.setConfigDirectory(root);
  assert(manager.fileName() == "settings.json");
  assert(!manager.load());
  assert(!manager.isDirty());

  const auto legacy = root / "settings.ini";
  std::ofstream(legacy, std::ios::binary) << "theme=dark\r\ndock.leftRatio=0.45\r\nlastProject=folder=one\r\n";
  assert(manager.load() && manager.isDirty());
  assert(manager.value("lastProject") == "folder=one");
  assert(manager.getValue<std::string>("theme") == "dark");
  assert(manager.contains("dock.leftRatio"));
  using Recent = std::deque<std::pair<std::string, std::string>>;
  const Recent recent{{"Name", "project1"}, {"Another", "project2"}};
  assert(manager.setValue<Recent>("mru", recent));
  assert(manager.getValue<Recent>("mru") == recent);
  assert(manager.appendValue<bool>("mru", true));
  assert(manager.getValue<Recent>("mru").empty());
  assert(manager.setValue<double>("ui/scale", 1.75));
  assert(manager.setValue("windows/0/visible", false));
  assert(manager.setValue("windows/1/title", "First\nSecond"));
  assert(manager.setValue("editor/mode", Mode::Event));
  assert(manager.appendValue("recent", "A"));
  assert(manager.appendValue("recent", "B"));
  assert(manager.getArraySize("windows") == 2);
  assert(manager.getArrayElement<std::string>("recent", 1) == "B");
  assert(manager.getArrayElement<int>("recent", 0, 17) == 17);
  assert(manager.getArrayElement<int>("recent", 2, 4) == 4);
  assert(manager.save() && !manager.isDirty());
  assert(fs::is_regular_file(legacy));
  assert(fs::is_regular_file(root / "settings.json"));
  assert(manager.setValue("windows/0/visible", false) && !manager.isDirty());
  assert(!manager.setValue("windows/0/visible/sub", 1));
  assert(!manager.setValue("bogus/9223372036854775807/new", 1));
  assert(!manager.contains("bogus") && !manager.isDirty());
  manager.clear();
  assert(manager.isDirty() && manager.load());
  assert(manager.getValue<Mode>("editor/mode") == Mode::Event);
  assert(manager.getValue<float>("ui/scale") == 1.75f);
  assert(!manager.getValue<bool>("windows/0/visible", true));
  assert(manager.getValue<int>("windows/0/visible", -1) == -1);
  assert(manager.value("windows/1/title") == "First\nSecond");
  manager.remove("recent/0");
  assert(manager.getArraySize("recent") == 1 && manager.value("recent/0") == "B");
  assert(manager.setValue("limit", std::numeric_limits<std::uint64_t>::max()));
  assert(manager.getValue<int>("limit", -1) == -1);
  assert(manager.setValue("limit", -1));
  assert(manager.getValue<unsigned>("limit", 42) == 42);
  assert(manager.save());
  const auto backup = manager.serialize();
  std::ofstream(root / "settings.json") << R"({"partial":)";
  assert(!manager.load() && manager.serialize() == backup);
  assert(!manager.deserialize("[]") && manager.serialize() == backup);
  assert(manager.saveForce() && manager.load());
  assert(manager.serialize() == backup);
  assert(manager.setValue("bad", std::string("\xff")));
  assert(!manager.save() && manager.isDirty());
  assert(manager.load() && manager.serialize() == backup);

  const auto defaults = root / "defaults.json";
  std::ofstream(defaults) << R"({"ui":{"scale":1,"enabled":true},"windows":[1,2,3],"editor":false})";
  assert(manager.loadMerged(defaults));
  assert(manager.getValue<bool>("ui/enabled"));
  assert(manager.getValue<float>("ui/scale") == 1.75f);
  assert(manager.getArraySize("windows") == 2);
  assert(manager.getValue<Mode>("editor/mode") == Mode::Event);
  assert(!manager.isDirty());
  assert(manager.merge({{"ui", {{"scale", 2.0}}}}) && manager.isDirty());
  assert(manager.getValue<bool>("ui/enabled"));
  assert(!manager.saveForce(root) && manager.isDirty());
  assert(manager.save());
  assert(manager.save(root / "backup" / "copy.json"));
  assert(manager.load(root / "backup" / "copy.json"));
  assert(manager.getValue<double>("ui/scale") == 2.0);
  fs::remove_all(root, error);
  assert(!error);
}

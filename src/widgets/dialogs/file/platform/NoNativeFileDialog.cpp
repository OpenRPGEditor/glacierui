#include "../NativeFileDialog.hpp"

namespace glacier::detail {
std::shared_ptr<NativeFileDialog> NativeFileDialog::show(render::RenderWindow&, const FileDialog::Options&) {
  return {};
}
} // namespace glacier::detail

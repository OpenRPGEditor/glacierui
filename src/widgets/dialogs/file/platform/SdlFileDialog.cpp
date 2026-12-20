#include "../NativeFileDialog.hpp"
#include <SDL3/SDL.h>

namespace glacier::detail {
namespace {
struct Request {
  std::shared_ptr<NativeFileDialog> result = std::make_shared<NativeFileDialog>();
  FileDialog::Options options;
  std::vector<SDL_DialogFileFilter> filters;
};

// SDL may complete on a worker thread after the owning widget has closed.
void SDLCALL completed(void* data, const char* const* paths, int) {
  std::unique_ptr<Request> request(static_cast<Request*>(data));
  auto& result = *request->result;
  using enum NativeFileDialog::Status;
  if (!paths) {
    result.status = Failed;
  } else if (!paths[0]) {
    result.status = Cancelled;
  } else {
    result.path = fromText(paths[0]);
    result.status = Selected;
  }
}
} // namespace

std::shared_ptr<NativeFileDialog> NativeFileDialog::show(render::RenderWindow& owner, const FileDialog::Options& options) {
  const char* driver = SDL_GetCurrentVideoDriver();
  if (!driver || std::string_view(driver) == "offscreen" || std::string_view(driver) == "dummy") {
    return {};
  }

  auto* parent = SDL_GetWindowFromID(owner.nativeWindowId());
  if (!parent) {
    return {};
  }

  const auto props = SDL_CreateProperties();
  if (!props) {
    return {};
  }

  auto request = std::make_unique<Request>();
  request->options = options;
  for (const auto& filter : request->options.filters) {
    request->filters.push_back({filter.label.c_str(), filter.extensions.c_str()});
  }

  const auto location = pathText(options.fileName.empty() ? options.directory : options.directory / options.fileName);
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, parent);
  SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, options.title.c_str());
  SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, location.c_str());
  if (!request->filters.empty() && options.mode != FileDialog::Mode::Directory) {
    SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, request->filters.data());
    SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, request->filters.size());
  }

  auto result = request->result;
  using enum FileDialog::Mode;
  const auto type = options.mode == SaveFile ? SDL_FILEDIALOG_SAVEFILE : options.mode == Directory ? SDL_FILEDIALOG_OPENFOLDER : SDL_FILEDIALOG_OPENFILE;
  SDL_ShowFileDialogWithProperties(type, completed, request.release(), props);
  SDL_DestroyProperties(props);
  return result;
}
} // namespace glacier::detail

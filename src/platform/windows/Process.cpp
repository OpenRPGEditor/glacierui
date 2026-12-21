#include "platform/ProcessPriv.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <windows.h>

namespace glacier::platform {
namespace {
struct Close {
  void operator()(HANDLE handle) const noexcept {
    CloseHandle(handle);
  }
};

using Handle = std::unique_ptr<void, Close>;

void failure(ProcessResult& result, const char* operation, DWORD code = GetLastError()) {
  result.status = -1;
  result.error = std::string(operation) + " failed (Windows error " + std::to_string(code) + ")";
}

bool decode(const std::string& bytes, std::wstring& text) {
  if (bytes.size() > std::numeric_limits<int>::max() || bytes.contains('\0')) {
    return false;
  }

  text.clear();
  if (bytes.empty()) {
    return true;
  }

  const auto size = static_cast<int>(bytes.size());
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.c_str(), size, nullptr, 0);
  if (count <= 0) {
    return false;
  }

  text.resize(static_cast<std::size_t>(count));
  return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.c_str(), size, text.data(), count) == count;
}

// The Windows CRT consumes pairs of backslashes before a quote. Escape the
// quote itself and double trailing backslashes before the closing delimiter.
bool appendArgument(std::wstring& command, std::wstring_view argument) {
  constexpr std::size_t limit = 32767;
  if (argument.size() >= limit || argument.contains(L'\0')) {
    return false;
  }

  if (!command.empty()) {
    command.push_back(L' ');
  }

  command.push_back(L'"');
  std::size_t slashes{};
  for (const auto character : argument) {
    if (character == L'\\') {
      ++slashes;
      continue;
    }

    command.append(character == L'"' ? (slashes * 2) + 1 : slashes, L'\\');
    command.push_back(character);
    slashes = 0;
  }

  command.append(slashes * 2, L'\\');
  command.push_back(L'"');
  return command.size() < limit;
}

struct NameOrder {
  bool operator()(const std::wstring& left, const std::wstring& right) const {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
  }
};

bool environment(const ProcessOptions& options, std::wstring& block, ProcessResult& result) {
  if (options.removedPrefixes.empty() && options.variables.empty()) {
    return true;
  }

  std::vector<std::wstring> prefixes;
  for (const auto& prefix : options.removedPrefixes) {
    if (!decode(prefix, prefixes.emplace_back())) {
      result.error = "Invalid UTF-8 environment prefix";
      return false;
    }
  }

  const std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> source(GetEnvironmentStringsW(), FreeEnvironmentStringsW);
  if (!source) {
    failure(result, "GetEnvironmentStringsW");
    return false;
  }

  std::map<std::wstring, std::wstring, NameOrder> entries;
  for (const auto* cursor = source.get(); *cursor != L'\0';) {
    const auto* key = cursor;
    const std::wstring_view item(key);
    cursor += item.size() + 1;
    // Preserve Windows' hidden per-drive working directories (e.g. =C:=...).
    const auto split = item.find(L'=', 1);
    if (split == std::wstring_view::npos) {
      continue;
    }

    const auto name = item.substr(0, split);
    const bool removed = std::ranges::any_of(prefixes, [&](const auto& prefix) {
      const auto size = static_cast<int>(prefix.size());
      return prefix.empty() || (prefix.size() <= name.size() && CompareStringOrdinal(key, size, prefix.c_str(), size, TRUE) == CSTR_EQUAL);
    });

    if (!removed) {
      entries.emplace(name, item.substr(split + 1));
    }
  }

  for (const auto& [key, value] : options.variables) {
    std::wstring name;
    std::wstring text;
    if (key.empty() || key.contains('=') || !decode(key, name) || !decode(value, text)) {
      result.error = "Invalid process environment variable";
      return false;
    }

    entries.insert_or_assign(std::move(name), std::move(text));
  }

  for (const auto& [name, value] : entries) {
    block.append(name).push_back(L'=');
    block.append(value).push_back(L'\0');
  }

  // std::wstring supplies the final terminator, even for an empty block.
  if (block.empty()) {
    block.push_back(L'\0');
  }

  return true;
}

Handle nullDevice(DWORD access) {
  SECURITY_ATTRIBUTES security{.nLength = sizeof(SECURITY_ATTRIBUTES), .bInheritHandle = TRUE};
  auto* const handle = CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE, &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  return Handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle);
}

struct Stream {
  Handle reader;
  Handle writer;

  bool open(bool capture, DWORD standard) {
    HANDLE output{};
    if (!capture) {
      auto* const original = GetStdHandle(standard);
      if (original == nullptr || original == INVALID_HANDLE_VALUE) {
        writer = nullDevice(GENERIC_WRITE);
        return writer != nullptr;
      }

      auto* const process = GetCurrentProcess();
      if (DuplicateHandle(process, original, process, &output, 0, TRUE, DUPLICATE_SAME_ACCESS) == FALSE) {
        return false;
      }

      writer.reset(output);
      return true;
    }

    HANDLE input{};
    if (CreatePipe(&input, &output, nullptr, 0) == FALSE) {
      return false;
    }

    reader.reset(input);
    writer.reset(output);
    return SetHandleInformation(output, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) != FALSE;
  }
};

bool drain(Handle& stream, bool diagnostic, const ProcessOptions& options, ProcessResult& result) {
  if (!stream) {
    return true;
  }

  // Consume only the bytes already available to this sole reader. A busy
  // child cannot starve the other stream or block the editor's event loop.
  DWORD available{};
  if (PeekNamedPipe(stream.get(), nullptr, 0, nullptr, &available, nullptr) == FALSE) {
    const auto code = GetLastError();
    if (code == ERROR_BROKEN_PIPE || code == ERROR_PIPE_NOT_CONNECTED) {
      stream.reset();
      return true;
    }

    failure(result, "PeekNamedPipe", code);
    return false;
  }

  if (available == 0) {
    return true;
  }

  std::array<char, 8192> buffer{};
  while (available != 0) {
    DWORD count{};
    const auto amount = std::min(available, static_cast<DWORD>(buffer.size()));
    if (ReadFile(stream.get(), buffer.data(), amount, &count, nullptr) == FALSE) {
      failure(result, "ReadFile");
      return false;
    }

    if (count == 0) {
      break;
    }

    if (!result.append(diagnostic, buffer.data(), count, options)) {
      return false;
    }

    available -= count;
  }

  return true;
}

class WindowsChild final : public ChildProcess {
public:
  WindowsChild(Handle process, Handle output, Handle diagnostic, const ProcessOptions& options)
  : m_process(std::move(process))
  , m_output(std::move(output))
  , m_diagnostic(std::move(diagnostic)) {
    m_limits.capture = options.capture;
    m_limits.outputLimit = options.outputLimit;
    m_limits.errorLimit = options.errorLimit;
  }

  WindowsChild(const WindowsChild&) = delete;
  WindowsChild& operator=(const WindowsChild&) = delete;
  WindowsChild(WindowsChild&&) = delete;
  WindowsChild& operator=(WindowsChild&&) = delete;

  ~WindowsChild() override {
    stop();
  }

  bool poll(ProcessResult& result) override {
    if (!m_process) {
      return false;
    }

    const DWORD state = WaitForSingleObject(m_process.get(), 0);
    if (state == WAIT_FAILED) {
      failure(result, "WaitForSingleObject");
      stop();
      return false;
    }

    if (!drain(m_output, false, m_limits, result) || !drain(m_diagnostic, true, m_limits, result)) {
      result.status = -1;
      stop();
      return false;
    }

    if (state == WAIT_TIMEOUT) {
      return true;
    }

    DWORD status{};
    if (GetExitCodeProcess(m_process.get(), &status) == FALSE) {
      failure(result, "GetExitCodeProcess");
    } else {
      result.status = static_cast<int>(status);
    }

    m_process.reset();
    m_output.reset();
    m_diagnostic.reset();
    return false;
  }

  void stop() override {
    if (m_process && WaitForSingleObject(m_process.get(), 0) == WAIT_TIMEOUT) {
      TerminateProcess(m_process.get(), 1);
      WaitForSingleObject(m_process.get(), INFINITE);
    }

    m_process.reset();
    m_output.reset();
    m_diagnostic.reset();
  }

private:
  Handle m_process;
  Handle m_output;
  Handle m_diagnostic;
  ProcessOptions m_limits;
};
} // namespace

std::unique_ptr<ChildProcess> launchProcess(const std::filesystem::path& program, const std::vector<std::string>& arguments, const ProcessOptions& options, ProcessResult& result) {
  std::wstring command;
  if (program.empty() || program.native().contains(L'"') || options.directory.native().contains(L'\0') || !appendArgument(command, program.native())) {
    result.error = "Invalid executable or working directory";
    return {};
  }

  std::wstring text;
  for (const auto& argument : arguments) {
    if (!decode(argument, text) || !appendArgument(command, text)) {
      result.error = "Invalid UTF-8 argument or command line too long";
      return {};
    }
  }

  std::wstring block;
  if (!environment(options, block, result)) {
    return {};
  }

  const auto input = nullDevice(GENERIC_READ);
  Stream output;
  Stream diagnostic;
  if (!input || !output.open(options.capture, STD_OUTPUT_HANDLE) || !diagnostic.open(options.capture, STD_ERROR_HANDLE)) {
    failure(result, "Preparing process streams");
    return {};
  }

  // Only these duplicates may reach the child, even if unrelated files or
  // pipes in the editor were opened with inheritance enabled.
  std::array handles{input.get(), output.writer.get(), diagnostic.writer.get()};
  SIZE_T size{};
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  if (size == 0) {
    failure(result, "InitializeProcThreadAttributeList");
    return {};
  }

  const auto storage = std::make_unique_for_overwrite<std::byte[]>(size);
  auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.get());
  if (InitializeProcThreadAttributeList(list, 1, 0, &size) == FALSE) {
    failure(result, "InitializeProcThreadAttributeList");
    return {};
  }

  const std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)> attributes(list, DeleteProcThreadAttributeList);
  if (UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, static_cast<void*>(handles.data()), sizeof(handles), nullptr, nullptr) == FALSE) {
    failure(result, "UpdateProcThreadAttribute");
    return {};
  }

  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = input.get();
  startup.StartupInfo.hStdOutput = output.writer.get();
  startup.StartupInfo.hStdError = diagnostic.writer.get();
  startup.lpAttributeList = attributes.get();
  PROCESS_INFORMATION process{};
  const DWORD flags = CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT | (options.capture ? CREATE_NO_WINDOW : 0U);
  if (CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE, flags, block.empty() ? nullptr : block.data(), options.directory.empty() ? nullptr : options.directory.c_str(),
                     &startup.StartupInfo, &process) == FALSE) {
    failure(result, "CreateProcessW");
    return {};
  }

  const Handle thread(process.hThread);
  result.pid = process.dwProcessId;
  return std::make_unique<WindowsChild>(Handle(process.hProcess), std::move(output.reader), std::move(diagnostic.reader), options);
}
} // namespace glacier::platform

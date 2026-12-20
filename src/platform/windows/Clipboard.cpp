#include "../Clipboard.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <windows.h>

namespace glacier::platform {
namespace {
// SDL's Windows clipboard keeps arbitrary MIME formats private. Publish them
// directly so native applications can retrieve them in registration order.
struct Session {
  explicit Session(bool writing) {
    HWND owner = GetActiveWindow();
    if (writing && !owner) {
      m_owner = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
      owner = m_owner;
    }

    opened = (!writing || owner) && OpenClipboard(owner);
  }

  ~Session() {
    if (opened) {
      CloseClipboard();
    }

    if (m_owner) {
      DestroyWindow(m_owner);
    }
  }

  bool opened{};
  HWND m_owner{};
};

bool publish(UINT format, std::string_view data) {
  HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, data.size());
  if (!memory) {
    return false;
  }

  if (void* bytes = GlobalLock(memory)) {
    std::memcpy(bytes, data.data(), data.size());
    GlobalUnlock(memory);
    if (SetClipboardData(format, memory)) {
      return true;
    }
  }

  GlobalFree(memory);
  return false;
}

std::optional<std::string> read(UINT format) {
  Session session(false);
  if (!session.opened || !format) {
    return std::nullopt;
  }

  const auto memory = GetClipboardData(format);
  if (!memory) {
    return std::nullopt;
  }

  const auto* bytes = static_cast<const char*>(GlobalLock(memory));
  if (!bytes) {
    return std::nullopt;
  }

  std::string result(bytes, GlobalSize(memory));
  GlobalUnlock(memory);
  return result;
}
} // namespace

bool Clipboard::set(const Types& types, std::string_view data) {
  std::vector<UINT> formats;
  for (const auto& type : types) {
    const auto id = RegisterClipboardFormatA(type.c_str());
    if (!id) {
      return false;
    }

    formats.push_back(id);
  }

  Session session(true);
  if (!session.opened || !EmptyClipboard()) {
    return false;
  }

  bool ok = true;
  for (const auto format : formats) {
    if (!publish(format, data)) {
      ok = false;
    }
  }

  return ok;
}

std::optional<std::string> Clipboard::get(const std::string& type) {
  return read(RegisterClipboardFormatA(type.c_str()));
}

bool Clipboard::has(const Types& types) {
  for (const auto& type : types) {
    if (const auto id = RegisterClipboardFormatA(type.c_str()); id && IsClipboardFormatAvailable(id)) {
      return true;
    }
  }

  return false;
}

bool Clipboard::setText(std::string_view text) {
  if (text.size() > std::numeric_limits<int>::max()) {
    return false;
  }

  const int size = static_cast<int>(text.size());
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
  if (!count && size) {
    return false;
  }

  std::wstring wide(count, L'\0');
  if (count && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, wide.data(), count)) {
    return false;
  }

  Session session(true);
  return session.opened && EmptyClipboard() && publish(CF_UNICODETEXT, {reinterpret_cast<const char*>(wide.c_str()), (wide.size() + 1) * sizeof(wchar_t)});
}

std::optional<std::string> Clipboard::text() {
  const auto bytes = read(CF_UNICODETEXT);
  if (!bytes || bytes->size() < sizeof(wchar_t)) {
    return std::nullopt;
  }

  std::wstring wide(bytes->size() / sizeof(wchar_t), L'\0');
  std::memcpy(wide.data(), bytes->data(), wide.size() * sizeof(wchar_t));
  const auto length = wide.find(L'\0');
  if (length > std::numeric_limits<int>::max()) {
    return std::nullopt;
  }

  if (!length) {
    return std::string{};
  }

  const int size = static_cast<int>(length);
  const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size, nullptr, 0, nullptr, nullptr);
  if (!count) {
    return std::nullopt;
  }

  std::string result(count, '\0');
  if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size, result.data(), count, nullptr, nullptr)) {
    return std::nullopt;
  }

  return result;
}
} // namespace glacier::platform

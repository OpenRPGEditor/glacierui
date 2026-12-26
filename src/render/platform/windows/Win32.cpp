#include "glacier/core/Image.hpp"
#include "glacier/core/Keyboard.hpp"
#include "render/platform/ShortcutPriv.hpp"
#include "render/platform/Surface.hpp"
#include "render/platform/windows/Win32Cursor.hpp"
#include <windows.h>
#include <windowsx.h>

#include <basetsd.h>
#include <errhandlingapi.h>
#include <minwindef.h>
#include <string>
#include <utility>
#include <windef.h>
#include <winuser.h>

namespace glacier::render {
namespace {
std::wstring wide(const char* text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  std::wstring result(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text, -1, result.data(), n);
  return result;
}

Key keyCode(WPARAM code) {
  if (code >= VK_F1 && code <= VK_F24) {
    return functionKey(static_cast<unsigned>(1 + code - VK_F1));
  }

  switch (code) {
  case VK_BACK:
    return Key::Backspace;
  case VK_ESCAPE:
    return Key::Escape;
  case VK_RETURN:
    return Key::Enter;
  case VK_TAB:
    return Key::Tab;
  case VK_LEFT:
    return Key::Left;
  case VK_RIGHT:
    return Key::Right;
  case VK_UP:
    return Key::Up;
  case VK_DOWN:
    return Key::Down;
  case VK_HOME:
    return Key::Home;
  case VK_END:
    return Key::End;
  case VK_DELETE:
    return Key::Delete;
  case VK_APPS:
    return Key::Menu;
  case VK_PRIOR:
    return Key::PageUp;
  case VK_NEXT:
    return Key::PageDown;
  case VK_INSERT:
    return Key::Insert;
  default: {
    const UINT symbol = MapVirtualKeyExW(static_cast<UINT>(code), MAPVK_VK_TO_CHAR, GetKeyboardLayout(0));
    // The high bit marks a dead key. Leave its composition to WM_CHAR.
    return (symbol & 0x80000000U) != 0 ? Key::Unknown : characterKey(symbol);
  }
  }
}

Key keyPosition(ULONG_PTR flags, Key logical) {
  if ((flags & (ULONG_PTR{1} << 24U)) != 0) {
    return logical;
  }

  // Scan code set 1 assigns the same positions across keyboard layouts.
  switch ((flags >> 16U) & 0xffU) {
  case 0x02:
    return Key::Digit1;
  case 0x03:
    return Key::Digit2;
  case 0x04:
    return Key::Digit3;
  case 0x05:
    return Key::Digit4;
  case 0x06:
    return Key::Digit5;
  case 0x07:
    return Key::Digit6;
  case 0x08:
    return Key::Digit7;
  case 0x09:
    return Key::Digit8;
  case 0x0a:
    return Key::Digit9;
  case 0x0b:
    return Key::Digit0;
  case 0x0c:
    return Key::Minus;
  case 0x0d:
    return Key::Equal;
  case 0x10:
    return Key::Q;
  case 0x11:
    return Key::W;
  case 0x12:
    return Key::E;
  case 0x13:
    return Key::R;
  case 0x14:
    return Key::T;
  case 0x15:
    return Key::Y;
  case 0x16:
    return Key::U;
  case 0x17:
    return Key::I;
  case 0x18:
    return Key::O;
  case 0x19:
    return Key::P;
  case 0x1a:
    return Key::LeftBracket;
  case 0x1b:
    return Key::RightBracket;
  case 0x1e:
    return Key::A;
  case 0x1f:
    return Key::S;
  case 0x20:
    return Key::D;
  case 0x21:
    return Key::F;
  case 0x22:
    return Key::G;
  case 0x23:
    return Key::H;
  case 0x24:
    return Key::J;
  case 0x25:
    return Key::K;
  case 0x26:
    return Key::L;
  case 0x27:
    return Key::Semicolon;
  case 0x28:
    return Key::Apostrophe;
  case 0x29:
    return Key::Grave;
  case 0x2b:
    return Key::Backslash;
  case 0x2c:
    return Key::Z;
  case 0x2d:
    return Key::X;
  case 0x2e:
    return Key::C;
  case 0x2f:
    return Key::V;
  case 0x30:
    return Key::B;
  case 0x31:
    return Key::N;
  case 0x32:
    return Key::M;
  case 0x33:
    return Key::Comma;
  case 0x34:
    return Key::Period;
  case 0x35:
    return Key::Slash;
  default:
    return logical;
  }
}

struct Win32 final : Surface {
  HWND hwnd{};
  HWND popupOwner{};
  HICON windowIcon{};
  DWORD style;
  static inline unsigned next = 1;

  static LRESULT CALLBACK dispatch(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<Win32*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self) {
      return DefWindowProcW(h, msg, wp, lp);
    }

    using enum InputEventType;
    InputEvent e;
    switch (msg) {
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        self->m_pointer.refresh();
        return TRUE;
      }

      return DefWindowProcW(h, msg, wp, lp);
    case WM_CLOSE:
      e.type = Quit;
      break;
    case WM_SIZE:
      e.type = Resize;
      break;
    case WM_MOVE:
      e.type = WindowMoved;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      break;
    case WM_DPICHANGED: {
      auto r = reinterpret_cast<RECT*>(lp);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOACTIVATE | SWP_NOZORDER);
      e.type = DpiChanged;
      break;
    }
    case WM_KILLFOCUS:
      e.type = FocusLost;
      break;
    case WM_MOUSEWHEEL:
      e.type = MouseWheel;
      e.control = (wp & MK_CONTROL) != 0;
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = (wp & MK_SHIFT) != 0;
      e.y = float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
      break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
      e.type = msg == WM_RBUTTONDOWN ? MouseDown : MouseUp;
      e.button = 3;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = (wp & MK_SHIFT) != 0;
      e.control = (wp & MK_CONTROL) != 0;
      e.leftButtonHeld = bool(wp & MK_LBUTTON);
      break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MOUSEMOVE: {
      const bool down = msg == WM_LBUTTONDOWN || msg == WM_MBUTTONDOWN;
      const bool middle = msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP;
      if (msg == WM_MOUSEMOVE) {
        e.type = MouseMove;
      } else if (down) {
        SetCapture(h);
        e.type = MouseDown;
      } else {
        if ((wp & (static_cast<WPARAM>(MK_LBUTTON) | static_cast<WPARAM>(MK_MBUTTON))) == 0 && GetCapture() == h) {
          ReleaseCapture();
        }

        e.type = MouseUp;
      }

      constexpr int leftButton = 1;
      constexpr int middleButton = 2;
      e.button = middle ? middleButton : leftButton;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = (wp & MK_SHIFT) != 0;
      e.control = (wp & MK_CONTROL) != 0;
      e.leftButtonHeld = bool(wp & MK_LBUTTON);
      break;
    }
    case WM_SYSKEYDOWN:
      if (wp != VK_F10 || (static_cast<ULONG_PTR>(lp) & (ULONG_PTR{1} << 29U)) != 0) {
        return DefWindowProcW(h, msg, wp, lp);
      }

      [[fallthrough]];
    case WM_KEYDOWN: {
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = GetKeyState(VK_SHIFT) < 0;
      e.control = GetKeyState(VK_CONTROL) < 0;
      e.meta = GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
      e.altGr = e.control && GetKeyState(VK_RMENU) < 0;
      const auto flags = static_cast<ULONG_PTR>(lp);
      const auto key = keyCode(wp);
      if (!decodeKeyPress(e, key, keyPosition(flags, key), (flags & (ULONG_PTR{1} << 30U)) != 0)) {
        return DefWindowProcW(h, msg, wp, lp);
      }

      break;
    }
    case WM_CHAR: {
      if (wp < 32) {
        return 0;
      }

      wchar_t c = wchar_t(wp);
      char utf[4];
      int n = WideCharToMultiByte(CP_UTF8, 0, &c, 1, utf, 4, nullptr, nullptr);
      e.type = TextInput;
      e.text.assign(utf, n);
      break;
    }
    default:
      return DefWindowProcW(h, msg, wp, lp);
    }

    self->events.push_back(std::move(e));
    return 0;
  }

  Win32(const RenderWindowDesc& d, Surface* parent) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.lpfnWndProc = dispatch;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"GlacierWindow";
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    RegisterClassW(&wc);
    style = d.bordered && !d.popupMenu ? WS_OVERLAPPEDWINDOW : WS_POPUP;
    if (!std::in_range<int>(d.width) || !std::in_range<int>(d.height)) {
      error = "Window dimensions exceed the Win32 coordinate range";
      return;
    }

    auto* const owner = parent != nullptr ? static_cast<HWND>(parent->handle()) : nullptr;
    POINT origin{.x = d.hasPosition ? d.x : CW_USEDEFAULT, .y = d.hasPosition ? d.y : CW_USEDEFAULT};
    if (d.popupMenu && owner != nullptr) {
      popupOwner = owner;
      origin = {.x = d.x, .y = d.y};
      if (ClientToScreen(popupOwner, &origin) == FALSE) {
        error = "ClientToScreen failed: " + std::to_string(GetLastError());
        return;
      }
    }

    hwnd = CreateWindowExW(parent != nullptr ? WS_EX_TOOLWINDOW : 0, wc.lpszClassName, wide(d.title.c_str()).c_str(), style, origin.x, origin.y, static_cast<int>(d.width), static_cast<int>(d.height),
                           owner, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
      error = "CreateWindowEx failed: " + std::to_string(GetLastError());
      return;
    }

    id = next++;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(this));
    resize(d.width, d.height);
    show(true);
  }

  Win32Cursor m_pointer;

  void applyCursor(Cursor::Shape shape) override {
    m_pointer.apply(hwnd, shape);
  }

  ~Win32() {
    if (hwnd) {
      DestroyWindow(hwnd);
    }

    if (windowIcon) {
      DestroyIcon(windowIcon);
    }
  }

  bool setIcon(const Image& icon) override {
    const int size = int(icon.width());
    BITMAPINFO bitmap{};
    auto& header = bitmap.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = size;
    header.biHeight = -size;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    void* pixels{};
    const auto color = CreateDIBSection(nullptr, &bitmap, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!color) {
      return false;
    }

    // Windows alpha icons expect premultiplied BGRA pixels.
    const auto rgba = icon.rgba8();
    auto* bgra = static_cast<uint8_t*>(pixels);
    for (size_t i = 0; i < rgba.size(); i += 4) {
      const auto alpha = rgba[i + 3];
      for (int channel = 0; channel < 3; ++channel) {
        bgra[i + channel] = uint8_t((rgba[i + 2 - channel] * alpha + 127) / 255);
      }

      bgra[i + 3] = alpha;
    }

    const std::vector<uint8_t> maskBits(((size + 15) / 16) * 2 * size, 0);
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = CreateBitmap(size, size, 1, 1, maskBits.data());
    const auto handle = info.hbmMask ? CreateIconIndirect(&info) : nullptr;
    if (info.hbmMask) {
      DeleteObject(info.hbmMask);
    }

    DeleteObject(color);
    if (!handle) {
      return false;
    }

    for (const auto slot : {ICON_SMALL, ICON_BIG}) {
      SendMessageW(hwnd, WM_SETICON, slot, reinterpret_cast<LPARAM>(handle));
    }

    if (windowIcon) {
      DestroyIcon(windowIcon);
    }

    windowIcon = handle;
    return true;
  }

  void* handle() override {
    return hwnd;
  }

  bool isAltPressed() const noexcept override {
    return GetFocus() == hwnd && GetKeyState(VK_MENU) < 0;
  }

  void pump() override {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }

  void requestFocus() override {
    if (IsIconic(hwnd) != FALSE) {
      ShowWindow(hwnd, SW_RESTORE);
    }

    if (GetForegroundWindow() != hwnd) {
      SetForegroundWindow(hwnd);
    }
  }

  void show(bool visible) override {
    if ((IsWindowVisible(hwnd) != FALSE) != visible) {
      ShowWindow(hwnd, visible ? SW_SHOW : SW_HIDE);
    }
  }

  void title(const char* s) override {
    SetWindowTextW(hwnd, wide(s).c_str());
  }

  void border(bool v) override {
    style = v ? WS_OVERLAPPEDWINDOW : WS_POPUP;
    SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_VISIBLE);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
  }

  void resize(int w, int h) override {
    RECT r{0, 0, w, h};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, GetDpiForWindow(hwnd));
    SetWindowPos(hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
  }

  Vec2 position() override {
    POINT pt{};
    ClientToScreen(hwnd, &pt);
    return {float(pt.x), float(pt.y)};
  }

  void position(int left, int top) override {
    POINT origin{.x = left, .y = top};
    if (popupOwner != nullptr && ClientToScreen(popupOwner, &origin) == FALSE) {
      return;
    }

    SetWindowPos(hwnd, nullptr, origin.x, origin.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
  }

  DisplayMetrics metrics() override {
    RECT r{};
    GetClientRect(hwnd, &r);
    return DisplayMetrics::computeFromPlatform(r.right, r.bottom, r.right, r.bottom, 1, float(GetDpiForWindow(hwnd)) / 96, PlatformKind::Windows, HiDpiMode::Auto);
  }
};
} // namespace

std::unique_ptr<Surface> createSurface(const RendererConfig&, const RenderWindowDesc& d, Surface* p) {
  return std::make_unique<Win32>(d, p);
}
} // namespace glacier::render

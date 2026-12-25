#include "../Shortcut.hpp"
#include "../Surface.hpp"
#include "glacier/core/Image.hpp"
#include "Win32Cursor.hpp"
#include <minwindef.h>
#include <windows.h>
#include <windowsx.h>
#include <winuser.h>

namespace glacier::render {
namespace {
std::wstring wide(const char* text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  std::wstring result(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text, -1, result.data(), n);
  return result;
}

struct Win32 final : Surface {
  HWND hwnd{};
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
    case WM_MOUSEMOVE:
      if (msg == WM_LBUTTONDOWN) {
        SetCapture(h);
      }

      if (msg == WM_LBUTTONUP) {
        ReleaseCapture();
      }

      e.type = msg == WM_MOUSEMOVE ? MouseMove : msg == WM_LBUTTONDOWN ? MouseDown : MouseUp;
      e.button = 1;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = (wp & MK_SHIFT) != 0;
      e.control = (wp & MK_CONTROL) != 0;
      e.leftButtonHeld = bool(wp & MK_LBUTTON);
      break;
    case WM_KEYDOWN:
      e.alt = GetKeyState(VK_MENU) < 0;
      e.shift = GetKeyState(VK_SHIFT) < 0;
      e.control = GetKeyState(VK_CONTROL) < 0;
      if (!(lp & (1L << 30)) && !(GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) && decodeCharacterShortcut(e, static_cast<unsigned>(wp))) {
        break;
      }

      switch (wp) {
      case 'N':
      case 'S':
        if (!e.control || (wp == 'N' && e.shift) || GetKeyState(VK_MENU) < 0 || (lp & (1L << 30))) {
          return DefWindowProcW(h, msg, wp, lp);
        }

        e.type = wp == 'N' ? KeyNew : KeySave;
        break;
      case VK_F3:
        if (e.control || GetKeyState(VK_MENU) < 0) {
          return DefWindowProcW(h, msg, wp, lp);
        }

        e.type = KeyFindNext;
        break;
      case 'A':
      case 'F':
      case 'O':
        if (!e.control || e.shift || GetKeyState(VK_MENU) < 0 || (lp & (1L << 30))) {
          return DefWindowProcW(h, msg, wp, lp);
        }

        e.type = wp == 'A' ? KeySelectAll : wp == 'F' ? KeyFind : KeyOpen;
        break;
      case 'C':
      case 'X':
      case 'V':
        if (!e.control || e.shift || (GetKeyState(VK_MENU) < 0)) {
          return DefWindowProcW(h, msg, wp, lp);
        }

        e.type = wp == 'C' ? KeyCopy : wp == 'X' ? KeyCut : KeyPaste;
        break;
      case 'Z':
      case 'Y':
        if (!e.control || GetKeyState(VK_MENU) < 0 || (wp == 'Y' && e.shift)) {
          return DefWindowProcW(h, msg, wp, lp);
        }

        e.type = wp == 'Y' || e.shift ? KeyRedo : KeyUndo;
        break;
      case VK_APPS:
      case VK_F10:
        e.type = KeyMenu;
        break;
      case VK_HOME:
        e.type = KeyHome;
        break;
      case VK_END:
        e.type = KeyEnd;
        break;
      case VK_UP:
        e.type = KeyUp;
        break;
      case VK_DOWN:
        e.type = KeyDown;
        break;
      case VK_LEFT:
        e.type = KeyLeft;
        break;
      case VK_RIGHT:
        e.type = KeyRight;
        break;
      case VK_TAB:
        e.type = KeyTab;
        break;
      case VK_SPACE:
        e.type = KeySpace;
        break;
      case VK_RETURN:
        e.type = KeyEnter;
        break;
      case VK_DELETE:
        e.type = KeyDelete;
        break;
      case VK_BACK:
        e.type = KeyBackspace;
        break;
      case VK_ESCAPE:
        e.type = KeyEscape;
        break;
      default:
        return DefWindowProcW(h, msg, wp, lp);
      }

      break;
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
    hwnd = CreateWindowExW(parent ? WS_EX_TOOLWINDOW : 0, wc.lpszClassName, wide(d.title.c_str()).c_str(), style, d.hasPosition ? d.x : CW_USEDEFAULT, d.hasPosition ? d.y : CW_USEDEFAULT, d.width,
                           d.height, parent ? HWND(parent->handle()) : nullptr, nullptr, wc.hInstance, nullptr);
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

  void position(int x, int y) override {
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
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

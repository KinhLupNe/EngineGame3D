#include "engine/platform/WindowDisplay.h"
#include "engine/platform/MouseCapture.h"
#include <algorithm>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

static_assert(sizeof(Pixel) == 4, "Pixel phải khớp ảnh 32 bit của Windows");

struct WindowDisplay::Impl {
  HWND window = nullptr;
  bool open = true;
  bool lostFocus = false;
  bool autoCapture = true; // chỉ tự giữ chuột một lần lúc mới vào game
  Input *input = nullptr; // chỉ có trong lúc poll()
  MouseCapture mouse;

  void captureMouse() {
    RECT client;
    GetClientRect(window, &client);
    POINT center{client.right / 2, client.bottom / 2};
    ClientToScreen(window, &center);
    mouse.start(center.x, center.y);
    SetCursor(nullptr);
    autoCapture = false;
  }

  // cú bấm để giữ lại chuột không tính cho game, từ cú sau mới tính
  void onMouseButton(Key key, bool isDown) {
    if (mouse.isActive() || !isDown) {
      input->setKey(key, isDown);
    } else if (GetFocus() == window) {
      captureMouse();
    }
  }

  // ảnh cỡ bằng cửa sổ, nằm trong bộ nhớ
  HDC picture = nullptr;
  HBITMAP bitmap = nullptr;
  HGDIOBJ firstBitmap = nullptr;
  int pictureWidth = 0, pictureHeight = 0;
  HFONT font = nullptr;
  int fontHeight = 0;

  HDC startPicture(HDC screen, int width, int height) {
    if (!picture)
      picture = CreateCompatibleDC(screen);
    if (width != pictureWidth || height != pictureHeight) {
      HBITMAP fresh = CreateCompatibleBitmap(screen, width, height);
      const HGDIOBJ old = SelectObject(picture, fresh);
      if (bitmap)
        DeleteObject(bitmap);
      else
        firstBitmap = old;
      bitmap = fresh;
      pictureWidth = width;
      pictureHeight = height;
    }
    return picture;
  }

  // chữ nhỏ viết bằng phông của Windows theo cỡ cửa sổ, nên độ phân giải thấp mấy vẫn nét
  void writeCaptions(const FrameBuffer &frame, int left, int top, int scale, int windowHeight) {
    if (frame.getCaptions().empty())
      return;
    if (const int height = std::max(14, windowHeight / 36); height != fontHeight) {
      if (font)
        DeleteObject(font);
      font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Tahoma");
      fontHeight = height;
    }
    const HGDIOBJ oldFont = SelectObject(picture, font);
    SetBkMode(picture, TRANSPARENT);
    for (const Caption &caption : frame.getCaptions()) {
      std::wstring text;
      for (const char32_t letter : caption.text)
        text += static_cast<wchar_t>(letter); // chữ Việt nào cũng vừa một wchar_t
      const int length = static_cast<int>(text.size());
      SIZE size{};
      GetTextExtentPoint32W(picture, text.c_str(), length, &size);
      const int x = left + caption.x * scale - static_cast<int>(size.cx * caption.anchor);
      const int y = top + caption.y * scale - size.cy / 2;
      SetTextColor(picture, RGB(0, 0, 0)); // viền tối cho dễ đọc trên nền nào cũng được
      for (const POINT &off : {POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1}, POINT{2, 2}})
        TextOutW(picture, x + off.x, y + off.y, text.c_str(), length);
      SetTextColor(picture, RGB(caption.color.r, caption.color.g, caption.color.b));
      TextOutW(picture, x, y, text.c_str(), length);
    }
    SelectObject(picture, oldFont);
  }

  ~Impl() {
    if (picture) {
      if (firstBitmap)
        SelectObject(picture, firstBitmap);
      DeleteDC(picture);
    }
    if (bitmap)
      DeleteObject(bitmap);
    if (font)
      DeleteObject(font);
  }

  static LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_CLOSE:
      if (self)
        self->open = false; // vòng lặp game tự thoát rồi mới hủy cửa sổ
      return 0;
    case WM_KILLFOCUS:
      if (self)
        self->lostFocus = true;
      return 0;
    case WM_SETCURSOR:
      if (self && self->mouse.isActive() && LOWORD(lParam) == HTCLIENT) {
        SetCursor(nullptr); // đang nhìn quanh thì giấu con trỏ
        return TRUE;
      }
      return DefWindowProcW(window, message, wParam, lParam);
    case WM_SYSCOMMAND:
      if ((wParam & 0xFFF0) == SC_KEYMENU)
        return 0; // bấm Alt, F10 không được làm game đứng hình
      return DefWindowProcW(window, message, wParam, lParam);
    case WM_ERASEBKGND:
      return 1; // khung hình phủ kín cửa sổ, xóa nền chỉ gây nháy
    default:
      break;
    }
    if (self && self->input) {
      switch (message) {
      case WM_KEYDOWN:
      case WM_KEYUP:
        self->input->setKey(static_cast<uint8_t>(wParam), message == WM_KEYDOWN);
        return 0;
      case WM_SYSKEYDOWN: // phím bấm trong lúc giữ Alt, và F10
      case WM_SYSKEYUP:
        self->input->setKey(static_cast<uint8_t>(wParam), message == WM_SYSKEYDOWN);
        if (wParam == VK_F4)
          break; // Alt+F4 vẫn đóng cửa sổ
        return 0;
      case WM_LBUTTONDOWN:
      case WM_LBUTTONUP:
        self->onMouseButton(Key::MouseLeft, message == WM_LBUTTONDOWN);
        return 0;
      case WM_RBUTTONDOWN:
      case WM_RBUTTONUP:
        self->onMouseButton(Key::MouseRight, message == WM_RBUTTONDOWN);
        return 0;
      case WM_MOUSEWHEEL:
        self->input->turnWheel(GET_WHEEL_DELTA_WPARAM(wParam));
        return 0;
      default:
        break;
      }
    }
    return DefWindowProcW(window, message, wParam, lParam);
  }
};

// Cửa sổ giữ một cỡ cho mọi độ phân giải: nằm lọt màn hình, vừa đủ chứa khung hình to nhất trong các mức
// khi phóng to số nguyên lần. Đặt giữa màn hình.
static RECT windowPlace(int width, int height) {
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0); // không tính thanh tác vụ
  RECT frame{};
  AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForSystem());
  const int frameWidth = frame.right - frame.left, frameHeight = frame.bottom - frame.top;
  const int roomWidth = (work.right - work.left - frameWidth) * SCREEN_SHARE / 8, roomHeight = (work.bottom - work.top - frameHeight) * SCREEN_SHARE / 8;
  int bestWidth = 0, bestHeight = 0;
  const auto include = [&](int w, int h) {
    const int scale = std::max(1, std::min(roomWidth / w, roomHeight / h));
    bestWidth = std::max(bestWidth, w * scale);
    bestHeight = std::max(bestHeight, h * scale);
  };
  include(width, height); // --size có thể không nằm trong các mức
  for (const Resolution &one : RESOLUTIONS)
    include(one.width, one.height);
  bestWidth = std::min(bestWidth, roomWidth) + frameWidth;
  bestHeight = std::min(bestHeight, roomHeight) + frameHeight;
  const int left = (work.left + work.right - bestWidth) / 2, top = (work.top + work.bottom - bestHeight) / 2;
  return {left, top, left + bestWidth, top + bestHeight};
}

WindowDisplay::WindowDisplay(const std::wstring &title, int width, int height)
  : impl(std::make_unique<Impl>()) {
  // không để Windows tự kéo giãn cửa sổ, điểm ảnh sẽ bị nhòe
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = Impl::handle;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) /* mũi tên */;
  windowClass.lpszClassName = L"EngineGame3D";
  RegisterClassW(&windowClass);

  const RECT area = windowPlace(width, height);
  impl->window = CreateWindowExW(0, windowClass.lpszClassName, title.c_str(),
                                 WS_OVERLAPPEDWINDOW, area.left, area.top,
                                 area.right - area.left, area.bottom - area.top,
                                 nullptr, nullptr, windowClass.hInstance, nullptr);
  if (!impl->window)
    throw std::runtime_error("Could not create window");
  SetWindowLongPtrW(impl->window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl.get()));
  ShowWindow(impl->window, SW_SHOW);
}

WindowDisplay::~WindowDisplay() { DestroyWindow(impl->window); }

void WindowDisplay::show(const FrameBuffer &frame) {
  RECT client;
  GetClientRect(impl->window, &client);
  if (client.right == 0 || client.bottom == 0)
    return; // đang thu nhỏ xuống thanh tác vụ

  // phóng to số nguyên lần để điểm ảnh nào cũng vuông và bằng nhau, thừa thì viền đen
  const int width = frame.getWidth(), height = frame.getHeight();
  const int scale = std::max(1, std::min<int>(client.right / width, client.bottom / height));
  const int w = width * scale, h = height * scale;
  const int left = (client.right - w) / 2, top = (client.bottom - h) / 2;

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = height; // số dương: dòng đầu tiên nằm dưới cùng, giống FrameBuffer
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;

  // vẽ xong hết ở chỗ khuất rồi mới đưa ra, không thì chữ viết sau hình sẽ nháy
  HDC screen = GetDC(impl->window), dc = impl->startPicture(screen, client.right, client.bottom);
  SetStretchBltMode(dc, COLORONCOLOR);
  StretchDIBits(dc, left, top, w, h, 0, 0, width, height, frame.getPixels().data(),
                &info, DIB_RGB_COLORS, SRCCOPY);
  PatBlt(dc, 0, 0, client.right, top, BLACKNESS);
  PatBlt(dc, 0, top + h, client.right, client.bottom - top - h, BLACKNESS);
  PatBlt(dc, 0, top, left, h, BLACKNESS);
  PatBlt(dc, left + w, top, client.right - left - w, h, BLACKNESS);
  impl->writeCaptions(frame, left, top, scale, client.bottom);
  BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
  ReleaseDC(impl->window, screen);
  shownFrames++;
}

void WindowDisplay::poll(Input &input) {
  impl->input = &input;
  MSG message;
  while (PeekMessageW(&message, impl->window, 0, 0, PM_REMOVE))
    DispatchMessageW(&message);
  impl->input = nullptr;

  if (impl->lostFocus) {
    impl->lostFocus = false;
    impl->mouse.stop();
    input.releaseAll();
  }
  if (impl->autoCapture && GetForegroundWindow() == impl->window)
    impl->captureMouse();
  impl->mouse.poll(input);
}

bool WindowDisplay::hasMouse() const { return impl->mouse.isActive(); }

void WindowDisplay::releaseMouse() { impl->mouse.stop(); }

void WindowDisplay::waitForClick() { impl->autoCapture = false; }

bool WindowDisplay::isOpen() const { return impl->open; }

void WindowDisplay::setTitle(const std::wstring &title) {
  SetWindowTextW(impl->window, title.c_str());
}

void showError(const std::wstring &title, const std::string &message) {
  const int length = MultiByteToWideChar(CP_UTF8, 0, message.c_str(), -1, nullptr, 0);
  std::wstring text(length, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, message.c_str(), -1, text.data(), length);
  MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_OK | MB_ICONERROR);
}

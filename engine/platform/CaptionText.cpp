#include "engine/platform/CaptionText.h"
#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

CaptionText::~CaptionText() {
  if (font)
    DeleteObject(static_cast<HFONT>(font));
}

void CaptionText::write(void *target, const FrameBuffer &frame, int left, int top, float scaleX, float scaleY, int height, bool soft) {
  if (frame.getCaptions().empty())
    return;
  if (!font || height != this->height || soft != this->soft) {
    if (font)
      DeleteObject(static_cast<HFONT>(font));
    font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       soft ? CLEARTYPE_QUALITY : NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Tahoma");
    this->height = height;
    this->soft = soft;
  }
  HDC dc = static_cast<HDC>(target);
  const HGDIOBJ oldFont = SelectObject(dc, static_cast<HFONT>(font));
  SetBkMode(dc, TRANSPARENT);
  for (const Caption &caption : frame.getCaptions()) {
    std::wstring text;
    for (const char32_t letter : caption.text)
      text += static_cast<wchar_t>(letter); // chữ Việt nào cũng vừa một wchar_t
    const int length = static_cast<int>(text.size());
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), length, &size);
    const int x = left + static_cast<int>(caption.x * scaleX - size.cx * caption.anchor);
    const int y = top + static_cast<int>(caption.y * scaleY) - size.cy / 2;
    SetTextColor(dc, RGB(4, 4, 4)); // viền tối cho dễ đọc trên nền nào cũng được
    for (const POINT &off : {POINT{-1, -1}, POINT{1, -1}, POINT{-1, 1}, POINT{1, 1}, POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1}, POINT{2, 2}})
      TextOutW(dc, x + off.x, y + off.y, text.c_str(), length);
    SetTextColor(dc, RGB(caption.color.r, caption.color.g, caption.color.b));
    TextOutW(dc, x, y, text.c_str(), length);
  }
  SelectObject(dc, oldFont);
}

// ---------------------------- CaptionCover ----------------------------

static const COLORREF HOLE = RGB(1, 0, 1); // màu này thì nhìn xuyên qua

CaptionCover::~CaptionCover() {
  if (picture) {
    if (firstBitmap)
      SelectObject(static_cast<HDC>(picture), static_cast<HBITMAP>(firstBitmap));
    DeleteDC(static_cast<HDC>(picture));
  }
  if (bitmap)
    DeleteObject(static_cast<HBITMAP>(bitmap));
  if (window)
    DestroyWindow(static_cast<HWND>(window));
}

void CaptionCover::hide() {
  if (window && IsWindowVisible(static_cast<HWND>(window)))
    ShowWindow(static_cast<HWND>(window), SW_HIDE);
}

void CaptionCover::show(void *target, const FrameBuffer &frame, const Place &place) {
  HWND host = static_cast<HWND>(target);
  if (!host || !IsWindowVisible(host) || IsIconic(host) || place.width <= 0 || place.height <= 0) {
    hide();
    return;
  }
  if (!window) {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"EngineGame3DCaptions";
    RegisterClassW(&windowClass);
    window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, windowClass.lpszClassName, L"",
                             WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, windowClass.hInstance, nullptr);
    if (!window)
      return; // không phủ được thì chỉ thiếu chữ, game vẫn chạy
  }
  HWND cover = static_cast<HWND>(window);
  for (MSG message; PeekMessageW(&message, cover, 0, 0, PM_REMOVE);)
    DispatchMessageW(&message);

  POINT corner{place.left, place.top};
  ClientToScreen(host, &corner);
  const bool resized = place.width != width || place.height != height;
  if (resized || frame.getCaptions() != shown) {
    HDC screen = GetDC(nullptr);
    if (!picture)
      picture = CreateCompatibleDC(screen);
    HDC dc = static_cast<HDC>(picture);
    if (resized) {
      HBITMAP fresh = CreateCompatibleBitmap(screen, place.width, place.height);
      const HGDIOBJ old = SelectObject(dc, fresh);
      if (bitmap)
        DeleteObject(static_cast<HBITMAP>(bitmap));
      else
        firstBitmap = old;
      bitmap = fresh;
      width = place.width;
      height = place.height;
    }
    const RECT all{0, 0, width, height};
    HBRUSH empty = CreateSolidBrush(HOLE);
    FillRect(dc, &all, empty);
    DeleteObject(empty);
    writer.write(dc, frame, 0, 0, static_cast<float>(width) / frame.getWidth(), static_cast<float>(height) / frame.getHeight(),
                 (std::max)(14, height / 36), false);
    POINT from{0, 0};
    SIZE size{width, height};
    UpdateLayeredWindow(cover, screen, &corner, &size, dc, &from, HOLE, nullptr, ULW_COLORKEY);
    ReleaseDC(nullptr, screen);
    shown = frame.getCaptions();
  }
  // Nằm ngay trên host chứ không nằm trên mọi cửa sổ, để chương trình khác vẫn che được cả hai
  HWND above = GetWindow(host, GW_HWNDPREV);
  RECT now{};
  GetWindowRect(cover, &now);
  if (above == cover && now.left == corner.x && now.top == corner.y && IsWindowVisible(cover))
    return;
  if (above == cover)
    above = nullptr;
  const bool top = !above || (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST);
  SetWindowPos(cover, top ? HWND_TOP : above, corner.x, corner.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

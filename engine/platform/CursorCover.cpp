#include "engine/platform/CursorCover.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static const int COVER_SIZE = 600; // đủ rộng để vẩy chuột mạnh cũng không lọt ra ngoài

static LRESULT CALLBACK handleCover(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
  case WM_SETCURSOR:
    SetCursor(nullptr);
    return TRUE;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE; // bàn phím vẫn thuộc về terminal
  default:
    return DefWindowProcW(window, message, wParam, lParam);
  }
}

void CursorCover::show() {
  POINT point;
  if (window || !GetCursorPos(&point))
    return;
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = handleCover;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.lpszClassName = L"EngineGame3DCursorCover";
  RegisterClassW(&windowClass);

  HWND cover = CreateWindowExW(
      WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
      windowClass.lpszClassName, L"", WS_POPUP, point.x - COVER_SIZE / 2, point.y - COVER_SIZE / 2, COVER_SIZE,
      COVER_SIZE, nullptr, nullptr, windowClass.hInstance, nullptr);
  if (!cover)
    return; // không che được thì chỉ là con trỏ vẫn hiện, game chạy bình thường
  // độ đục 1/255: mắt không thấy, còn 0 thì chuột sẽ xuyên qua
  SetLayeredWindowAttributes(cover, 0, 1, LWA_ALPHA);
  ShowWindow(cover, SW_SHOWNOACTIVATE);
  SetCursorPos(point.x, point.y); // để Windows hỏi lại con trỏ ngay
  window = cover;
}

void CursorCover::hide() {
  if (window)
    DestroyWindow(static_cast<HWND>(window));
  window = nullptr;
}

void CursorCover::poll(Input &input) {
  MSG message;
  while (window && PeekMessageW(&message, static_cast<HWND>(window), 0, 0, PM_REMOVE)) {
    switch (message.message) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
      input.setKey(Key::MouseLeft, message.message == WM_LBUTTONDOWN);
      break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
      input.setKey(Key::MouseRight, message.message == WM_RBUTTONDOWN);
      break;
    case WM_MOUSEWHEEL:
      input.turnWheel(GET_WHEEL_DELTA_WPARAM(message.wParam) / WHEEL_DELTA);
      break;
    default:
      DispatchMessageW(&message);
    }
  }
}

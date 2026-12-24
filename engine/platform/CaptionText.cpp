#include "engine/platform/CaptionText.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

CaptionText::~CaptionText() {
  if (font)
    DeleteObject(static_cast<HFONT>(font));
}

void CaptionText::write(void *target, const FrameBuffer &frame, int left, int top, float scaleX, float scaleY, int height) {
  if (frame.getCaptions().empty())
    return;
  if (!font || height != this->height) {
    if (font)
      DeleteObject(static_cast<HFONT>(font));
    font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Tahoma");
    this->height = height;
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
    SetTextColor(dc, RGB(0, 0, 0)); // viền tối cho dễ đọc trên nền nào cũng được
    for (const POINT &off : {POINT{-1, -1}, POINT{1, -1}, POINT{-1, 1}, POINT{1, 1}, POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1}, POINT{2, 2}})
      TextOutW(dc, x + off.x, y + off.y, text.c_str(), length);
    SetTextColor(dc, RGB(caption.color.r, caption.color.g, caption.color.b));
    TextOutW(dc, x, y, text.c_str(), length);
  }
  SelectObject(dc, oldFont);
}

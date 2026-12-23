/**
 * @file CursorCover.h
 * @brief Giấu con trỏ chuột khi nó nằm trên cửa sổ của chương trình khác, như terminal
 * @detail Windows chỉ cho đổi con trỏ trên cửa sổ của chính mình, nên ta đặt một ô trong
 * suốt không có con trỏ ngay dưới chuột. Ô này cũng nhận luôn nút bấm và con lăn.
 */
#ifndef CURSOR_COVER_H
#define CURSOR_COVER_H
#include "engine/platform/Input.h"

class CursorCover {
private:
  void *window = nullptr;

public:
  CursorCover() = default;

  ~CursorCover() { hide(); }

  CursorCover(const CursorCover &) = delete;
  CursorCover &operator=(const CursorCover &) = delete;

  // đặt ô che quanh vị trí chuột hiện tại
  void show();

  void hide();

  bool isShown() const { return window != nullptr; }

  // ghi nút bấm và con lăn vào input
  void poll(Input &input);
};
#endif

/**
 * @file MouseCapture.h
 * @brief Giữ chuột đứng một chỗ và đo xem người chơi đẩy nó bao xa
 * @detail nhờ vậy xoay nhìn mãi mà chuột không chạm mép màn hình
 */
#ifndef MOUSE_CAPTURE_H
#define MOUSE_CAPTURE_H
#include "engine/platform/Input.h"

class MouseCapture {
private:
  bool active = false;
  long anchorX = 0, anchorY = 0; // chỗ giữ chuột
  long lastX = 0, lastY = 0;     // vị trí thật sau khi kéo về, có thể lệch do tỉ lệ màn hình

  void moveToAnchor();

public:
  ~MouseCapture() { stop(); }

  // giữ chuột tại điểm (x, y) trên màn hình
  void start(long x, long y);

  // giữ chuột ngay chỗ nó đang đứng
  void startHere();

  void stop() { active = false; }

  bool isActive() const { return active; }

  // ghi quãng đường vừa đi vào input rồi kéo chuột về chỗ cũ
  void poll(Input &input);
};
#endif

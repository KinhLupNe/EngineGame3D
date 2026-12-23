/**
 * @file Display.h
 * @brief Nơi hiện khung hình và nhận phím, chuột. Game vẽ một lần, muốn hiện ra bao nhiêu nơi cũng được.
 */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "engine/platform/Input.h"
#include "engine/render/FrameBuffer.h"

class Display {
public:
  virtual ~Display() = default;

  virtual void show(const FrameBuffer &frame) = 0;

  // ghi mọi phím và chuyển động chuột từ lần gọi trước vào input
  virtual void poll(Input &input) = 0;

  // đang giữ chuột để nhìn quanh: bấm chuột vào màn hình thì bắt đầu giữ
  virtual bool hasMouse() const = 0;

  virtual void releaseMouse() = 0;

  // false khi người chơi đã đóng nó
  virtual bool isOpen() const { return true; }
};
#endif

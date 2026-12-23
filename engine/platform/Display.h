/**
 * @file Display.h
 * @brief Nơi hiện khung hình và nhận phím, chuột. Game vẽ một lần, muốn hiện ra bao nhiêu nơi cũng được.
 */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "engine/platform/Input.h"
#include "engine/render/FrameBuffer.h"
#include <atomic>
#include <string>

class Display {
protected:
  std::atomic<int> shownFrames = 0;

public:
  virtual ~Display() = default;

  virtual void show(const FrameBuffer &frame) = 0;

  // ghi mọi phím và chuyển động chuột từ lần gọi trước vào input
  virtual void poll(Input &input) = 0;

  // số khung đã thật sự hiện ra từ lần hỏi trước
  int takeShownFrames() { return shownFrames.exchange(0); }

  virtual void setTitle(const std::wstring &title) = 0;

  // Đang giữ chuột để nhìn quanh. Vào game là tự giữ, thả ra rồi thì bấm chuột để giữ lại.
  virtual bool hasMouse() const = 0;

  virtual void releaseMouse() = 0;

  // đừng tự giữ chuột nữa, chờ người chơi bấm vào
  virtual void waitForClick() = 0;

  // false khi người chơi đã đóng nó
  virtual bool isOpen() const { return true; }
};
#endif

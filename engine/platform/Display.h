/**
 * @file Display.h
 * @brief Nơi hiện khung hình. Game vẽ một lần, muốn hiện ra bao nhiêu nơi cũng được.
 */
#ifndef DISPLAY_H
#define DISPLAY_H
#include "engine/render/FrameBuffer.h"

class Display {
public:
  virtual ~Display() = default;

  virtual void show(const FrameBuffer &frame) = 0;

  // lấy một phím người chơi vừa bấm, trả về false nếu không còn phím nào
  virtual bool readKey(char &key) = 0;

  // false khi người chơi đã đóng nó
  virtual bool isOpen() const { return true; }
};
#endif

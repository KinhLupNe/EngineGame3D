/**
 * @file LogWindow.h
 * @brief Cửa sổ Log (F3): tốc độ, thông số của game, tình trạng máy và nhật ký lỗi
 * @detail Đứng riêng, chạy song song với game và cửa sổ biên tập.
 */
#ifndef LOG_WINDOW_H
#define LOG_WINDOW_H
#include "engine/app/Game.h"
#include "engine/editor/GameHold.h"

class LogWindow {
private:
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  LogWindow(Engine &engine, GameHold &hold, const std::wstring &title);

  ~LogWindow();

  // false khi người dùng đã đóng
  bool isOpen() const;

  void poll();

  void draw();
};
#endif

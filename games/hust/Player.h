/**
 * @file player.h
 * @brief người chơi: đi và nhìn quanh theo phím, chuột
 */
#ifndef PLAYER_H
#define PLAYER_H
#include "engine/platform/Input.h"
#include "engine/scene/Camera.h"

class Player {
private:
  Camera *cam = nullptr; // mắt của người chơi

public:
  void init(Camera *cam);

  // chạy một bước logic
  void update(const Input &input);
};
#endif

/**
 * @file player.h
 * @brief người chơi: đi, nhảy, bay và nhìn quanh theo phím, chuột
 */
#ifndef PLAYER_H
#define PLAYER_H
#include "engine/physics/Body.h"
#include "engine/platform/Input.h"
#include "engine/scene/Camera.h"

class Player {
private:
  Camera *cam = nullptr; // mắt của người chơi
  Body body;
  Vec3 spawn;
  bool flying = false;

public:
  // spawn: chỗ đứng lúc đầu, rơi khỏi thế giới thì cũng quay về đây
  void init(Camera *cam, const Vec3 &spawn);

  // chạy một bước logic
  void update(const Input &input, const World &world, const std::vector<Box> &obstacles);

  const Body &getBody() const { return body; }
};
#endif

/**
 * @file GameRender.h
 * @brief cung cấp các api hữu ích từ engine cho game dev
 * */
#ifndef GAMERENDER_H
#define GAMERENDER_H

#include "engine/render/Render.h"
#include "engine/voxel/World.h"
#include <vector>

class GameRender {
private:
  Render renderer;

public:
  GameRender() = default;

  GameRender(const int &width, const int &height);

  ~GameRender() = default;

  // TODO: cung cấp api hữu ích từ engine cho game dev
  // load model vao thế giới
  void loadModelToGame(Model &model);

  //--------getter , setter------------
  Render &getRenderer() { return renderer; }

  void setRenderer(const Render &renderer) { this->renderer = renderer; }
};
#endif

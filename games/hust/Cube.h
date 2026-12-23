#ifndef CUBE_H
#define CUBE_H
#include "engine/scene/Model.h"
class Cube : public Model {
public:
  Cube(const Vec3 &pos, const Vec3 &scale, const Vec3 &rotation,
       std::shared_ptr<Mesh> mesh)
      : Model(pos, std::move(mesh)) {
    this->scale = scale;
    this->rotation = rotation;
  }
};
#endif

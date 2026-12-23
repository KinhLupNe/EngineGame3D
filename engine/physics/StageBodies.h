/**
 * @file StageBodies.h
 * @brief Cho các vật của màn chơi tham gia vật lý, theo lựa chọn trong cửa sổ biên tập
 */
#ifndef STAGE_BODIES_H
#define STAGE_BODIES_H
#include "engine/physics/Physics.h"
#include "engine/stage/Stage.h"
#include <map>

// Dựng thân vật lý cho mọi vật có body khác NONE. Trả về số của vật trong màn -> thân của nó.
std::map<int, BodyId> addStage(PhysicsWorld &world, const Stage &stage);

// Giữ thân vật lý khớp với màn chơi. Gọi update mỗi bước, trước world.step.
class StageBodies {
private:
  std::map<int, BodyId> bodies;
  int version = -1;

public:
  // màn có thay đổi thì dựng lại, không thì thôi
  void update(PhysicsWorld &world, const Stage &stage);

  // thân của vật này, NO_BODY nếu nó không tham gia vật lý
  BodyId get(const StageObject &object) const;
};
#endif

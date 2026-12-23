/**
 * @file StageBodies.h
 * @brief Cho các vật của màn chơi tham gia vật lý, theo lựa chọn trong cửa sổ biên tập
 */
#ifndef STAGE_BODIES_H
#define STAGE_BODIES_H
#include "engine/physics/Physics.h"
#include "engine/stage/Stage.h"
#include <map>

// Dựng thân vật lý cho mọi vật có body khác NONE và mọi vùng cảm ứng, chỉnh luôn nhóm nào không đụng
// nhóm nào. Trả về số của vật trong màn -> thân của nó.
std::map<int, BodyId> addStage(PhysicsWorld &world, const Stage &stage);

// Giữ thân vật lý khớp với màn chơi. Gọi update mỗi bước, trước world.step.
class StageBodies {
private:
  std::map<int, BodyId> bodies;
  std::vector<std::pair<std::string, std::string>> apart; // cặp nhóm đang bị cấm đụng nhau
  int version = -1;

public:
  // màn có thay đổi thì dựng lại, không thì thôi
  void update(PhysicsWorld &world, const Stage &stage);

  // thân của vật này, NO_BODY nếu nó không tham gia vật lý
  BodyId get(const StageObject &object) const;

  // ngược lại: thân này là của vật nào trong màn, nullptr nếu không phải. Để hỏi vùng nào vừa báo:
  //   const StageObject *zone = bodies.find(engine.stage, event.zone);
  StageObject *find(const Stage &stage, BodyId body) const;
};
#endif

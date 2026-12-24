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

// Giữ thân vật lý khớp với màn chơi. Gọi update mỗi bước, trước world.step. Giữa lúc chơi mà thêm,
// bớt vật thì chỉ đụng tới đúng vật đó, những vật khác vẫn lăn tiếp.
//   bodies.update(*physics, engine.stage);
//   physics->step(engine.step);
//   bodies.tellZones(*physics, engine.stage);
// Vật gắn vào một vật đang rơi hay đang được lái thì dính liền thành một khối với nó. Vùng cảm ứng
// thì đi theo, ví dụ vùng phát hiện của lính canh.
class StageBodies {
public:
  // thân được dựng từ những gì, khác đi thì phải dựng lại
  struct Source {
    uint64_t made = 0;
    StageKind kind = StageKind::BOX;
    StageBody body = StageBody::NONE;
    float mass = 0, friction = 0, bounce = 0;
    std::string group;
    std::vector<float> numbers; // cỡ của nó, và chỗ đứng của những vật dính liền
    int carrier = 0;            // đang dính liền vào vật số mấy
    const void *figure = nullptr;
    int figureVersion = 0;

    bool operator==(const Source &other) const;
  };

private:
  struct Built {
    BodyId body = NO_BODY;
    Source source;
    bool follows = false; // không tự đi theo thân được, mỗi bước phải xem nó đang ở đâu
    Vec3 position;        // chỗ đã đặt lần trước
    Quat turn;
  };

  std::map<int, Built> built;
  std::vector<std::pair<std::string, std::string>> apart; // cặp nhóm đang bị cấm đụng nhau
  int version = -1, run = -1;
  std::vector<std::pair<BodyId, std::string>> names;

  void rebuild(PhysicsWorld &world, const Stage &stage);

public:
  void update(PhysicsWorld &world, const Stage &stage);

  // Báo cho hành vi biết ai vừa ra vào vùng của nó, xem Behavior::visited. Gọi sau world.step.
  void tellZones(const PhysicsWorld &world, Stage &stage) const;

  // Đặt tên cho thân không thuộc màn, để hành vi nhận ra:
  //   bodies.setName(player->getBody(), "người chơi");
  void setName(BodyId body, const std::string &name);

  // Thân của vật này, NO_BODY nếu nó không tham gia vật lý. Vật dính liền thì là thân của cả khối.
  BodyId get(const StageObject &object) const;

  // ngược lại: thân này là của vật nào trong màn, nullptr nếu không phải. Để hỏi vùng nào vừa báo:
  //   const StageObject *zone = bodies.find(engine.stage, event.zone);
  StageObject *find(const Stage &stage, BodyId body) const;
};
#endif

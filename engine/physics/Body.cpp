#include "engine/physics/Body.h"
#include <algorithm>

// Luôn chừa một khe nhỏ, để sai số làm tròn không biến "đứng sát" thành "lấn vào trong"
static const float SKIN = 0.001f;

static float &axisOf(Vec3 &v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// Hộp đi dọc một trục được bao xa trước khi đụng một trong các vật cản
static float allowedMove(Box box, int axis, float move, const std::vector<Box> &solids) {
  for (Box solid : solids) {
    // hai trục kia có lệch nhau thì đi ngang qua, không đụng
    bool facing = true;
    for (int other = 0; other < 3; other++)
      if (other != axis)
        facing = facing && axisOf(box.min, other) < axisOf(solid.max, other) &&
                 axisOf(box.max, other) > axisOf(solid.min, other);
    if (!facing)
      continue;
    // Vật cản nằm phía trước mới chặn. Lỡ kẹt bên trong rồi thì cho đi ra.
    const float ahead = axisOf(solid.min, axis) - axisOf(box.max, axis);
    const float behind = axisOf(solid.max, axis) - axisOf(box.min, axis);
    if (move > 0 && ahead >= 0)
      move = (std::min)(move, (std::max)(0.0f, ahead - SKIN));
    else if (move < 0 && behind <= 0)
      move = (std::max)(move, (std::min)(0.0f, behind + SKIN));
  }
  return move;
}

void moveBody(Body &body, const ObstacleFinder &findObstacles, float seconds) {
  Vec3 move = body.velocity * seconds;

  // vùng quét từ chỗ cũ tới chỗ mới, vật nào trong đó mới cần xét
  Box swept = body.box();
  for (int axis = 0; axis < 3; axis++) {
    axisOf(swept.min, axis) += (std::min)(0.0f, axisOf(move, axis)) - SKIN;
    axisOf(swept.max, axis) += (std::max)(0.0f, axisOf(move, axis)) + SKIN;
  }
  std::vector<Box> solids;
  findObstacles(swept, solids);

  // rơi trước rồi mới đi ngang, để đứng trên mép vật cản không bị vấp
  body.onGround = false;
  for (int axis : {1, 0, 2}) {
    const float wanted = axisOf(move, axis);
    const float allowed = allowedMove(body.box(), axis, wanted, solids);
    axisOf(body.position, axis) += allowed;
    if (allowed != wanted) {
      body.onGround = body.onGround || (axis == 1 && wanted < 0);
      axisOf(body.velocity, axis) = 0;
    }
  }
}

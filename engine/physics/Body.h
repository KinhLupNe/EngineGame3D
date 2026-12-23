/**
 * @file Body.h
 * @brief Vật chuyển động trong thế giới khối: rơi, va chạm, trượt dọc tường
 */
#ifndef BODY_H
#define BODY_H
#include "engine/math/Math.h"
#include "engine/voxel/World.h"
#include <vector>

// hộp thẳng theo các trục
struct Box {
  Vec3 min, max;

  bool overlaps(const Box &o) const {
    return min.x < o.max.x && max.x > o.min.x && min.y < o.max.y && max.y > o.min.y &&
           min.z < o.max.z && max.z > o.min.z;
  }
};

struct Body {
  Vec3 position; // điểm giữa hai bàn chân
  Vec3 velocity; // đơn vị mỗi giây
  float width = 0.6f;
  float height = 1.8f;
  bool onGround = false;

  Box box() const {
    const float half = width / 2;
    return {position - Vec3(half, 0, half), position + Vec3(half, height, half)};
  }
};

// Đi tiếp seconds giây theo vận tốc hiện tại, gặp vật cản thì dừng ở trục đó và trượt
// theo các trục còn lại. Nhanh mấy cũng không lọt qua khối.
// obstacles: vật cản không phải khối, ví dụ cột, bàn ghế.
void moveBody(Body &body, const World &world, const std::vector<Box> &obstacles, float seconds);
#endif

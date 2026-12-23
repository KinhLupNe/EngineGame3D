/**
 * @file Body.h
 * @brief Vật chuyển động: rơi, va chạm, trượt dọc tường
 */
#ifndef BODY_H
#define BODY_H
#include "engine/physics/Box.h"
#include <functional>
#include <vector>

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

// Hàm thêm vào out mọi vật cản chạm tới vùng area. Game tự quyết vật cản là gì:
// đồ vật trong phòng, khối, sàn nhà...
using ObstacleFinder = std::function<void(const Box &area, std::vector<Box> &out)>;

// Đi tiếp seconds giây theo vận tốc hiện tại, gặp vật cản thì dừng ở trục đó và trượt
// theo các trục còn lại. Nhanh mấy cũng không lọt qua vật cản.
void moveBody(Body &body, const ObstacleFinder &findObstacles, float seconds);
#endif

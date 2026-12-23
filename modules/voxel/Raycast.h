/**
 * @file Raycast.h
 * @brief Bắn một tia vào thế giới khối: ngắm khối, ngắm bắn, kiểm tra có bị che không
 */
#ifndef RAYCAST_H
#define RAYCAST_H
#include "modules/voxel/World.h"
#include <cmath>
#include <limits>
#include <optional>

struct RayHit {
  int x, y, z;    // khối bị trúng
  int nx, ny, nz; // mặt bị trúng quay về hướng nào, khối mới sẽ đặt ở (x + nx, y + ny, z + nz)
  float distance;
};

// Đi từng ô một theo tia (Amanatides & Woo), nên không sót ô nào mà cũng không dò thừa.
// direction phải dài 1. stops(x, y, z) cho biết ô nào chặn được tia.
template <typename Stops>
std::optional<RayHit> castRay(const Vec3 &origin, const Vec3 &direction, float maxDistance,
                              Stops stops) {
  const float from[3] = {origin.x, origin.y, origin.z};
  const float along[3] = {direction.x, direction.y, direction.z};
  int cell[3], step[3];
  float next[3], span[3]; // tới vách kế tiếp còn bao xa, và hai vách cách nhau bao xa
  for (int i = 0; i < 3; i++) {
    cell[i] = static_cast<int>(std::floor(from[i]));
    step[i] = along[i] > 0 ? 1 : -1;
    span[i] = along[i] != 0 ? std::abs(1 / along[i]) : std::numeric_limits<float>::infinity();
    const float toWall = along[i] > 0 ? cell[i] + 1 - from[i] : from[i] - cell[i];
    next[i] = along[i] != 0 ? toWall * span[i] : std::numeric_limits<float>::infinity();
  }

  int normal[3] = {0, 0, 0};
  float distance = 0;
  while (distance <= maxDistance) {
    if (stops(cell[0], cell[1], cell[2]))
      return RayHit{cell[0], cell[1], cell[2], normal[0], normal[1], normal[2], distance};
    // bước qua vách gần nhất
    const int axis = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
    distance = next[axis];
    next[axis] += span[axis];
    cell[axis] += step[axis];
    normal[0] = normal[1] = normal[2] = 0;
    normal[axis] = -step[axis];
  }
  return std::nullopt;
}

// giữa hai điểm có khối kín nào chắn không
inline bool isBlocked(const World &world, const Vec3 &from, const Vec3 &to) {
  const Vec3 path = to - from;
  const float length = std::sqrt(Vec3::multi(path, path));
  const auto stops = [&](int x, int y, int z) { return world.isOpaque(x, y, z); };
  return length > 0 && castRay(from, path * (1 / length), length, stops).has_value();
}
#endif

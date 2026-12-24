#include "engine/render/SkyLight.h"
#include <algorithm>
#include <cmath>

SkyLight::SkyLight() : maps(WAYS, ShadowMap(SIZE, RADIUS)) {
  for (int i = 0; i < WAYS; i++) { // xoắn ốc, chia đều vòm trời, bỏ sát chân trời
    const float up = 1 - (i + 0.5f) / WAYS * 0.9f, across = std::sqrt(1 - up * up), turn = i * 2.3999632f;
    ways[i] = Vec3(std::cos(turn) * across, up, std::sin(turn) * across);
  }
}

std::vector<int> SkyLight::begin(const Vec3 &center) {
  std::vector<int> due;
  for (int i = 0; i < WAYS; i++) {
    const Vec3 moved = center - centers[i];
    if (!ready[i] || Vec3::multi(moved, moved) > RADIUS * RADIUS / 9)
      due.push_back(i);
  }
  if (due.empty()) {
    due.push_back(next);
    next = (next + 5) % WAYS; // hai khung liền nhau thì hai hướng khác hẳn nhau
  }
  for (const int way : due) {
    ready[way] = true;
    centers[way] = center;
    maps[way].begin(ways[way], center);
  }
  return due;
}

float SkyLight::seenFrom(const Vec3 &position, const Vec3 &normal) const {
  float seen = 0, total = 0;
  for (int i = 0; i < WAYS; i++) {
    const float weight = (std::max)(0.0f, Vec3::multi(ways[i], normal)) + 0.1f;
    total += weight;
    seen += weight * maps[i].lightAt(position, normal);
  }
  return seen / total;
}

float SkyLight::seenAt(const Vec3 &position) const {
  int seen = 0;
  for (const ShadowMap &map : maps)
    seen += map.isLit(position);
  return static_cast<float>(seen) / WAYS;
}

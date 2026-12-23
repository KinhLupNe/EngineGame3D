#include "engine/scene/Decal.h"
#include <algorithm>
#include <cmath>

void Decal::put(const Vec3 &point, const Vec3 &normal, float size, float turn, float depth) {
  const Vec3 up = normal.normalize();
  const Vec3 across = (std::abs(up.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0) * up).normalize();
  const Vec3 toward = (across * up).normalize(), side = (up * toward).normalize();
  box.position = point;
  box.rotation = Vec3();
  box.orientation = Quat::fromAxes(side, up, toward) * Quat::around(Vec3(0, 1, 0), turn);
  box.scale = Vec3(size, depth, size);
}

float DecalBox::cover(const Vec3 &point, const Vec3 &normal, int level, Color &paint) const {
  const Vec3 d = point - center;
  const float u = Vec3::multi(d, x), v = Vec3::multi(d, z);
  if (std::abs(u) >= 0.5f || std::abs(v) >= 0.5f || std::abs(Vec3::multi(d, y)) >= 0.5f)
    return 0;
  // mặt nằm nghiêng quá thì ảnh bị kéo thành sọc, nên mờ dần đi. Mặt sau của tường thì không dính.
  const float facing = std::clamp((Vec3::multi(normal, up) - 0.15f) / 0.35f, 0.0f, 1.0f);
  if (facing <= 0)
    return 0;
  const Texel &texel = texture->sample(u + 0.5f, 0.5f - v, level);
  const auto tint = [](int a, int b) { return static_cast<uint8_t>((a * b + 127) / 255); };
  paint = {tint(texel.color.r, color.r), tint(texel.color.g, color.g), tint(texel.color.b, color.b)};
  return texel.alpha / 255.0f * alpha * facing;
}

std::vector<DecalBox> collectDecals(const std::vector<Decal *> &decals, const Vec3 &eye, size_t limit) {
  std::vector<DecalBox> boxes;
  for (const Decal *decal : decals) {
    if (!decal->box.visible || decal->alpha <= 0 || !decal->texture || decal->texture->empty())
      continue;
    const Mat4 world = decal->box.getWorldMatrix();
    const auto column = [&](int i) { return Vec3(world.m[0][i], world.m[1][i], world.m[2][i]); };
    const Vec3 x = column(0), y = column(1), z = column(2);
    const float xx = Vec3::multi(x, x), yy = Vec3::multi(y, y), zz = Vec3::multi(z, z);
    if (xx < 1e-10f || yy < 1e-10f || zz < 1e-10f)
      continue; // bẹp dí
    const Texture &texture = decal->texture->front();
    boxes.push_back({x * (1 / xx), y * (1 / yy), z * (1 / zz), column(3), y.normalize(),
                     std::sqrt(xx + yy + zz) / 2, (std::min)(1.0f, decal->alpha),
                     texture.getSize() / std::sqrt((std::min)(xx, zz)), decal->color, &texture, &decal->texture});
  }
  if (boxes.size() > limit) {
    const auto away = [&](const DecalBox &box) {
      const Vec3 d = box.center - eye;
      return Vec3::multi(d, d);
    };
    std::vector<float> distances;
    for (const DecalBox &box : boxes)
      distances.push_back(away(box));
    std::nth_element(distances.begin(), distances.begin() + limit, distances.end());
    const float furthest = distances[limit];
    std::erase_if(boxes, [&](const DecalBox &box) { return away(box) >= furthest; });
  }
  return boxes;
}

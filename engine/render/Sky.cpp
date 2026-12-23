#include "engine/render/Sky.h"
#include <algorithm>
#include <cmath>

static Color gradient(const Sky &sky, const Vec3 &direction) {
  if (sky.horizon == sky.zenith)
    return sky.horizon;
  // Chia thành từng dải màu cho ra chất pixel. Màu thay đổi li ti còn làm terminal
  // phải gửi lại gần như mọi ô mỗi khung.
  static const float BANDS = 20;
  const float height = std::sqrt((std::max)(0.0f, direction.y));
  return mixColor(sky.horizon, sky.zenith, std::floor(height * BANDS + 0.5f) / BANDS);
}

// điểm nhìn có nằm trong ô vuông cạnh 2 * size quanh hướng target không
static bool inSquare(const Vec3 &direction, const Vec3 &target, float size) {
  const float ahead = Vec3::multi(direction, target);
  if (ahead <= 0)
    return false;
  const Vec3 side = (Vec3(0, 0, 1) * target).normalize();
  const Vec3 up = target * side;
  return std::abs(Vec3::multi(direction, side)) < size * ahead &&
         std::abs(Vec3::multi(direction, up)) < size * ahead;
}

Color Sky::hazeAt(const Vec3 &ray) const { return gradient(*this, ray.normalize()); }

Color Sky::at(const Vec3 &ray) const {
  const Vec3 direction = ray.normalize();
  const Color base = gradient(*this, direction);
  if (!hasSun || direction.y <= 0)
    return base; // dưới đường chân trời không có gì
  if (inSquare(direction, toSun, 0.06f))
    return sunColor;
  if (inSquare(direction, toSun * -1, 0.045f))
    return {222, 228, 240};
  if (stars > 0 && direction.y > 0.05f) {
    // chia trời thành ô nhỏ, khoảng một phần trăm ô có sao, sáng yếu khác nhau
    const int x = static_cast<int>(std::floor(direction.x / (direction.y + 0.4f) * 90));
    const int z = static_cast<int>(std::floor(direction.z / (direction.y + 0.4f) * 90));
    uint32_t h = x * 374761393u + z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    if (h % 100 == 0)
      return mixColor(base, {255, 255, 255}, stars * (0.35f + (h >> 8) % 64 / 100.0f));
  }
  return base;
}

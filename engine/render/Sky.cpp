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

// lệch khỏi hướng target bao nhiêu (sin của góc), quay lưng lại thì tính là 1
static float awayFrom(const Vec3 &direction, const Vec3 &target) {
  const float ahead = Vec3::multi(direction, target);
  return ahead <= 0 ? 1.0f : std::sqrt((std::max)(0.0f, 1 - ahead * ahead));
}

// quầng sáng quanh mặt trời, mặt trăng, cũng chia bậc như nền trời
static float haloAt(float away, float reach, float strength) {
  const float t = (std::max)(0.0f, 1 - away / reach);
  return std::floor(t * t * t * strength * 24 + 0.5f) / 24;
}

static const float SUN_SIZE = 0.07f, MOON_SIZE = 0.05f; // trong PathTracer.hlsl cũng có hai số này

bool Sky::hitsDisc(const Vec3 &ray) const {
  const Vec3 direction = ray.normalize();
  return hasSun && direction.y > 0 && (awayFrom(direction, toSun) < SUN_SIZE || awayFrom(direction, toSun * -1) < MOON_SIZE);
}

Color Sky::hazeAt(const Vec3 &ray) const { return gradient(*this, ray.normalize()); }

Color Sky::at(const Vec3 &ray) const {
  const Vec3 direction = ray.normalize();
  const Color base = gradient(*this, direction);
  if (!hasSun)
    return base;
  const Color moon{222, 228, 240};
  const float sunAway = awayFrom(direction, toSun), moonAway = awayFrom(direction, toSun * -1);
  if (direction.y > 0 && sunAway < SUN_SIZE)
    return sunColor;
  if (direction.y > 0 && moonAway < MOON_SIZE)
    return moon;
  // thiên thể còn trên chân trời thì mới có quầng, và quầng lan xuống cả dưới chân trời
  if (const float halo = toSun.y > 0 ? haloAt(sunAway, 0.8f, 0.8f) : haloAt(moonAway, 0.5f, 0.35f); halo > 0)
    return mixColor(base, toSun.y > 0 ? sunColor : moon, halo);
  if (direction.y <= 0)
    return base; // dưới đường chân trời không có sao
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

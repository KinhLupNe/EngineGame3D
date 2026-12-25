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
  if (sky.smooth)
    return mixColor(sky.horizon, sky.zenith, height);
  return mixColor(sky.horizon, sky.zenith, std::floor(height * BANDS + 0.5f) / BANDS);
}

// lệch khỏi hướng target bao nhiêu (sin của góc), quay lưng lại thì tính là 1
static float awayFrom(const Vec3 &direction, const Vec3 &target) {
  const float ahead = Vec3::multi(direction, target);
  return ahead <= 0 ? 1.0f : std::sqrt((std::max)(0.0f, 1 - ahead * ahead));
}

// quầng sáng quanh mặt trời, mặt trăng, cũng chia bậc như nền trời
static float haloAt(float away, float reach, float strength, bool smooth) {
  const float t = (std::max)(0.0f, 1 - away / reach);
  if (smooth)
    return t * t * t * strength;
  return std::floor(t * t * t * strength * 24 + 0.5f) / 24;
}

static const float SUN_SIZE = 0.07f, MOON_SIZE = 0.05f; // trong PathTracer.hlsl cũng có hai số này

bool Sky::hitsDisc(const Vec3 &ray) const {
  const Vec3 direction = ray.normalize();
  return hasSun && direction.y > 0 && (awayFrom(direction, toSun) < SUN_SIZE || awayFrom(direction, toSun * -1) < MOON_SIZE);
}

Color Sky::hazeAt(const Vec3 &ray) const { return gradient(*this, ray.normalize()); }

Color Sky::at(const Vec3 &ray) const {
  Color color = plainAt(ray);
  if (!clouds && !ridges)
    return color;
  const Vec3 direction = ray.normalize();
  const Color haze = gradient(*this, direction);
  const auto ease = [](float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
  };
  if (ridges) {
    if (const RidgeMap::Spot spot = ridges->at(direction); spot.layer >= 0) {
      // dãy càng xa càng chìm vào màu chân trời, và dãy nào chân cũng ngập trong sương
      const float far = 0.30f + 0.17f * spot.layer, misty = far + (1 - far) * ease(spot.deep * 1.25f) * 0.85f;
      return mixColor(mixColor(ridgeDark, ridgeLit, spot.lit), horizon, misty);
    }
  }
  const float height = cloudBelow ? std::abs(direction.y) + 0.35f : direction.y;
  if (clouds && height > 0.01f) {
    const float reach = 1 / ((height + 0.16f) * 7.5f * cloudSize);
    const CloudMap::Spot low = clouds->at(direction.x * reach + cloudX, direction.z * reach + cloudZ);
    const CloudMap::Spot high = clouds->at(direction.z * reach * 0.55f + cloudX * 0.4f + 0.3f, direction.x * reach * 0.9f - cloudZ * 0.4f + 0.7f); // tầng cao, mỏng
    const float rise = ease(height / 0.16f);
    const float ahead = (std::max)(0.0f, Vec3::multi(direction, toSun)), near = std::pow(ahead, 9.0f);
    const auto lay = [&](const CloudMap::Spot &spot, float strength) {
      const float cover = spot.dense * strength * rise;
      if (cover <= 0.004f)
        return;
      // ngược nắng thì chỗ mây mỏng rực lên, thành viền sáng quanh cụm mây
      const float silver = toSun.y > 0 ? near * (1 - 0.75f * spot.dense) : 0;
      Color own = mixColor(cloudDark, cloudLit, ease(spot.lit * 1.15f));
      own = mixColor(own, sunColor, std::clamp(silver * 1.1f, 0.0f, 1.0f));
      own = mixColor(haze, own, 0.35f + 0.65f * ease(height / 0.4f)); // xa về phía chân trời thì nhạt đi
      color = mixColor(color, own, std::clamp(cover, 0.0f, 1.0f));
    };
    lay(high, 0.38f);
    lay(low, 0.96f);
  }
  return color;
}

Color Sky::plainAt(const Vec3 &ray) const {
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
  if (const float halo = toSun.y > 0 ? haloAt(sunAway, 0.8f, 0.8f, smooth) : haloAt(moonAway, 0.5f, 0.35f, smooth); halo > 0)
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

#include "engine/render/Texture.h"
#include "engine/render/LightMath.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>

// Trung bình bốn điểm thành một. Điểm trong suốt không được góp màu, không thì
// mép lá ở xa bị viền đen.
static Texel average(const Texel &a, const Texel &b, const Texel &c, const Texel &d) {
  const Texel all[4] = {a, b, c, d};
  // trộn theo lượng ánh sáng thật, không thì tường gạch càng xa càng tối
  Vec3 light;
  int alpha = 0;
  for (const Texel &t : all) {
    light = light + LightMath::linearOf(t.color) * static_cast<float>(t.alpha);
    alpha += t.alpha;
  }
  if (alpha == 0)
    return a;
  const auto channel = [&](float sum) { return LightMath::encode(sum / alpha); };
  return {{channel(light.x), channel(light.y), channel(light.z)}, static_cast<uint8_t>((alpha + 2) / 4)};
}

static uint64_t nextId() {
  static std::atomic<uint64_t> last = 0;
  return ++last;
}

Texture::Texture(int size, std::vector<Texel> texels) : size(size), id(nextId()) {
  if (size <= 0 || (size & (size - 1)) != 0 ||
      texels.size() != static_cast<size_t>(size) * size)
    throw std::invalid_argument("Texture must be square with a power-of-two size");

  // Ảnh lá cây vẽ mép mịn có vài điểm mờ ở viền, vẫn là lá. Phải mờ nhiều hơn chỗ thủng thì mới là kính.
  size_t holes = 0, glassy = 0;
  for (const Texel &t : texels) {
    holes += t.alpha < 16;
    glassy += t.alpha >= 16 && t.alpha < 240;
  }
  kind = glassy > 0 && glassy >= holes / 2 ? Kind::TRANSLUCENT : holes > 0 || glassy > 0 ? Kind::CUTOUT : Kind::SOLID;

  levels.push_back(std::move(texels));
  for (int half = size / 2; half >= 1; half /= 2) {
    const std::vector<Texel> &big = levels.back();
    std::vector<Texel> small;
    small.reserve(static_cast<size_t>(half) * half);
    for (int y = 0; y < half; y++)
      for (int x = 0; x < half; x++) {
        const Texel *row = &big[static_cast<size_t>(y) * 2 * half * 2 + x * 2];
        small.push_back(average(row[0], row[1], row[half * 2], row[half * 2 + 1]));
      }
    levels.push_back(std::move(small));
  }
}

const Texel &Texture::sample(float u, float v, int level) const {
  level = std::clamp(level, 0, static_cast<int>(levels.size()) - 1);
  const int side = size >> level;
  // & (side - 1) là phép lặp lại ảnh, đúng cả với số âm vì side là lũy thừa của 2
  const int x = static_cast<int>(std::floor(u * side)) & (side - 1);
  const int y = static_cast<int>(std::floor(v * side)) & (side - 1);
  return levels[level][static_cast<size_t>(side - 1 - y) * side + x];
}

Texture &Texture::setSlopes(std::vector<Slope> slopes) {
  if (slopes.size() != levels[0].size())
    throw std::invalid_argument("Relief must have the same size as the texture");
  relief.clear();
  relief.push_back(std::move(slopes));
  for (int half = size / 2; half >= 1; half /= 2) {
    const std::vector<Slope> &big = relief.back();
    std::vector<Slope> small;
    small.reserve(static_cast<size_t>(half) * half);
    for (int y = 0; y < half; y++)
      for (int x = 0; x < half; x++) {
        const Slope *row = &big[static_cast<size_t>(y) * 2 * half * 2 + x * 2];
        const Slope &a = row[0], &b = row[1], &c = row[half * 2], &d = row[half * 2 + 1];
        small.push_back({static_cast<int8_t>((a.right + b.right + c.right + d.right) / 4),
                         static_cast<int8_t>((a.up + b.up + c.up + d.up) / 4)});
      }
    relief.push_back(std::move(small));
  }
  id = nextId(); // card màn hình nhớ ảnh theo số này
  return *this;
}

Texture &Texture::setRelief(const std::vector<float> &heights, float depth) {
  if (heights.size() != levels[0].size())
    throw std::invalid_argument("Relief must have the same size as the texture");
  const auto at = [&](int x, int y) { return heights[static_cast<size_t>(y & (size - 1)) * size + (x & (size - 1))]; };
  std::vector<Slope> slopes;
  slopes.reserve(heights.size());
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      const float right = (at(x - 1, y) - at(x + 1, y)) * 0.5f * depth, up = (at(x, y + 1) - at(x, y - 1)) * 0.5f * depth;
      const float whole = 127 / std::sqrt(right * right + up * up + 1);
      slopes.push_back({static_cast<int8_t>(std::lround(right * whole)), static_cast<int8_t>(std::lround(up * whole))});
    }
  return setSlopes(std::move(slopes));
}

Texture &Texture::setReliefFromImage(float depth) {
  std::vector<float> heights;
  heights.reserve(levels[0].size());
  for (const Texel &t : levels[0])
    heights.push_back((t.color.r * 0.3f + t.color.g * 0.59f + t.color.b * 0.11f) / 255);
  return setRelief(heights, depth);
}

Slope Texture::slopeAt(float u, float v, int level) const {
  if (relief.empty())
    return {};
  level = std::clamp(level, 0, static_cast<int>(relief.size()) - 1);
  const int side = size >> level;
  const int x = static_cast<int>(std::floor(u * side)) & (side - 1);
  const int y = static_cast<int>(std::floor(v * side)) & (side - 1);
  return relief[level][static_cast<size_t>(side - 1 - y) * side + x];
}

Texture &Texture::setSoft(bool on) {
  soft = on;
  id = nextId();
  return *this;
}

Texel Texture::sampleSoft(float u, float v, int level, float &tiltRight, float &tiltUp) const {
  level = std::clamp(level, 0, static_cast<int>(levels.size()) - 1);
  const int side = size >> level;
  const float x = u * side - 0.5f, y = v * side - 0.5f, fx = x - std::floor(x), fy = y - std::floor(y);
  const int left = static_cast<int>(std::floor(x)), low = static_cast<int>(std::floor(y));
  float r = 0, g = 0, b = 0, alpha = 0;
  tiltRight = tiltUp = 0;
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 2; i++) {
      const float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
      const size_t at = static_cast<size_t>(side - 1 - ((low + j) & (side - 1))) * side + ((left + i) & (side - 1));
      const Texel &texel = levels[level][at];
      r += texel.color.r * w, g += texel.color.g * w, b += texel.color.b * w, alpha += texel.alpha * w;
      if (!relief.empty()) {
        tiltRight += relief[level][at].right * w / 127;
        tiltUp += relief[level][at].up * w / 127;
      }
    }
  const auto part = [](float c) { return static_cast<uint8_t>(c + 0.5f); };
  return {{part(r), part(g), part(b)}, part(alpha)};
}

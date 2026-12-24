#include "engine/render/Texture.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>

// Trung bình bốn điểm thành một. Điểm trong suốt không được góp màu, không thì
// mép lá ở xa bị viền đen.
static Texel average(const Texel &a, const Texel &b, const Texel &c, const Texel &d) {
  const Texel all[4] = {a, b, c, d};
  int red = 0, green = 0, blue = 0, alpha = 0;
  for (const Texel &t : all) {
    red += t.color.r * t.alpha;
    green += t.color.g * t.alpha;
    blue += t.color.b * t.alpha;
    alpha += t.alpha;
  }
  if (alpha == 0)
    return a;
  const auto channel = [&](int sum) { return static_cast<uint8_t>((sum + alpha / 2) / alpha); };
  return {{channel(red), channel(green), channel(blue)}, static_cast<uint8_t>((alpha + 2) / 4)};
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

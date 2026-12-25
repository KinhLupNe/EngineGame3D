#include "engine/render/Bloom.h"
#include <cmath>

void Bloom::Layer::resize(int width, int height) {
  this->width = width;
  this->height = height;
  cells.resize(static_cast<size_t>(width) * height);
}

Vec3 Bloom::Layer::at(float x, float y) const {
  x = std::clamp(x - 0.5f, 0.0f, static_cast<float>(width - 1));
  y = std::clamp(y - 0.5f, 0.0f, static_cast<float>(height - 1));
  const int left = static_cast<int>(x), low = static_cast<int>(y);
  const int right = (std::min)(left + 1, width - 1), high = (std::min)(low + 1, height - 1);
  const float u = x - left, v = y - low;
  const Vec3 *a = &cells[static_cast<size_t>(low) * width], *b = &cells[static_cast<size_t>(high) * width];
  return (a[left] * (1 - u) + a[right] * u) * (1 - v) + (b[left] * (1 - u) + b[right] * u) * v;
}

void Bloom::prepare(int width, int height) {
  // Lớp nhỏ nhất cao chừng sáu ô: quầng rộng nhất luôn chiếm cùng một phần màn hình, hình to hay nhỏ cũng vậy
  size_t count = 1;
  for (int side = height; side > 11 && count < 8; side /= 2)
    count++;
  layers.resize(count);
  for (Layer &layer : layers) {
    layer.resize(width, height);
    width = (std::max)(1, (width + 1) / 2);
    height = (std::max)(1, (height + 1) / 2);
  }
}

void Bloom::shrink(const Layer &from, Layer &to, bool first) {
  const float stepX = static_cast<float>(from.width) / to.width, stepY = static_cast<float>(from.height) / to.height;
  parallelFor(to.height, [&](int begin, int end) {
    for (int y = begin; y < end; y++)
      for (int x = 0; x < to.width; x++) {
        const float cx = (x + 0.5f) * stepX, cy = (y + 0.5f) * stepY;
        // Năm nhóm chồng lên nhau, nhóm giữa nặng một nửa. Lấy một nhóm bốn ô thôi thì vật chạy là quầng giật.
        static const float OFFSETS[5][3] = {{0, 0, 0.5f}, {-1, -1, 0.125f}, {1, -1, 0.125f}, {-1, 1, 0.125f}, {1, 1, 0.125f}};
        Vec3 sum;
        float weights = 0;
        for (const auto &[dx, dy, weight] : OFFSETS) {
          const Vec3 group = from.at(cx + dx, cy + dy);
          const float w = first ? weight / (1 + (std::max)({group.x, group.y, group.z})) : weight;
          sum = sum + group * w;
          weights += w;
        }
        to.cells[static_cast<size_t>(y) * to.width + x] = sum * (1 / weights);
      }
  });
}

void Bloom::spread() {
  for (size_t i = 1; i < layers.size(); i++)
    shrink(layers[i - 1], layers[i], i == 1);
  // Đi ngược từ lớp nhỏ nhất, phóng lên qua lưới 3 x 3 rồi trộn vào lớp to hơn nó
  for (size_t i = layers.size() - 1; i > 1; i--) {
    const Layer &small = layers[i];
    Layer &big = layers[i - 1];
    const float stepX = static_cast<float>(small.width) / big.width, stepY = static_cast<float>(small.height) / big.height;
    parallelFor(big.height, [&](int begin, int end) {
      for (int y = begin; y < end; y++)
        for (int x = 0; x < big.width; x++) {
          const float cx = (x + 0.5f) * stepX, cy = (y + 0.5f) * stepY;
          Vec3 sum;
          for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
              sum = sum + small.at(cx + dx, cy + dy) * ((2.0f - std::abs(dx)) * (2.0f - std::abs(dy)) / 16);
          Vec3 &own = big.cells[static_cast<size_t>(y) * big.width + x];
          own = own * 0.45f + sum * 0.55f;
        }
    });
  }
}

Vec3 Bloom::at(int x, int y) const {
  if (layers.size() < 2)
    return Vec3();
  const Layer &half = layers[1];
  return half.at((x + 0.5f) * half.width / layers[0].width, (y + 0.5f) * half.height / layers[0].height);
}

// Chỉ lấy những điểm thật chói ở lớp một phần tư rồi kéo dài ra hai bên, mỗi lượt xa gấp đôi lượt trước
void Bloom::stretch() {
  const Layer &from = layers[0];
  streaks.resize((std::max)(1, from.width / 2), (std::max)(1, from.height / 2));
  const float stepX = static_cast<float>(from.width) / streaks.width, stepY = static_cast<float>(from.height) / streaks.height;
  for (int y = 0; y < streaks.height; y++)
    for (int x = 0; x < streaks.width; x++) {
      const Vec3 own = from.at((x + 0.5f) * stepX, (y + 0.5f) * stepY);
      const float top = (std::max)({own.x, own.y, own.z}), over = (std::max)(0.0f, top - 0.45f);
      streaks.cells[static_cast<size_t>(y) * streaks.width + x] = top > 0 ? own * (over / top) : Vec3();
    }
  std::vector<Vec3> line(streaks.width);
  for (int y = 0; y < streaks.height; y++) {
    Vec3 *row = &streaks.cells[static_cast<size_t>(y) * streaks.width];
    for (int reach = 1; reach < streaks.width / 6; reach *= 3) {
      std::copy(row, row + streaks.width, line.begin());
      for (int x = 0; x < streaks.width; x++) {
        Vec3 sum = line[x] * 0.4f;
        for (const int side : {-reach, reach})
          if (x + side >= 0 && x + side < streaks.width)
            sum = sum + line[x + side] * 0.3f;
        row[x] = sum;
      }
    }
  }
}

Vec3 Bloom::streakAt(int x, int y) const {
  if (streaks.width == 0 || layers.empty())
    return Vec3();
  const Vec3 light = streaks.at((x + 0.5f) * streaks.width / layers[0].width, (y + 0.5f) * streaks.height / layers[0].height);
  return Vec3(light.x * 0.75f, light.y * 0.95f, light.z * 1.2f);
}

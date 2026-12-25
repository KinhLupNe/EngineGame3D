#include "engine/render/Clouds.h"
#include "engine/platform/Parallel.h"
#include <algorithm>
#include <cmath>

static const float TURN = 6.2831853f;

static float valueAt(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

// nhiễu mượt, lặp tròn sau mỗi period ô
static float noise(float x, float y, int period, uint32_t seed) {
  const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
  const auto ease = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  const float fx = ease(x - ix), fy = ease(y - iy);
  const auto at = [&](int a, int b) { return valueAt(((a % period) + period) % period, ((b % period) + period) % period, seed); };
  const float low = at(ix, iy) * (1 - fx) + at(ix + 1, iy) * fx, high = at(ix, iy + 1) * (1 - fx) + at(ix + 1, iy + 1) * fx;
  return low * (1 - fy) + high * fy;
}

static float layered(float u, float v, int cells, int octaves, uint32_t seed) {
  float sum = 0, share = 0.5f, whole = 0;
  for (int i = 0; i < octaves; i++, cells *= 2, share *= 0.52f) {
    sum += share * noise(u * cells, v * cells, cells, seed + i * 17);
    whole += share;
  }
  return sum / whole;
}

static float smooth(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

CloudMap::CloudMap(uint32_t seed, float cover, float sunAngle) : dense(static_cast<size_t>(SIZE) * SIZE), lit(dense.size()) {
  parallelFor(SIZE, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < SIZE; x++) {
        const float u = static_cast<float>(x) / SIZE, v = static_cast<float>(y) / SIZE;
        const float bendU = layered(u, v, 4, 4, seed + 101) - 0.5f, bendV = layered(u, v, 4, 4, seed + 211) - 0.5f;
        const float body = layered(u + bendU * 0.22f, v + bendV * 0.22f, 5, 7, seed);
        // cụm to quyết định chỗ nào có mây, chi tiết nhỏ gặm mép cho xơ ra
        const float herd = layered(u, v, 2, 3, seed + 307);
        const float raw = body * 0.72f + herd * 0.42f - 0.07f;
        dense[static_cast<size_t>(y) * SIZE + x] = smooth((raw - (0.78f - 0.46f * cover)) / 0.24f);
      }
  });
  const float stepX = std::sin(sunAngle) * 5, stepY = std::cos(sunAngle) * 5;
  parallelFor(SIZE, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < SIZE; x++) {
        float blocked = 0;
        for (int i = 1; i <= 7; i++) {
          const int px = static_cast<int>(x + stepX * i + SIZE * 8) & (SIZE - 1), py = static_cast<int>(y + stepY * i + SIZE * 8) & (SIZE - 1);
          blocked += dense[static_cast<size_t>(py) * SIZE + px] * (1.15f - i * 0.12f);
        }
        const float own = dense[static_cast<size_t>(y) * SIZE + x];
        lit[static_cast<size_t>(y) * SIZE + x] = std::exp(-0.62f * blocked) * (1 - 0.25f * own);
      }
  });
}

float CloudMap::sample(const std::vector<float> &table, float u, float v) const {
  const float x = (u - std::floor(u)) * SIZE, y = (v - std::floor(v)) * SIZE;
  const int ix = static_cast<int>(x) & (SIZE - 1), iy = static_cast<int>(y) & (SIZE - 1), jx = (ix + 1) & (SIZE - 1), jy = (iy + 1) & (SIZE - 1);
  const float fx = x - std::floor(x), fy = y - std::floor(y);
  const float *a = &table[static_cast<size_t>(iy) * SIZE], *b = &table[static_cast<size_t>(jy) * SIZE];
  return (a[ix] * (1 - fx) + a[jx] * fx) * (1 - fy) + (b[ix] * (1 - fx) + b[jx] * fx) * fy;
}

RidgeMap::RidgeMap(uint32_t seed, float height, float rough, float sunAngle) {
  for (int layer = 0; layer < LAYERS; layer++) {
    tops[layer].resize(COLUMNS);
    sides[layer].resize(COLUMNS);
    const float share = 0.34f + 0.66f * layer / (LAYERS - 1);
    const int cells = 11 - layer * 2;
    for (int i = 0; i < COLUMNS; i++) {
      const float u = static_cast<float>(i) / COLUMNS;
      float sum = 0, weight = 0.5f, whole = 0;
      int count = cells;
      for (int k = 0; k < 6; k++, count *= 2, weight *= 0.5f) {
        const float raw = noise(u * count, layer * 7.3f + k * 3.1f, count, seed + layer * 53);
        const float sharp = 1 - std::abs(raw * 2 - 1);
        sum += weight * (raw * (1 - rough) + sharp * sharp * rough);
        whole += weight;
      }
      tops[layer][i] = height * share * (0.25f + 0.95f * sum / whole);
    }
    for (int i = 0; i < COLUMNS; i++) { // sườn dốc xuống về phía nắng thì sáng
      const float slope = (tops[layer][(i + 5) % COLUMNS] - tops[layer][(i + COLUMNS - 5) % COLUMNS]) / (10 * TURN / COLUMNS);
      const float side = std::sin(sunAngle - TURN * i / COLUMNS);
      sides[layer][i] = std::clamp(0.5f - slope * side * 0.9f, 0.0f, 1.0f);
    }
  }
}

RidgeMap::Spot RidgeMap::at(const Vec3 &direction) const {
  Spot spot;
  const float flat = std::sqrt(direction.x * direction.x + direction.z * direction.z);
  if (flat < 0.2f)
    return spot;
  const float high = direction.y / flat, turn = std::atan2(direction.x, direction.z) / TURN;
  const float place = (turn - std::floor(turn)) * COLUMNS;
  const int i = static_cast<int>(place) % COLUMNS, j = (i + 1) % COLUMNS;
  const float t = place - std::floor(place);
  for (int layer = 0; layer < LAYERS; layer++) {
    const float top = tops[layer][i] * (1 - t) + tops[layer][j] * t;
    if (high < top) {
      spot.layer = layer;
      spot.deep = std::clamp(1 - high / (std::max)(0.001f, top), 0.0f, 1.0f);
      spot.lit = sides[layer][i] * (1 - t) + sides[layer][j] * t;
      return spot;
    }
  }
  return spot;
}

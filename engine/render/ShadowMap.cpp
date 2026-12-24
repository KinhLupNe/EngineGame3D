#include "engine/render/ShadowMap.h"
#include <algorithm>
#include <cmath>

static const float NOTHING = 1e9f;

ShadowMap::ShadowMap(int size, float radius)
  : size(size), radius(radius), depths(static_cast<size_t>(size) * size, NOTHING) {
}

void ShadowMap::begin(const Vec3 &toSun, const Vec3 &center, bool keepTriangles) {
  triangles.resize(keepTriangles ? depths.size() : 0);
  std::fill(depths.begin(), depths.end(), NOTHING);
  this->toSun = toSun;
  // mặt trời đứng bóng thì chọn trục khác, không thì hai hướng trùng nhau
  const Vec3 helper = std::abs(toSun.y) > 0.99f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
  right = (helper * toSun).normalize();
  up = toSun * right;
  texel = 2 * radius / size;
  // dời từng ô chẵn một, để bóng không rung khi camera đi
  left = std::floor((Vec3::multi(right, center) - radius) / texel) * texel;
  bottom = std::floor((Vec3::multi(up, center) - radius) / texel) * texel;
}

ScreenPoint ShadowMap::project(const Vec3 &world) const {
  return {(Vec3::multi(right, world) - left) / texel, (Vec3::multi(up, world) - bottom) / texel,
          -Vec3::multi(toSun, world)};
}

void ShadowMap::addTriangle(const ScreenPoint &a, const ScreenPoint &b, const ScreenPoint &c,
                            uint32_t triangle, const Texture *texture, const Vec2 *uv,
                            const Tile &tile) {
  // mặt quay lưng với mặt trời tự bị bỏ, vì vật kín luôn có mặt trước che rồi
  rasterizeTriangle(a, b, c, tile, [&](int x, int y, float z, float wb, float wc) {
    const size_t i = static_cast<size_t>(y) * size + x;
    if (z >= depths[i])
      return;
    if (texture) {
      const float u = uv[0].x + wb * (uv[1].x - uv[0].x) + wc * (uv[2].x - uv[0].x);
      const float v = uv[0].y + wb * (uv[1].y - uv[0].y) + wc * (uv[2].y - uv[0].y);
      if (texture->sample(u, v).alpha < 128)
        return;
    }
    depths[i] = z;
    if (!triangles.empty())
      triangles[i] = triangle;
  });
}

bool ShadowMap::reaches(const Vec3 &center, float radius) const {
  const float x = Vec3::multi(right, center) - left, y = Vec3::multi(up, center) - bottom;
  const float across = 2 * this->radius;
  return x > -radius && y > -radius && x < across + radius && y < across + radius;
}

void ShadowMap::collectPatches(const Vec3 &sunlight, std::vector<LitPatch> &out) const {
  const int stride = (std::max)(1, size / 24);
  const float area = stride * texel * stride * texel;
  // Lấy mẫu ở những chỗ cố định trong thế giới chứ không cố định trên bản đồ bóng,
  // không thì camera nhích một chút là ánh sáng hắt nhấp nháy.
  const auto firstOf = [&](float edge) {
    const int column = static_cast<int>(std::lround(edge / texel));
    return ((-column) % stride + stride) % stride;
  };
  for (int y = firstOf(bottom); y < size; y += stride)
    for (int x = firstOf(left); x < size; x += stride) {
      const size_t i = static_cast<size_t>(y) * size + x;
      if (depths[i] == NOTHING)
        continue;
      out.push_back({right * (left + x * texel) + up * (bottom + y * texel) - toSun * depths[i],
                     triangles[i], sunlight * area, area});
    }
}

bool ShadowMap::isLit(const Vec3 &world) const {
  const ScreenPoint p = project(world);
  const int x = static_cast<int>(p.x + 0.5f), y = static_cast<int>(p.y + 0.5f);
  return x < 0 || y < 0 || x >= size || y >= size || depths[static_cast<size_t>(y) * size + x] >= p.z;
}

float ShadowMap::lightAt(const Vec3 &world, const Vec3 &normal) const {
  // nhích ra khỏi mặt một chút, không thì mặt tự đổ bóng lốm đốm lên chính nó
  const ScreenPoint p = project(world + normal * (texel * 1.5f));
  const int x = static_cast<int>(std::floor(p.x)), y = static_cast<int>(std::floor(p.y));
  if (x < 0 || y < 0 || x + 1 >= size || y + 1 >= size)
    return 1; // ngoài vùng có bóng

  // trung bình bốn ô quanh điểm cho mép bóng bớt răng cưa
  const float limit = p.z - texel * 0.5f;
  const float *row = &depths[static_cast<size_t>(y) * size + x];
  const float fx = p.x - x, fy = p.y - y;
  const auto lit = [&](float depth) { return depth >= limit ? 1.0f : 0.0f; };
  const float low = lit(row[0]) * (1 - fx) + lit(row[1]) * fx;
  const float high = lit(row[size]) * (1 - fx) + lit(row[size + 1]) * fx;
  // gần mép bản đồ thì nhạt dần, không thì bóng ở xa cắt cụt và tự hiện ra khi bước tới
  const float edge = (std::min)({p.x, p.y, size - 1 - p.x, size - 1 - p.y}) / (size * 0.08f);
  const float light = low * (1 - fy) + high * fy;
  return edge < 1 ? 1 - (1 - light) * (std::max)(0.0f, edge) : light;
}

#include "engine/render/ShadowMap.h"
#include <algorithm>
#include <cmath>

static const float NOTHING = 1e9f;

ShadowMap::ShadowMap(int size, float radius)
  : size(size), radius(radius), depths(static_cast<size_t>(size) * size, NOTHING) {
}

void ShadowMap::begin(const Vec3 &toSun, const Vec3 &center, bool keepTriangles) {
  aim(toSun, center, keepTriangles);
  clear();
}

void ShadowMap::clear() { std::fill(depths.begin(), depths.end(), NOTHING); }

void ShadowMap::clear(const Tile &area) {
  for (int y = area.bottom; y < area.top; y++)
    std::fill(depths.begin() + static_cast<size_t>(y) * size + area.left, depths.begin() + static_cast<size_t>(y) * size + area.right, NOTHING);
}

Tile ShadowMap::tileOf(const Vec3 &center, float radius) const {
  const ScreenPoint p = project(center);
  const float reach = radius / texel + 2; // nới ra vì lúc tô còn làm tròn
  const auto cut = [&](float v) { return static_cast<int>(std::clamp(v, 0.0f, static_cast<float>(size))); };
  return {cut(p.x - reach), cut(p.y - reach), cut(p.x + reach + 1), cut(p.y + reach + 1)};
}

std::vector<Tile> ShadowMap::follow(const ShadowMap &other) {
  const bool same = size == other.size && radius == other.radius && toSun == other.toSun && triangles.size() == other.triangles.size();
  const float moveX = same ? (other.left - left) / texel : 0, moveY = same ? (other.bottom - bottom) / texel : 0;
  size = other.size;
  radius = other.radius;
  toSun = other.toSun, right = other.right, up = other.up;
  texel = other.texel, left = other.left, bottom = other.bottom;
  depths.resize(other.depths.size());
  triangles.resize(other.triangles.size());
  const int dx = static_cast<int>(std::lround(std::clamp(moveX, -1e6f, 1e6f))), dy = static_cast<int>(std::lround(std::clamp(moveY, -1e6f, 1e6f)));
  if (!same || std::abs(dx) >= size || std::abs(dy) >= size) {
    clear();
    return {{0, 0, size, size}};
  }
  if (dx == 0 && dy == 0)
    return {};
  // chép từng dòng, đi theo chiều mà dòng nguồn chưa bị đè lên
  const auto slide = [&](auto &cells) {
    for (int i = 0; i < size; i++) {
      const int y = dy >= 0 ? i : size - 1 - i, from = y + dy;
      if (from < 0 || from >= size)
        continue;
      const auto source = cells.begin() + static_cast<size_t>(from) * size, target = cells.begin() + static_cast<size_t>(y) * size;
      if (dx >= 0)
        std::copy(source + dx, source + size, target);
      else
        std::copy_backward(source, source + size + dx, target + size);
    }
  };
  slide(depths);
  if (!triangles.empty())
    slide(triangles);
  std::vector<Tile> strips;
  if (dy != 0)
    strips.push_back(dy > 0 ? Tile{0, size - dy, size, size} : Tile{0, 0, size, -dy});
  if (dx != 0)
    strips.push_back(dx > 0 ? Tile{size - dx, 0, size, size} : Tile{0, 0, -dx, size});
  for (const Tile &strip : strips)
    clear(strip);
  return strips;
}

void ShadowMap::copyFrom(const ShadowMap &other) {
  std::copy(other.depths.begin(), other.depths.end(), depths.begin());
  std::copy(other.triangles.begin(), other.triangles.end(), triangles.begin());
}

void ShadowMap::aim(const Vec3 &toSun, const Vec3 &center, bool keepTriangles) {
  triangles.resize(keepTriangles ? depths.size() : 0);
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

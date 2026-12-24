#include "engine/render/Reflector.h"
#include "engine/render/LightMath.h"
#include <algorithm>
#include <cmath>

static Vec3 vec(const TreePoint &p) { return {p.x, p.y, p.z}; }

// ảnh nào dán lên tam giác này, -1 là không có
static int imageOf(int own, int mesh) { return own == -2 ? mesh : own; }

// trả về độ đục, từ 0 tới 255. Giống hàm cùng tên trong PathTracer.hlsl.
float Reflector::texelAt(int image, float repeat, uint32_t facet, float b, float c, int level, Vec3 &color) const {
  const GpuDetail &d = world.details.items[facet];
  const float a = 1 - b - c;
  const float u = (d.u0 * a + d.u1 * b + d.u2 * c) * repeat, v = (d.v0 * a + d.v1 * b + d.v2 * c) * repeat;
  const GpuImage &where = world.images.items[image];
  int side = static_cast<int>(where.side);
  uint32_t start = where.first;
  for (int i = (std::min)(level, static_cast<int>(where.levels) - 1); i > 0; i--) {
    start += side * side;
    side >>= 1;
  }
  const int x = static_cast<int>(std::floor(u * side)) & (side - 1), y = static_cast<int>(std::floor(v * side)) & (side - 1);
  const uint32_t packed = world.texels.items[start + static_cast<size_t>(side - 1 - y) * side + x];
  color = LightMath::linearOf({static_cast<uint8_t>(packed), static_cast<uint8_t>(packed >> 8), static_cast<uint8_t>(packed >> 16)});
  return static_cast<float>(packed >> 24);
}

bool Reflector::cast(const Vec3 &from, const Vec3 &way, float behind, float pixelSize, Hit &hit) const {
  const std::vector<TreeNode> &nodes = world.nodes.items;
  if (nodes.empty())
    return false;
  const auto flip = [](float v) { return 1 / (std::abs(v) < 1e-12f ? (v < 0 ? -1e-12f : 1e-12f) : v); };
  const Vec3 inverse(flip(way.x), flip(way.y), flip(way.z));
  float limit = 1e30f, bestB = 0, bestC = 0;
  uint32_t best = 0;
  const auto enter = [&](const TreeNode &node) {
    const float x0 = (node.low.x - from.x) * inverse.x, x1 = (node.high.x - from.x) * inverse.x;
    const float y0 = (node.low.y - from.y) * inverse.y, y1 = (node.high.y - from.y) * inverse.y;
    const float z0 = (node.low.z - from.z) * inverse.z, z1 = (node.high.z - from.z) * inverse.z;
    const float into = (std::max)({(std::min)(x0, x1), (std::min)(y0, y1), (std::min)(z0, z1), 0.0f});
    const float outOf = (std::min)({(std::max)(x0, x1), (std::max)(y0, y1), (std::max)(z0, z1)}) * 1.000001f;
    return into <= outOf && into < limit ? into : 1e30f;
  };
  struct Waiting {
    uint32_t node;
    float distance;
  } stack[64];
  int waiting = 0;
  if (world.extraRoot > 0) // cây nhỏ của những vật mới thêm
    stack[waiting++] = {world.extraRoot, enter(nodes[world.extraRoot])};
  stack[waiting++] = {0, enter(nodes[0])};
  while (waiting > 0) {
    const Waiting next = stack[--waiting];
    if (next.distance >= limit)
      continue;
    const TreeNode &node = nodes[next.node];
    if (node.count == 0) {
      Waiting closer{node.first, enter(nodes[node.first])}, further{node.first + 1, enter(nodes[node.first + 1])};
      if (further.distance < closer.distance)
        std::swap(closer, further);
      if (further.distance < limit && waiting < 62)
        stack[waiting++] = further;
      if (closer.distance < limit)
        stack[waiting++] = closer;
      continue;
    }
    for (uint32_t i = node.first; i < node.first + node.count; i++) {
      const GpuFacet &facet = world.facets.items[i];
      const Vec3 ab = vec(facet.ab), ac = vec(facet.ac), p = way * ac;
      const float facing = Vec3::multi(ab, p);
      if (std::abs(facing) < 1e-12f)
        continue;
      const Vec3 d = from - vec(facet.a);
      const float b = Vec3::multi(d, p) / facing;
      if (b < 0 || b > 1)
        continue;
      const Vec3 q = d * ab;
      const float c = Vec3::multi(way, q) / facing;
      if (c < 0 || b + c > 1)
        continue;
      const float t = Vec3::multi(ac, q) / facing;
      if (t <= 1e-4f || t >= limit)
        continue;
      const GpuLook &look = world.looks.items[facet.owner];
      if (facing < 0 || (look.flags & 2))
        continue; // mặt sau, hay vật đang ẩn
      const int image = imageOf(look.image, facet.image);
      Vec3 ignored;
      if (image >= 0 && world.images.items[image].kind == 1 && texelAt(image, look.repeat, i, b, c, 0, ignored) < 128)
        continue; // lọt qua lỗ thủng
      limit = t;
      best = i;
      bestB = b;
      bestC = c;
    }
  }
  if (limit >= 1e30f)
    return false;

  const GpuFacet &facet = world.facets.items[best];
  const GpuLook &look = world.looks.items[facet.owner];
  hit.distance = limit;
  hit.position = from + way * limit;
  hit.normal = (vec(facet.ab) * vec(facet.ac)).normalize();
  if (look.flags & 1) {
    const GpuDetail &d = world.details.items[best];
    hit.normal = (vec(d.n0) * (1 - bestB - bestC) + vec(d.n1) * bestB + vec(d.n2) * bestC).normalize();
  }
  Vec3 color = vec(look.color);
  if (look.flags & 4) {
    const Vec3 own(static_cast<float>(facet.color & 255), static_cast<float>(facet.color >> 8 & 255), static_cast<float>(facet.color >> 16 & 255));
    color = look.flags & 8 ? Vec3(own.x * color.x, own.y * color.y, own.z * color.z) * (1 / 255.0f) : own;
  }
  hit.color = LightMath::linearOf({static_cast<uint8_t>(color.x), static_cast<uint8_t>(color.y), static_cast<uint8_t>(color.z)});
  hit.clear = look.refraction > 0;
  if (const int image = imageOf(look.image, facet.image); image >= 0) {
    Vec3 texel;
    const GpuDetail &d = world.details.items[best];
    const Vec3 across = vec(facet.ab) * vec(facet.ac);
    const float area = (std::max)(1e-9f, std::sqrt(Vec3::multi(across, across)));
    const float onImage = std::abs((d.u1 - d.u0) * (d.v2 - d.v0) - (d.v1 - d.v0) * (d.u2 - d.u0));
    const float slant = (std::max)(0.05f, std::abs(Vec3::multi(way, across)) / area);
    const float covered = world.images.items[image].side * look.repeat * std::sqrt(onImage / area) * pixelSize * (behind + limit) / std::sqrt(slant);
    texelAt(image, look.repeat, best, bestB, bestC, std::ilogb((std::max)(1.0f, covered * 1.414f)), texel);
    hit.color = Vec3(hit.color.x * texel.x, hit.color.y * texel.y, hit.color.z * texel.z);
    hit.clear = hit.clear || world.images.items[image].kind == 2;
  }
  hit.gloss = look.gloss;
  hit.glow = look.glow;
  return true;
}

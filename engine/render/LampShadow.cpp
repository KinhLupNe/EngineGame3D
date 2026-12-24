#include "engine/render/LampShadow.h"
#include "engine/render/Culling.h"
#include "engine/render/Rasterization.h"
#include <algorithm>
#include <cmath>

static const float NEAREST = 0.03f; // gần đèn hơn mức này thì không tính, ví dụ vỏ bóng đèn

void LampShadow::begin(const PointLight &lamp, bool keepTriangles) {
  this->lamp = &lamp;
  sides.clear();
  const auto addSide = [&](const Vec3 &forward) {
    const Vec3 helper = std::abs(forward.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
    const Vec3 right = (forward * helper).normalize();
    sides.push_back({right, right * forward, forward});
  };
  const float cone = lamp.getConeAngle();
  if (cone > 0 && cone < 1.2f) {
    size = 256;
    reach = std::tan(cone) * 1.03f;
    addSide(lamp.getAim());
  } else {
    size = 128;
    reach = 1.03f; // rộng hơn 90 độ một chút để chỗ giáp hai mặt không bị hở
    for (const Vec3 &forward : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0),
                                Vec3(0, 0, 1), Vec3(0, 0, -1)})
      addSide(forward);
  }
  closeness.assign(sides.size() * size * size, 0.0f);
  triangles.resize(keepTriangles ? closeness.size() : 0);
}

bool LampShadow::sees(int side, const Vec3 &center, float radius) const {
  const Side &s = sides[side];
  const Vec3 d = center - lamp->getPosition();
  const float ahead = Vec3::multi(d, s.forward);
  if (ahead + radius < NEAREST)
    return false;
  // khoảng cách tới mặt bên của khung nhìn, âm là nằm ngoài
  const float limit = -radius * std::sqrt(1 + reach * reach);
  return ahead * reach - std::abs(Vec3::multi(d, s.right)) >= limit &&
         ahead * reach - std::abs(Vec3::multi(d, s.up)) >= limit;
}

void LampShadow::addTriangle(int side, const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                             const Texture *texture, const Vec2 *uv) {
  const Vec3 &origin = lamp->getPosition();
  const Vec3 p[3] = {a - origin, b - origin, c - origin};
  const Vec3 across = (p[1] - p[0]) * (p[2] - p[1]);
  const float facing = Vec3::multi(across, p[0]);
  if (facing >= 0)
    return; // quay lưng với đèn, mặt trước của vật đã che rồi
  const float far = lamp->getRadius();
  if (facing * facing > far * far * Vec3::multi(across, across))
    return; // cả mặt phẳng đã xa hơn tầm đèn

  const Side &s = sides[side];
  Vec4 corners[3];
  bool past[5] = {true, true, true, true, true}; // cả ba góc cùng nằm ngoài một mép thì khỏi cắt gọt
  for (int i = 0; i < 3; i++) {
    const float w = Vec3::multi(s.forward, p[i]);
    const float x = Vec3::multi(s.right, p[i]) / reach, y = Vec3::multi(s.up, p[i]) / reach;
    corners[i] = Vec4(x, y, w - 2 * NEAREST, w);
    past[0] = past[0] && x > w;
    past[1] = past[1] && -x > w;
    past[2] = past[2] && y > w;
    past[3] = past[3] && -y > w;
    past[4] = past[4] && w > far;
  }
  if (past[0] || past[1] || past[2] || past[3] || past[4])
    return;
  ClipPolygon polygon(corners[0], corners[1], corners[2]);
  if (!clipPolygon(polygon))
    return;

  ScreenPoint points[ClipPolygon::MAX_VERTICES];
  for (int i = 0; i < polygon.count; i++) {
    const Vec4 &v = polygon.vertices[i].position;
    points[i] = {(v.x / v.w + 1) / 2 * size - 0.5f, (v.y / v.w + 1) / 2 * size - 0.5f, 1 / v.w};
  }
  const size_t start = static_cast<size_t>(side) * size * size;
  for (int i = 1; i + 1 < polygon.count; i++)
    rasterizeTriangle(points[0], points[i], points[i + 1], size, size,
                      [&](int x, int y, float close, float wq, float wr) {
                        const size_t cell = start + static_cast<size_t>(y) * size + x;
                        if (close <= closeness[cell])
                          return;
                        if (texture) {
                          const ClipVertex &v0 = polygon.vertices[0], &v1 = polygon.vertices[i],
                                           &v2 = polygon.vertices[i + 1];
                          const float k0 = (1 - wq - wr) * points[0].z / close;
                          const float k1 = wq * points[i].z / close;
                          const float k2 = wr * points[i + 1].z / close;
                          const float bb = v0.b * k0 + v1.b * k1 + v2.b * k2;
                          const float cc = v0.c * k0 + v1.c * k1 + v2.c * k2;
                          const float u = uv[0].x + (uv[1].x - uv[0].x) * bb + (uv[2].x - uv[0].x) * cc;
                          const float v = uv[0].y + (uv[1].y - uv[0].y) * bb + (uv[2].y - uv[0].y) * cc;
                          if (texture->sample(u, v).alpha < 128)
                            return;
                        }
                        closeness[cell] = close;
                        if (!triangles.empty())
                          triangles[cell] = triangle;
                      });
}

const LampShadow::Side &LampShadow::sideOf(const Vec3 &d, int &index) const {
  index = 0;
  if (sides.size() > 1) {
    const float x = std::abs(d.x), y = std::abs(d.y), z = std::abs(d.z);
    index = x >= y && x >= z ? (d.x > 0 ? 0 : 1) : y >= z ? (d.y > 0 ? 2 : 3) : (d.z > 0 ? 4 : 5);
  }
  return sides[index];
}

bool LampShadow::isLit(const Vec3 &world) const {
  const Vec3 d = world - lamp->getPosition();
  int index;
  const Side &side = sideOf(d, index);
  const float w = Vec3::multi(side.forward, d);
  if (w <= NEAREST)
    return sides.size() > 1;
  const int x = static_cast<int>((Vec3::multi(side.right, d) / reach / w + 1) / 2 * size);
  const int y = static_cast<int>((Vec3::multi(side.up, d) / reach / w + 1) / 2 * size);
  const size_t cell = static_cast<size_t>(std::clamp(y, 0, size - 1)) * size + std::clamp(x, 0, size - 1);
  return closeness[static_cast<size_t>(index) * size * size + cell] <= 1 / w;
}

float LampShadow::lightAt(const Vec3 &world, const Vec3 &normal) const {
  const Vec3 straight = world - lamp->getPosition();
  int index;
  // nhích ra khỏi mặt, càng xa đèn thì mỗi ô càng to nên phải nhích nhiều hơn
  const float away = Vec3::multi(sideOf(straight, index).forward, straight);
  const Vec3 d = straight + normal * (3 * reach * (std::max)(away, NEAREST) / size);
  const Side &side = sideOf(d, index);
  const float w = Vec3::multi(side.forward, d);
  if (w <= NEAREST)
    return sides.size() > 1 ? 1.0f : 0.0f; // sau lưng đèn nón thì không có ánh sáng

  const float px = (Vec3::multi(side.right, d) / reach / w + 1) / 2 * size - 0.5f;
  const float py = (Vec3::multi(side.up, d) / reach / w + 1) / 2 * size - 0.5f;
  const int x = std::clamp(static_cast<int>(std::floor(px)), 0, size - 2);
  const int y = std::clamp(static_cast<int>(std::floor(py)), 0, size - 2);
  const float fx = std::clamp(px - x, 0.0f, 1.0f), fy = std::clamp(py - y, 0.0f, 1.0f);
  const float limit = 1 / w * 1.005f;
  const float *row = &closeness[static_cast<size_t>(index) * size * size + static_cast<size_t>(y) * size + x];
  const auto lit = [&](float close) { return close <= limit ? 1.0f : 0.0f; };
  const float low = lit(row[0]) * (1 - fx) + lit(row[1]) * fx;
  const float high = lit(row[size]) * (1 - fx) + lit(row[size + 1]) * fx;
  return low * (1 - fy) + high * fy;
}

void LampShadow::collectPatches(std::vector<LitPatch> &out) const {
  const int perSide = sides.size() > 1 ? 6 : 12;
  const int stride = size / perSide;
  for (size_t index = 0; index < sides.size(); index++) {
    const Side &side = sides[index];
    for (int y = stride / 2; y < size; y += stride)
      for (int x = stride / 2; x < size; x += stride) {
        const size_t cell = index * size * size + static_cast<size_t>(y) * size + x;
        if (closeness[cell] <= 0)
          continue;
        const float across = ((x + 0.5f) * 2 / size - 1) * reach;
        const float along = ((y + 0.5f) * 2 / size - 1) * reach;
        const Vec3 ray = side.forward + side.right * across + side.up * along;
        const float w = 1 / closeness[cell];
        const Vec3 position = lamp->getPosition() + ray * w;
        // Phần diện tích vuông góc với tia sáng mà ô này nhìn thấy
        const float cellSize = 2 * reach * stride / size * w;
        const float area = cellSize * cellSize / std::sqrt(Vec3::multi(ray, ray));
        const Vec3 radiance = lamp->getRadiance(position);
        if (radiance.x + radiance.y + radiance.z > 0.002f)
          out.push_back({position, triangles[cell], radiance * area, area});
      }
  }
}

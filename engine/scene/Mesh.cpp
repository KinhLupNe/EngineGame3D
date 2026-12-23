#include "engine/scene/Mesh.h"
#include "engine/scene/Vertex.h"
#include <cmath>

Mesh::Mesh() = default;
Mesh Mesh::createTriangle(Vec3 a, Vec3 b, Vec3 c) {
  Mesh m;
  m.vertices = {Vertex(a, Vec3(0, 0, 0)), Vertex(b, Vec3(0, 0, 0)),
                Vertex(c, Vec3(0, 0, 0))};
  m.indices = {0, 1, 2};
  return m;
}

Mesh Mesh::createCube(float const &w, float const &h, float const &l) {
  Mesh m;
  Vec3 t[8] = {{-w / 2, -h / 2, -l / 2}, {w / 2, -h / 2, -l / 2},

               {w / 2, -h / 2, l / 2},   {-w / 2, -h / 2, l / 2},
               {-w / 2, h / 2, -l / 2},  {w / 2, h / 2, -l / 2},

               {w / 2, h / 2, l / 2},    {-w / 2, h / 2, l / 2}};

  for (int i = 0; i < 8; i++) {
    m.vertices.push_back(Vertex(t[i], Vec3(0, 0, 0)));
  }
  m.indices = {0, 1, 2, 0, 2, 3, 0, 3, 7, 0, 7, 4, 0, 4, 5, 0, 5, 1,
               6, 4, 7, 6, 5, 4, 6, 7, 3, 6, 3, 2, 6, 2, 1, 6, 1, 5};
  return m;
}

Mesh Mesh::createBox(const Vec3 &size, float tile) {
  Mesh m;
  // mỗi mặt: hướng ra ngoài, hướng sang phải và hướng lên trên khi nhìn từ ngoài vào
  const Vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
  const Vec3 sides[6][3] = {{Z, X, Y},      {Z * -1, X * -1, Y}, {X, Z * -1, Y},
                            {X * -1, Z, Y}, {Y, X, Z * -1},      {Y * -1, X, Z}};
  const auto along = [&](const Vec3 &axis) {
    return std::abs(axis.x) * size.x + std::abs(axis.y) * size.y + std::abs(axis.z) * size.z;
  };
  for (const auto &[out, right, up] : sides) {
    const float width = along(right), height = along(up);
    const Vec3 center = out * (along(out) / 2), r = right * (width / 2), u = up * (height / 2);
    const uint32_t first = static_cast<uint32_t>(m.vertices.size());
    for (const Vec3 &p : {center - r - u, center + r - u, center + r + u, center - r + u})
      m.vertices.emplace_back(p, out);
    m.indices.insert(m.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    const float a = tile > 0 ? width / tile : 1, b = tile > 0 ? height / tile : 1;
    m.cornerUVs.insert(m.cornerUVs.end(), {{0, 0}, {a, 0}, {a, b}, {0, 0}, {a, b}, {0, b}});
  }
  return m;
}

Mesh Mesh::createQuad(float width, float height) {
  Mesh m;
  const float w = width / 2, h = height / 2;
  for (const Vec3 &p : {Vec3(-w, -h, 0), Vec3(w, -h, 0), Vec3(w, h, 0), Vec3(-w, h, 0)})
    m.vertices.emplace_back(p, Vec3(0, 0, 1));
  m.indices = {0, 1, 2, 0, 2, 3};
  m.cornerUVs = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  return m;
}

static const float PI = 3.14159265f;

Mesh Mesh::createSphere(float radius, int segments) {
  Mesh m;
  m.smooth = true;
  const int rings = segments / 2; // chia theo chiều dọc, từ cực dưới lên cực trên
  // mỗi cực chỉ có một đỉnh, các vòng ở giữa mỗi vòng có segments đỉnh
  const auto add = [&](const Vec3 &normal) { m.vertices.emplace_back(normal * radius, normal); };
  add(Vec3(0, -1, 0));
  for (int ring = 1; ring < rings; ring++) {
    const float angle = PI * ring / rings;
    for (int i = 0; i < segments; i++) {
      const float turn = 2 * PI * i / segments;
      add(Vec3(std::sin(angle) * std::cos(turn), -std::cos(angle), std::sin(angle) * std::sin(turn)));
    }
  }
  add(Vec3(0, 1, 0));

  const uint32_t top = static_cast<uint32_t>(m.vertices.size()) - 1;
  const auto at = [&](int ring, int i) {
    if (ring == 0)
      return uint32_t{0};
    if (ring == rings)
      return top;
    return static_cast<uint32_t>(1 + (ring - 1) * segments + i % segments);
  };
  for (int ring = 0; ring < rings; ring++)
    for (int i = 0; i < segments; i++) {
      const uint32_t a = at(ring, i), b = at(ring, i + 1);
      const uint32_t c = at(ring + 1, i + 1), d = at(ring + 1, i);
      // ảnh quấn quanh như bản đồ thế giới, u giảm dần để chữ không bị ngược
      const float left = 1 - static_cast<float>(i) / segments;
      const float right = 1 - static_cast<float>(i + 1) / segments;
      const float low = static_cast<float>(ring) / rings, high = static_cast<float>(ring + 1) / rings;
      if (ring < rings - 1) { // sát cực trên, hai đỉnh c và d trùng nhau
        m.indices.insert(m.indices.end(), {a, d, c});
        m.cornerUVs.insert(m.cornerUVs.end(), {{left, low}, {left, high}, {right, high}});
      }
      if (ring > 0) { // sát cực dưới, hai đỉnh a và b trùng nhau
        m.indices.insert(m.indices.end(), {a, c, b});
        m.cornerUVs.insert(m.cornerUVs.end(), {{left, low}, {right, high}, {right, low}});
      }
    }
  return m;
}

Mesh Mesh::createCylinder(float radius, float height, int segments) {
  Mesh m;
  m.smooth = true;
  // Thân và nắp có đỉnh riêng dù cùng vị trí: thân thì cong, còn nắp phẳng và mép sắc.
  // Mỗi đoạn có 4 đỉnh: thân dưới, thân trên, nắp dưới, nắp trên.
  for (int i = 0; i < segments; i++) {
    const float turn = 2 * PI * i / segments;
    const Vec3 side(std::cos(turn), 0, std::sin(turn));
    const Vec3 low = side * radius - Vec3(0, height / 2, 0), high = low + Vec3(0, height, 0);
    m.vertices.emplace_back(low, side);
    m.vertices.emplace_back(high, side);
    m.vertices.emplace_back(low, Vec3(0, -1, 0));
    m.vertices.emplace_back(high, Vec3(0, 1, 0));
  }
  const uint32_t bottom = static_cast<uint32_t>(m.vertices.size());
  m.vertices.emplace_back(Vec3(0, -height / 2, 0), Vec3(0, -1, 0));
  m.vertices.emplace_back(Vec3(0, height / 2, 0), Vec3(0, 1, 0));
  for (int i = 0; i < segments; i++) {
    const uint32_t a = 4 * i, b = 4 * ((i + 1) % segments);
    const float left = 1 - static_cast<float>(i) / segments;
    const float right = 1 - static_cast<float>(i + 1) / segments;
    // nắp: cắt một hình tròn ở giữa ảnh
    const auto onCap = [&](uint32_t vertex) {
      const Vec3 &p = m.vertices[vertex].positon;
      return Vec2(0.5f + p.x / radius / 2, 0.5f - p.z / radius / 2);
    };
    m.cornerUVs.insert(m.cornerUVs.end(), {{left, 0}, {left, 1}, {right, 1},
                                           {left, 0}, {right, 1}, {right, 0},
                                           onCap(bottom), onCap(a + 2), onCap(b + 2),
                                           onCap(bottom + 1), onCap(b + 3), onCap(a + 3)});
    m.indices.insert(m.indices.end(), {a, a + 1, b + 1, a, b + 1, b});         // thân
    m.indices.insert(m.indices.end(), {bottom, a + 2, b + 2});                 // nắp dưới
    m.indices.insert(m.indices.end(), {bottom + 1, b + 3, a + 3});             // nắp trên
  }
  return m;
}

Mesh::~Mesh() = default;

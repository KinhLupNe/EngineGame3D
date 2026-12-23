#ifndef MESH_H
#define MESH_H
#include "engine/render/Color.h"
#include "engine/scene/Vertex.h"
#include <unordered_map>
#include <vector>

class Mesh {
public:
  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;
  // màu từng tam giác, bỏ trống thì cả vật dùng Model::color
  std::vector<Color> triangleColors;

  static Mesh createTriangle(Vec3 a, Vec3 b, Vec3 c);

  // static Mesh createRectangle();
  static Mesh createCube(float const &w, float const &h, float const &l);

  Mesh();

  ~Mesh();

  //---------------------------

  std::unordered_map<Vec3, uint32_t> vertexMap;

  // Lấy index của một vị trí, thêm mới nếu chưa có
  uint32_t getVertexIndex(const Vec3 &pos) {
    auto it = vertexMap.find(pos);
    if (it != vertexMap.end()) {
      return it->second;
    } else {
      const auto newIndex = static_cast<uint32_t>(vertices.size());
      vertices.emplace_back(pos, Vec3(0, 0, 0));
      vertexMap[pos] = newIndex;
      return newIndex;
    }
  }

  // Thêm một quad với 4 đỉnh không lặp
  void addQuad(const Vec3 &pos, const Vec3 &normal, const Color &color) {
    triangleColors.insert(triangleColors.end(), 2, color);
    Vec3 du, dv;
    // Xác định hai cạnh vuông góc
    if (normal.x != 0) {
      du = Vec3{0, 1, 0};
      dv = Vec3{0, 0, 1};
    } else if (normal.y != 0) {
      du = Vec3{1, 0, 0};
      dv = Vec3{0, 0, 1};
    } else {
      du = Vec3{1, 0, 0};
      dv = Vec3{0, 1, 0};
    }

    // Lấy index (tự động thêm mới nếu cần) từ 4 đỉnh của quad
    uint32_t i0 = getVertexIndex(pos);
    uint32_t i1 = getVertexIndex(pos + du);
    uint32_t i2 = getVertexIndex(pos + du + dv);
    uint32_t i3 = getVertexIndex(pos + dv);

    // Tạo hai tam giác
    // Tính hướng mặt sinh ra bởi du × dv
    Vec3 faceDir = du * dv;
    // Nếu faceDir cùng hướng với normal thì dùng winding (i0,i1,i2), ngược lại đảo ngược
    if (Vec3::multi(faceDir, normal) > 0.0f) {
      // Tam giác (p0,p1,p2) và (p0,p2,p3)
      indices.insert(indices.end(), {
                       i0, i1, i2,
                       i0, i2, i3
                     });
    } else {
      // Đảo winding: (p0,p2,p1) và (p0,p3,p2)
      indices.insert(indices.end(), {
                       i0, i2, i1,
                       i0, i3, i2
                     });
    }
  }
};
#endif

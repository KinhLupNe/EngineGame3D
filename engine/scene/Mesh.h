#ifndef MESH_H
#define MESH_H
#include "engine/render/Color.h"
#include "engine/render/Texture.h"
#include "engine/scene/Vertex.h"
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

class Mesh {
public:
  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;
  // màu từng tam giác, bỏ trống thì cả vật dùng Model::color
  std::vector<Color> triangleColors;
  // độ thoáng ở từng góc tam giác, khớp thứ tự với indices, bỏ trống thì coi như thoáng hết
  std::vector<float> cornerOcclusion;

  // Bộ ảnh dán lên lưới, nhiều lưới dùng chung được. Bỏ trống thì chỉ có màu trơn.
  // Màu cuối cùng = màu ảnh nhân màu tam giác, nên muốn giữ nguyên màu ảnh thì để màu trắng.
  std::shared_ptr<const std::vector<Texture>> textures;
  std::vector<uint16_t> triangleTextures; // ảnh nào cho từng tam giác, bỏ trống thì ảnh số 0
  std::vector<Vec2> cornerUVs;            // tọa độ trên ảnh, khớp thứ tự với indices

  // lặp ảnh nhiều lần hơn, để hoa văn không bị kéo to theo vật
  void repeatTexture(float timesU, float timesV) {
    for (Vec2 &uv : cornerUVs)
      uv = Vec2(uv.x * timesU, uv.y * timesV);
  }

  // Mặt cong: sáng tối chuyển mượt theo pháp tuyến của các đỉnh.
  // Tắt thì mỗi tam giác là một mặt phẳng, như khối vuông.
  bool smooth = false;

  static Mesh createTriangle(Vec3 a, Vec3 b, Vec3 c);

  // static Mesh createRectangle();
  static Mesh createCube(float const &w, float const &h, float const &l);

  // segments: chia vòng tròn thành mấy đoạn, càng nhiều càng tròn mà càng tốn tam giác
  static Mesh createSphere(float radius, int segments = 24);

  // hình trụ đứng, tâm ở giữa, có nắp hai đầu
  static Mesh createCylinder(float radius, float height, int segments = 24);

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

  // Thêm một quad với 4 đỉnh không lặp.
  // open: độ thoáng ở 4 góc, theo thứ tự pos, pos + du, pos + du + dv, pos + dv
  void addQuad(const Vec3 &pos, const Vec3 &normal, const Color &color,
               const std::array<float, 4> &open = {1, 1, 1, 1}) {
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
    const uint32_t corner[4] = {getVertexIndex(pos), getVertexIndex(pos + du),
                                getVertexIndex(pos + du + dv), getVertexIndex(pos + dv)};

    // Ảnh luôn đứng thẳng và không bị soi gương khi nhìn từ ngoài vào
    const auto uvOf = [&](int i) {
      const float d = i == 1 || i == 2 ? 1.0f : 0.0f; // đã đi theo du chưa
      const float e = i >= 2 ? 1.0f : 0.0f;           // đã đi theo dv chưa
      if (normal.x != 0)
        return Vec2(normal.x > 0 ? 1 - e : e, d);
      if (normal.y != 0)
        return Vec2(d, normal.y > 0 ? 1 - e : e);
      return Vec2(normal.z > 0 ? d : 1 - d, e);
    };

    // Chia đôi theo đường chéo nối hai góc thoáng hơn, để vệt tối tròn đều ở mọi góc
    const int first = open[0] + open[2] >= open[1] + open[3] ? 0 : 1;
    int order[6] = {first, first + 1, first + 2, first, first + 2, (first + 3) % 4};
    // du x dv ngược hướng normal thì đảo chiều, để mặt trước quay ra ngoài
    if (Vec3::multi(du * dv, normal) < 0.0f) {
      std::swap(order[1], order[2]);
      std::swap(order[4], order[5]);
    }
    for (int i : order) {
      indices.push_back(corner[i]);
      cornerOcclusion.push_back(open[i]);
      cornerUVs.push_back(uvOf(i));
    }
  }
};
#endif

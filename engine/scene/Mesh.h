#ifndef MESH_H
#define MESH_H
#include "engine/render/Color.h"
#include "engine/render/Texture.h"
#include "engine/scene/Vertex.h"
#include <memory>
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

  // Hộp có dán ảnh. tile: một lần ảnh rộng bao nhiêu đơn vị, 0 là mỗi mặt đúng một ảnh.
  static Mesh createBox(const Vec3 &size, float tile = 0);

  // tấm phẳng đứng, tâm ở giữa, mặt trước quay về +z, ảnh phủ kín một lần
  static Mesh createQuad(float width, float height);

  static Mesh createCube(float const &w, float const &h, float const &l);

  // segments: chia vòng tròn thành mấy đoạn, càng nhiều càng tròn mà càng tốn tam giác
  static Mesh createSphere(float radius, int segments = 24);

  // hình trụ đứng, tâm ở giữa, có nắp hai đầu
  static Mesh createCylinder(float radius, float height, int segments = 24);

  Mesh();

  ~Mesh();
};
#endif

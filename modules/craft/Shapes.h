/**
 * @file Shapes.h
 * @brief Dựng hình và vẽ ảnh bằng code: cột, vòm, đá, pha lê, vòng, mặt nước, gạch, cẩm thạch
 * @detail Cho game muốn có cảnh mà không phải kèm file mô hình. Gộp nhiều khối vào một lưới thì vẽ
 * nhanh hơn để mỗi khối một Model.
 *   Builder wall;
 *   wall.tile = 2;
 *   wall.box(Vec3(0, 1, 0), Vec3(4, 2, 0.5f));
 *   model.mesh = wall.build(paintBricks({170, 160, 145}));
 */
#ifndef CRAFT_SHAPES_H
#define CRAFT_SHAPES_H
#include "engine/math/Quat.h"
#include "engine/scene/Mesh.h"
#include <algorithm>
#include <memory>

using Pictures = std::shared_ptr<const std::vector<Texture>>;

// số ngẫu nhiên lặp lại y hệt với cùng hạt giống, từ 0 tới 1
class Dice {
  uint32_t state;

public:
  explicit Dice(uint32_t seed = 1) : state(seed * 2654435761u | 1) {}

  float next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state >> 8) / 16777216.0f;
  }

  float between(float low, float high) { return low + (high - low) * next(); }
};

class Builder {
private:
  Mesh mesh;

  void corner(const Vec3 &place, const Vec3 &normal, float u, float v);

public:
  Color color{255, 255, 255}; // của những khối thêm từ giờ trở đi
  int picture = 0;            // ảnh thứ mấy trong bộ
  float tile = 2;             // một lần ảnh rộng bao nhiêu mét

  // bốn góc ngược chiều kim đồng hồ khi nhìn từ ngoài vào
  void quad(const Vec3 &a, const Vec3 &b, const Vec3 &c, const Vec3 &d);

  void triangle(const Vec3 &a, const Vec3 &b, const Vec3 &c);

  void box(const Vec3 &center, const Vec3 &size, const Quat &turn = {});

  // Ống đứng, đáy ở bottom, bán kính đổi dần từ low lên high. high = 0 là hình nón.
  void tube(const Vec3 &bottom, float low, float high, float height, int sides, const Quat &turn = {});

  // Nửa vòng tròn đá bắc từ a sang b. thick: bề dày của đá, deep: bề sâu.
  void arch(const Vec3 &a, const Vec3 &b, float thick, float deep, int pieces = 10);

  // tảng đá lởm chởm
  void rock(const Vec3 &center, const Vec3 &size, uint32_t seed, int sides = 9);

  std::shared_ptr<Mesh> build(const Pictures &pictures = nullptr, bool smooth = false);
};

// vòng nhẫn nằm trong mặt phẳng xy
std::shared_ptr<Mesh> makeRing(float radius, float thick, int around = 40, int sides = 8);

// Mặt gương cong hình đĩa, quay về +z. bulge: tâm nhô ra bao nhiêu, số âm là lõm vào.
std::shared_ptr<Mesh> makeDish(float radius, float bulge, int around = 32, int rings = 8);

// pha lê nhọn hai đầu, cao height
std::shared_ptr<Mesh> makeCrystal(float radius, float height, int sides = 6);

// Mặt nước gợn sóng. Sóng lặp lại sau mỗi repeat mét, nên dời model đi rồi quay về là thấy nước trôi.
std::shared_ptr<Mesh> makeWater(float size, int cells, float repeat, float height);

// size phải là lũy thừa của 2. colorAt(x, y) trả về Color.
template <typename Fn> Texture paintTexture(int size, Fn colorAt) {
  std::vector<Texel> texels;
  texels.reserve(static_cast<size_t>(size) * size);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      texels.push_back({colorAt(x, y)});
  return Texture(size, std::move(texels));
}

Texture paintBricks(const Color &color, uint32_t seed = 1); // tường xây
Texture paintSlabs(const Color &light, const Color &dark, uint32_t seed = 1); // sàn đá ô vuông có vân
Texture paintGround(const Color &color, uint32_t seed = 1); // đất, cỏ, cát
Texture paintPlanks(const Color &color, uint32_t seed = 1); // ván gỗ
Texture paintStripes(const Color &a, const Color &b);       // sọc chéo cảnh báo

inline Pictures onePicture(Texture picture) { return std::make_shared<const std::vector<Texture>>(1, std::move(picture)); }

inline Color shade(const Color &color, float level) {
  const auto part = [&](uint8_t v) { return static_cast<uint8_t>(std::clamp(v * level, 0.0f, 255.0f)); };
  return {part(color.r), part(color.g), part(color.b)};
}

inline float smoothStep(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

inline Vec3 blend(const Vec3 &a, const Vec3 &b, float t) { return a + (b - a) * t; }

inline float lengthOf(const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); }
#endif

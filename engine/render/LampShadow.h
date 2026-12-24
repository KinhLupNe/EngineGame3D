/**
 * @file LampShadow.h
 * @brief Bóng đổ của một ngọn đèn
 * @detail Nhìn cảnh từ vị trí đèn: đèn tỏa mọi hướng thì nhìn sáu mặt của một khối vuông,
 * đèn nón thì chỉ cần một mặt. Mỗi ô ghi lại vật gần đèn nhất.
 */
#ifndef LAMP_SHADOW_H
#define LAMP_SHADOW_H
#include "engine/render/LitPatch.h"
#include "engine/render/PointLight.h"
#include "engine/render/Texture.h"
#include <vector>

class LampShadow {
private:
  struct Side {
    Vec3 right, up, forward;
  };

  const PointLight *lamp = nullptr;
  std::vector<Side> sides;
  int size = 0;
  float reach = 1; // tang của nửa góc nhìn
  // 1 / khoảng cách, vì nó thay đổi đều trên màn hình. 0 là không có gì.
  std::vector<float> closeness;
  std::vector<uint32_t> triangles;

  const Side &sideOf(const Vec3 &fromLamp, int &index) const;

public:
  // bắt đầu một khung mới cho đèn này
  void begin(const PointLight &lamp, bool keepTriangles);

  // Dấu vân tay của mọi thứ làm nên bóng này: đèn đứng đâu, quanh nó có gì. Khung sau vẫn y như vậy thì
  // dùng lại bóng cũ. 0 là chưa có gì.
  uint64_t signature = 0;

  int getSideCount() const { return static_cast<int>(sides.size()); }

  // mặt này có thể nhìn thấy vật nằm trong quả cầu không
  bool sees(int side, const Vec3 &center, float radius) const;

  // Thêm một tam giác chắn sáng vào một mặt, tọa độ thế giới. texture khác nullptr thì sáng lọt
  // qua lỗ thủng. Các mặt khác nhau thì nhiều luồng làm cùng lúc được.
  void addTriangle(int side, const Vec3 &a, const Vec3 &b, const Vec3 &c, uint32_t triangle,
                   const Texture *texture, const Vec2 *uv);

  // phần ánh đèn tới được điểm này: 0 là trong bóng, 1 là được chiếu trọn
  float lightAt(const Vec3 &world, const Vec3 &normal) const;

  // như lightAt nhưng thô và nhanh, cho những điểm lơ lửng trong không khí
  bool isLit(const Vec3 &world) const;

  // các mảnh đang được đèn chiếu
  void collectPatches(std::vector<LitPatch> &out) const;
};
#endif

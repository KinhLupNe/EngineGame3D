/**
 * @file BounceLight.h
 * @brief Ánh sáng hắt: tường đỏ có nắng làm sàn bên cạnh ửng đỏ, trong bóng không tối đều một màu
 * @detail Rải các điểm đo thành lưới quanh camera. Mỗi điểm đo cộng ánh sáng từ mọi mảnh đang
 * được chiếu sáng, nhớ riêng theo sáu hướng. Lúc tô màu thì pha giá trị của tám điểm gần nhất.
 */
#ifndef BOUNCE_LIGHT_H
#define BOUNCE_LIGHT_H
#include "engine/math/Math.h"
#include <functional>
#include <vector>

class BounceLight {
public:
  // một mảnh bề mặt đang hắt sáng
  struct Source {
    Vec3 position, normal;
    Vec3 power; // ánh sáng hắt ra, đã nhân màu bề mặt
    float area;
    float open = 0; // chỗ đó thấy bao nhiêu phần trời
  };

private:
  // sáng nhận được khi quay mặt về +x, -x, +y, -y, +z, -z
  struct Probe {
    Vec3 side[6];
  };

  static const int WIDTH = 18, HEIGHT = 10;
  static constexpr float SPACING = 1.5f;

  std::vector<Probe> probes, fresh;
  int originX = 0, originY = 0, originZ = 0; // góc của lưới, tính bằng số ô trong thế giới

  static int indexOf(int x, int y, int z) { return (z * HEIGHT + y) * WIDTH + x; }

public:
  // center: chỗ cần đẹp nhất, thường là phía trước camera
  // openAt: một điểm thấy bao nhiêu phần trời. Dùng để đoán: sân nắng ngoài trời không hắt được vào
  // căn phòng không thấy tí trời nào.
  void update(const std::vector<Source> &sources, const Vec3 &center, const std::function<float(const Vec3 &)> &openAt);

  // ánh sáng hắt tới một điểm có mặt quay về normal
  Vec3 at(const Vec3 &position, const Vec3 &normal) const;
};
#endif

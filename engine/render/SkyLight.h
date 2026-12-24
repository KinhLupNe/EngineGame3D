/**
 * @file SkyLight.h
 * @brief Chỗ này nhìn thấy bao nhiêu phần bầu trời: ngoài đồng là 1, trong phòng kín là 0
 * @detail Vẽ bóng từ mười sáu hướng rải khắp vòm trời, mỗi hướng một bản đồ bóng nhỏ. Một điểm bị che ở
 * bao nhiêu hướng thì mất bấy nhiêu ánh sáng nền. Nhờ vậy hầm thì tối, gầm bàn và góc kẹt sẫm lại. Mỗi
 * khung hình chỉ vẽ lại một hướng nên nhẹ, vật di chuyển thì chừng một phần tư giây sau mới theo kịp.
 */
#ifndef SKY_LIGHT_H
#define SKY_LIGHT_H
#include "engine/render/ShadowMap.h"
#include <vector>

class SkyLight {
public:
  static const int WAYS = 16;

private:
  static const int SIZE = 256;
  static constexpr float RADIUS = 28;

  std::vector<ShadowMap> maps;
  Vec3 ways[WAYS];
  Vec3 centers[WAYS];
  bool ready[WAYS] = {};
  int next = 0;

public:
  SkyLight();

  // Những hướng cần vẽ lại trong khung này. Mới vào màn hay nhảy đi xa thì là tất cả.
  std::vector<int> begin(const Vec3 &center);

  ShadowMap &getMap(int way) { return maps[way]; }

  // phần trời mà một mặt quay về normal nhìn thấy, mép mịn
  float seenFrom(const Vec3 &position, const Vec3 &normal) const;

  // như trên nhưng thô và nhanh, cho điểm lơ lửng, không tính hướng mặt
  float seenAt(const Vec3 &position) const;
};
#endif

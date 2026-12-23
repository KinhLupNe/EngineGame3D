/**
 * @file ShadowMap.h
 * @brief Bóng đổ của mặt trời
 * @detail Vẽ cảnh một lần từ phía mặt trời, chỉ ghi lại độ sâu. Sau đó điểm nào nằm
 * sau thứ mặt trời nhìn thấy thì điểm đó ở trong bóng.
 */
#ifndef SHADOW_MAP_H
#define SHADOW_MAP_H
#include "engine/math/Math.h"
#include "engine/render/Texture.h"
#include "engine/scene/Vertex.h"
#include <vector>

class ShadowMap {
private:
  int size;
  float radius;
  std::vector<float> depths;

  // hệ trục nhìn từ mặt trời
  Vec3 right, up, toSun;
  float texel = 1; // một ô của bản đồ bóng rộng bao nhiêu trong thế giới
  float left = 0, bottom = 0;

public:
  // size: số ô mỗi chiều. radius: bóng đổ có trong bán kính này quanh tâm.
  ShadowMap(int size, float radius);

  // bắt đầu một khung mới, toSun là hướng đi tới mặt trời
  void begin(const Vec3 &toSun, const Vec3 &center);

  ScreenPoint project(const Vec3 &world) const;

  // thêm một tam giác chắn nắng, các đỉnh đã qua project()
  void addTriangle(const ScreenPoint &a, const ScreenPoint &b, const ScreenPoint &c);

  // như trên nhưng nắng lọt qua chỗ thủng trên ảnh
  void addTriangle(const ScreenPoint &a, const ScreenPoint &b, const ScreenPoint &c,
                   const Texture &texture, const Vec2 *uv);

  // phần nắng tới được điểm này: 0 là trong bóng, 1 là ngoài nắng
  float lightAt(const Vec3 &world, const Vec3 &normal) const;

  float getRadius() const { return radius; }
};
#endif

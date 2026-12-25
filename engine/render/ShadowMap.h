/**
 * @file ShadowMap.h
 * @brief Bóng đổ của mặt trời
 * @detail Vẽ cảnh một lần từ phía mặt trời, chỉ ghi lại độ sâu. Sau đó điểm nào nằm
 * sau thứ mặt trời nhìn thấy thì điểm đó ở trong bóng.
 */
#ifndef SHADOW_MAP_H
#define SHADOW_MAP_H
#include "engine/math/Math.h"
#include "engine/render/LitPatch.h"
#include "engine/render/Rasterization.h"
#include "engine/render/Texture.h"
#include "engine/scene/Vertex.h"
#include <vector>

class ShadowMap {
private:
  int size;
  float radius;
  std::vector<float> depths;
  std::vector<uint32_t> triangles; // tam giác nằm ở mỗi ô, chỉ ghi khi cần ánh sáng hắt

  // hệ trục nhìn từ mặt trời
  Vec3 right, up, toSun;
  float texel = 1; // một ô của bản đồ bóng rộng bao nhiêu trong thế giới
  float left = 0, bottom = 0;

public:
  // size: số ô mỗi chiều. radius: bóng đổ có trong bán kính này quanh tâm.
  ShadowMap(int size, float radius);

  // bắt đầu một khung mới, toSun là hướng đi tới mặt trời
  // keepTriangles: nhớ cả tam giác, để gọi collectPatches
  void begin(const Vec3 &toSun, const Vec3 &center, bool keepTriangles = false);

  // như begin nhưng chỉ đặt lại khung nhìn, hình cũ để nguyên. Sau đó phải clear hoặc copyFrom.
  void aim(const Vec3 &toSun, const Vec3 &center, bool keepTriangles = false);

  void clear();

  void clear(const Tile &area);

  // Dời khung nhìn cho trùng với other, hình bên trong trượt theo. Trả về những dải vừa lộ ra, đã xóa trống.
  // Hướng nắng hay cỡ khác nhau thì xóa hết.
  std::vector<Tile> follow(const ShadowMap &other);

  void copyFrom(const ShadowMap &other);

  // quả cầu này nằm trong khoảng nào của bản đồ
  Tile tileOf(const Vec3 &center, float radius) const;

  const Vec3 &getToSun() const { return toSun; }

  ScreenPoint project(const Vec3 &world) const;

  // Thêm một tam giác chắn nắng, các đỉnh đã qua project(). texture khác nullptr thì nắng lọt
  // qua chỗ thủng trên ảnh. Chỉ ghi phần nằm trong tile, nên nhiều luồng gọi cùng lúc được, miễn
  // là mỗi luồng một ô.
  void addTriangle(const ScreenPoint &a, const ScreenPoint &b, const ScreenPoint &c,
                   uint32_t triangle, const Texture *texture, const Vec2 *uv, const Tile &tile);

  int getSize() const { return size; }

  // quả cầu này có thể đổ bóng vào vùng đang xét không
  bool reaches(const Vec3 &center, float radius) const;

  // phần nắng tới được điểm này: 0 là trong bóng, 1 là ngoài nắng
  float lightAt(const Vec3 &world, const Vec3 &normal) const;

  // như lightAt nhưng thô và nhanh, cho những điểm lơ lửng trong không khí
  bool isLit(const Vec3 &world) const;

  // các mảnh đang có nắng, rải đều
  void collectPatches(const Vec3 &sunlight, std::vector<LitPatch> &out) const;

  float getRadius() const { return radius; }
};
#endif

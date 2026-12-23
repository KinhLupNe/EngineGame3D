/**
 * @file Decal.h
 * @brief Vết dán: chiếu một ảnh lên bề mặt có sẵn, như vết đạn, vết cháy, vũng nước, biển chỉ đường
 * @detail Vết là một cái hộp. Chỗ nào của cảnh nằm trong hộp thì được tô ảnh, nên dán lên mặt cong,
 * góc tường, nhiều vật một lúc đều được. Ảnh chiếu từ trên xuống theo trục y của hộp.
 *   Decal &hole = holes.emplace_back(texture);
 *   hole.put(hit->point, hit->normal, 0.3f);
 *   scene.addDecal(&hole);
 */
#ifndef DECAL_H
#define DECAL_H
#include "engine/render/Texture.h"
#include "engine/scene/Model.h"

class Decal : public Listed<Decal> {
public:
  // Chỗ đứng, hướng và độ lớn của hộp. Gắn vào vật khác thì vết đi theo vật đó:
  //   hole.box.attachTo(door);
  Model box;
  std::shared_ptr<const std::vector<Texture>> texture; // chỗ trong suốt của ảnh thì không tô
  Color color{255, 255, 255};                          // nhân với màu của ảnh
  float alpha = 1;                                     // mờ dần rồi gỡ đi thì vết biến mất êm

  Decal() = default;

  explicit Decal(std::shared_ptr<const std::vector<Texture>> texture) : texture(std::move(texture)) {}

  // Dán vào điểm này của một mặt hướng ra phía normal. turn: xoay ảnh quanh normal (radian).
  // depth: hộp dày bao nhiêu, mặt lồi lõm nhiều thì cần dày hơn.
  void put(const Vec3 &point, const Vec3 &normal, float size, float turn = 0, float depth = 0.3f);
};

// vết đã tính sẵn cho một khung hình
struct DecalBox {
  Vec3 x, y, z; // đưa một điểm về hệ trục của hộp, trong hộp là từ -0,5 tới 0,5
  Vec3 center, up;
  float radius; // quả cầu bao quanh
  float alpha;
  float texelsPerUnit;
  Color color;
  const Texture *texture;
  const std::shared_ptr<const std::vector<Texture>> *owner;

  // vết phủ lên điểm này đậm cỡ nào, 0 là không chạm tới. normal: hướng của mặt.
  // level: dùng bản thu nhỏ thứ mấy của ảnh. paint: màu của vết tại đó.
  float cover(const Vec3 &point, const Vec3 &normal, int level, Color &paint) const;
};

// Mọi vết đang nhìn thấy được, vết thêm sau nằm trên. Nhiều quá thì chỉ lấy limit vết gần eye nhất.
std::vector<DecalBox> collectDecals(const std::vector<Decal *> &decals, const Vec3 &eye, size_t limit = 256);
#endif

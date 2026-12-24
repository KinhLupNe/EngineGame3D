/**
 * @file Sky.h
 * @brief Bầu trời: màu từ chân trời lên đỉnh, mặt trời, mặt trăng, sao
 */
#ifndef SKY_H
#define SKY_H
#include "engine/math/Math.h"
#include "engine/render/Color.h"

struct Sky {
  Color horizon{0, 0, 0};
  Color zenith{0, 0, 0};
  bool hasSun = false; // có vẽ mặt trời, mặt trăng, sao không
  Vec3 toSun{0, 1, 0}; // mặt trăng luôn ở phía đối diện
  Color sunColor{255, 244, 200};
  float stars = 0; // 0 là không thấy sao, 1 là rõ hết

  // màu trời khi nhìn theo hướng ray, ray dài bao nhiêu cũng được
  Color at(const Vec3 &ray) const;

  // hướng này nhìn trúng mặt trời hay mặt trăng không
  bool hitsDisc(const Vec3 &ray) const;

  // như trên nhưng bỏ mặt trời, trăng, sao, dùng cho sương mù
  Color hazeAt(const Vec3 &ray) const;
};

inline Color mixColor(const Color &a, const Color &b, float t) {
  const auto channel = [&](int x, int y) { return static_cast<uint8_t>(x + (y - x) * t + 0.5f); };
  return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b)};
}
#endif

/**
 * @file Quat.h
 * @brief Hướng xoay của một vật. Khác với ba góc x, y, z, xoay kiểu gì cũng không bị kẹt trục.
 */
#ifndef QUAT_H
#define QUAT_H
#include "engine/math/Math.h"

struct Quat {
  float x = 0, y = 0, z = 0, w = 1; // mặc định là không xoay

  // xoay một góc (radian) quanh trục axis
  static Quat around(const Vec3 &axis, float angle) {
    const Vec3 n = axis.normalize() * std::sin(angle / 2);
    return {n.x, n.y, n.z, std::cos(angle / 2)};
  }

  Quat normalized() const {
    const float l = std::sqrt(x * x + y * y + z * z + w * w);
    return l > 0 ? Quat{x / l, y / l, z / l, w / l} : Quat{};
  }

  // pha hai hướng xoay theo đường ngắn hơn, t từ 0 (a) tới 1 (b)
  static Quat mix(const Quat &a, const Quat &b, float t) {
    const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t;
    const float rest = 1 - t;
    return Quat{a.x * rest + b.x * side, a.y * rest + b.y * side, a.z * rest + b.z * side,
                a.w * rest + b.w * side}.normalized();
  }

  bool isIdentity() const { return x == 0 && y == 0 && z == 0; }

  // a * b: xoay b trước rồi tới a
  Quat operator*(const Quat &b) const {
    return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
  }

  Vec3 rotate(const Vec3 &v) const {
    const Vec3 q(x, y, z);
    const Vec3 t = (q * v) * 2; // Vec3 * Vec3 là tích có hướng
    return v + t * w + q * t;
  }

  Mat4 toMatrix() const {
    const Vec3 i = rotate(Vec3(1, 0, 0)), j = rotate(Vec3(0, 1, 0)), k = rotate(Vec3(0, 0, 1));
    float m[4][4] = {{i.x, j.x, k.x, 0}, {i.y, j.y, k.y, 0}, {i.z, j.z, k.z, 0}, {0, 0, 0, 1}};
    return Mat4(m);
  }
};
#endif

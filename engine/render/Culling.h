/**
 * @file Culling.h
 * @brief Cắt tam giác theo khung nhìn của camera
 */
#ifndef CULLING_H
#define CULLING_H
#include "engine/math/Math.h"

// Đỉnh sau khi cắt. b, c cho biết nó nằm ở đâu trong tam giác gốc:
// giá trị bất kỳ tại đây = giá trị ở đỉnh 0 + b * (đỉnh 1 - đỉnh 0) + c * (đỉnh 2 - đỉnh 0).
struct ClipVertex {
  Vec4 position;
  float b = 0;
  float c = 0;
};

// Đa giác trong không gian clip. Tam giác cắt qua 6 mặt phẳng, mỗi mặt thêm nhiều
// nhất một đỉnh, nên 9 chỗ là đủ, khỏi cần vector.
struct ClipPolygon {
  static const int MAX_VERTICES = 9;
  ClipVertex vertices[MAX_VERTICES];
  int count = 0;

  ClipPolygon() = default;

  ClipPolygon(const Vec4 &p0, const Vec4 &p1, const Vec4 &p2)
    : vertices{{p0, 0, 0}, {p1, 1, 0}, {p2, 0, 1}}, count(3) {
  }
};

// cắt đa giác theo 6 mặt frustum (Sutherland-Hodgman), trả về false nếu nằm ngoài
bool clipPolygon(ClipPolygon &polygon);
#endif

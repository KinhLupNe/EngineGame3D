#ifndef VERTEX_H
#define VERTEX_H
#include "engine/math/Math.h"
#include <cstdint>
// Điểm trên màn hình sau khi chia phối cảnh.
struct ScreenPoint {
  float x;
  float y;
  float z; // độ sâu 0 (gần) tới 1 (xa)
};
struct Vertex {
  Vec3 positon;
  Vec3 normalize;

  Vertex(Vec3 p, Vec3 n) : positon(p), normalize(n) {
    normalize = normalize.normalize();
  }
  bool operator==(const Vertex &o) const {
    return positon == o.positon;
  }
  // bool operator!=(const Vertex &o) const { return !(*this == o); }
};
#endif

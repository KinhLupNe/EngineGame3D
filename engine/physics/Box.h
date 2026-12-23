#ifndef BOX_H
#define BOX_H
#include "engine/math/Math.h"

// hộp thẳng theo các trục
struct Box {
  Vec3 min, max;

  bool overlaps(const Box &o) const {
    return min.x < o.max.x && max.x > o.min.x && min.y < o.max.y && max.y > o.min.y &&
           min.z < o.max.z && max.z > o.min.z;
  }
};
#endif

#ifndef LINE_H
#define LINE_H
#include "engine/math/Math.h"
#include "engine/render/Color.h"
#include <vector>

// đoạn thẳng trong thế giới, dày một điểm ảnh, bị vật phía trước che
struct Line {
  Vec3 from, to;
  Color color;
};

// mười hai cạnh của một hộp
std::vector<Line> boxLines(const Vec3 &min, const Vec3 &max, const Color &color);
#endif

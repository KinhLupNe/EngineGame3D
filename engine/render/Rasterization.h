/**
 * @file Rasterization.h
 * @brief Tô tam giác: tìm được điểm nào thì gọi draw ngay điểm đó,
 * không gom vào danh sách tạm
 */
#ifndef RASTERIZATION_H
#define RASTERIZATION_H

#include "engine/scene/Vertex.h"
#include <algorithm>

// Gọi draw(x, y, z) cho từng điểm nằm trong tam giác và trong màn hình.
//
// Ba giá trị w0, w1, w2 (tọa độ trọng tâm) thay đổi một lượng cố định khi x tăng 1,
// nên chỉ tính đầy đủ ở đầu dòng rồi cộng dồn. z cũng vậy: sau khi chia phối cảnh,
// z của một mặt phẳng thay đổi đều trên màn hình, không cần nội suy 1/z.
template <typename Draw>
void rasterizeTriangle(const ScreenPoint &a, const ScreenPoint &b,
                       const ScreenPoint &c, int width, int height, Draw draw) {
  const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  if (area <= 0)
    return;

  // hộp bao quanh tam giác, đã cắt theo màn hình
  // (ngoặc quanh std::min, std::max để không dính macro cùng tên của windows.h)
  const int xMin = (std::max)(0, static_cast<int>((std::min)({a.x, b.x, c.x})));
  const int xMax = (std::min)(width - 1, static_cast<int>((std::max)({a.x, b.x, c.x})));
  const int yMin = (std::max)(0, static_cast<int>((std::min)({a.y, b.y, c.y})));
  const int yMax = (std::min)(height - 1, static_cast<int>((std::max)({a.y, b.y, c.y})));

  // lượng thay đổi khi x tăng 1
  const float stepW0 = b.y - c.y;
  const float stepW1 = c.y - a.y;
  const float stepW2 = a.y - b.y;
  const float stepZ = (stepW0 * a.z + stepW1 * b.z + stepW2 * c.z) / area;

  for (int y = yMin; y <= yMax; y++) {
    float w0 = (c.x - b.x) * (y - b.y) + stepW0 * (xMin - b.x);
    float w1 = (a.x - c.x) * (y - c.y) + stepW1 * (xMin - c.x);
    float w2 = (b.x - a.x) * (y - a.y) + stepW2 * (xMin - a.x);
    float z = (w0 * a.z + w1 * b.z + w2 * c.z) / area;
    for (int x = xMin; x <= xMax; x++) {
      if (w0 > 0 && w1 > 0 && w2 > 0)
        draw(x, y, z);
      w0 += stepW0;
      w1 += stepW1;
      w2 += stepW2;
      z += stepZ;
    }
  }
}
#endif

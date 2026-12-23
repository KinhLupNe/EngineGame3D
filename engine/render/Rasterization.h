/**
 * @file Rasterization.h
 * @brief Tô tam giác: tìm được điểm nào thì gọi draw ngay điểm đó,
 * không gom vào danh sách tạm
 */
#ifndef RASTERIZATION_H
#define RASTERIZATION_H

#include "engine/scene/Vertex.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

// Gọi draw(x, y, z, wb, wc) cho từng điểm nằm trong tam giác và trong màn hình.
// wb, wc là tỉ lệ của đỉnh b và c tại điểm đó, dùng để nội suy thứ khác ngoài z.
//
// Tọa độ được làm tròn về lưới 1/16 điểm ảnh rồi tính hoàn toàn bằng số nguyên.
// Số nguyên không có sai số, nên điểm nằm đúng trên cạnh chung chia được rạch ròi:
// tam giác nào có cạnh đó là cạnh trái hoặc cạnh trên thì được tô. Nhờ vậy các mặt
// khít nhau, không thủng lỗ li ti mà cũng không tranh nhau một điểm.
//
// Ba giá trị w0, w1, w2 (tọa độ trọng tâm) thay đổi một lượng cố định khi x tăng 1,
// nên chỉ tính đầy đủ ở đầu dòng rồi cộng dồn. z cũng vậy: sau khi chia phối cảnh,
// z của một mặt phẳng thay đổi đều trên màn hình, không cần nội suy 1/z.
template <typename Draw>
void rasterizeTriangle(const ScreenPoint &a, const ScreenPoint &b,
                       const ScreenPoint &c, int width, int height, Draw draw) {
  const int64_t SUB = 16;
  const auto snap = [](float v) {
    return static_cast<int64_t>(std::floor(v * 16.0f + 0.5f));
  };
  const int64_t ax = snap(a.x), ay = snap(a.y);
  const int64_t bx = snap(b.x), by = snap(b.y);
  const int64_t cx = snap(c.x), cy = snap(c.y);

  const int64_t area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
  if (area <= 0)
    return;

  // hộp bao quanh tam giác, đã cắt theo màn hình
  // (ngoặc quanh std::min, std::max để không dính macro cùng tên của windows.h)
  const auto lowest = [&](int64_t p, int64_t q, int64_t r) {
    return static_cast<int>((std::max)(int64_t{0}, (std::min)({p, q, r}) / SUB));
  };
  const auto highest = [&](int64_t p, int64_t q, int64_t r, int limit) {
    return static_cast<int>((std::min)(int64_t{limit - 1}, (std::max)({p, q, r}) / SUB));
  };
  const int xMin = lowest(ax, bx, cx), xMax = highest(ax, bx, cx, width);
  const int yMin = lowest(ay, by, cy), yMax = highest(ay, by, cy, height);

  // lượng thay đổi khi x tăng 1
  const int64_t stepW0 = (by - cy) * SUB;
  const int64_t stepW1 = (cy - ay) * SUB;
  const int64_t stepW2 = (ay - by) * SUB;
  // cạnh không phải trái/trên thì trừ 1, để điểm nằm đúng trên cạnh (w = 0) bị loại
  const auto edgeBias = [](int64_t dx, int64_t dy) {
    return dy < 0 || (dy == 0 && dx < 0) ? int64_t{0} : int64_t{1};
  };
  const int64_t bias0 = edgeBias(cx - bx, cy - by);
  const int64_t bias1 = edgeBias(ax - cx, ay - cy);
  const int64_t bias2 = edgeBias(bx - ax, by - ay);
  const float inverseArea = 1.0f / static_cast<float>(area);
  const float stepB = stepW1 * inverseArea;
  const float stepC = stepW2 * inverseArea;
  const float stepZ = stepB * (b.z - a.z) + stepC * (c.z - a.z);

  for (int y = yMin; y <= yMax; y++) {
    const int64_t px = xMin * SUB, py = y * SUB;
    int64_t w0 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
    int64_t w1 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
    int64_t w2 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    float wb = w1 * inverseArea;
    float wc = w2 * inverseArea;
    float z = a.z + wb * (b.z - a.z) + wc * (c.z - a.z);
    w0 -= bias0;
    w1 -= bias1;
    w2 -= bias2;
    for (int x = xMin; x <= xMax; x++) {
      if ((w0 | w1 | w2) >= 0) // cả ba đều không âm
        draw(x, y, z, wb, wc);
      w0 += stepW0;
      w1 += stepW1;
      w2 += stepW2;
      z += stepZ;
      wb += stepB;
      wc += stepC;
    }
  }
}
#endif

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

// Một ô chữ nhật trên màn hình, right và top nằm ngoài ô
struct Tile {
  int left, bottom, right, top;

  bool touches(const Tile &o) const {
    return left < o.right && right > o.left && bottom < o.top && top > o.bottom;
  }

  void include(const Tile &o) {
    left = (std::min)(left, o.left);
    bottom = (std::min)(bottom, o.bottom);
    right = (std::max)(right, o.right);
    top = (std::max)(top, o.top);
  }

  // vùng mà tam giác có thể chạm tới, đã cắt theo màn hình và nới một chút cho phần làm tròn
  static Tile around(const ScreenPoint *p, int width, int height) {
    const auto cut = [](float v, int limit) {
      return static_cast<int>(std::clamp(v, 0.0f, static_cast<float>(limit)));
    };
    return {cut((std::min)({p[0].x, p[1].x, p[2].x}) - 1, width),
            cut((std::min)({p[0].y, p[1].y, p[2].y}) - 1, height),
            cut((std::max)({p[0].x, p[1].x, p[2].x}) + 2, width),
            cut((std::max)({p[0].y, p[1].y, p[2].y}) + 2, height)};
  }

  // ô thứ index khi chia màn hình thành columns x rows ô
  static Tile part(int index, int columns, int rows, int width, int height) {
    const int x = index % columns, y = index / columns;
    return {width * x / columns, height * y / rows, width * (x + 1) / columns, height * (y + 1) / rows};
  }

  static Tile nothing() { return {1 << 30, 1 << 30, 0, 0}; }
};

// Gọi draw(x, y, z, wb, wc) cho từng điểm nằm trong tam giác và trong màn hình.
// wb, wc là tỉ lệ của đỉnh b và c tại điểm đó, dùng để nội suy thứ khác ngoài z.
//
// Tọa độ được làm tròn về lưới 1/256 điểm ảnh (thô hơn thì mép gần nằm ngang nhích từng nấc dài) rồi tính hoàn toàn bằng số nguyên.
// Số nguyên không có sai số, nên điểm nằm đúng trên cạnh chung chia được rạch ròi:
// tam giác nào có cạnh đó là cạnh trái hoặc cạnh trên thì được tô. Nhờ vậy các mặt
// khít nhau, không thủng lỗ li ti mà cũng không tranh nhau một điểm.
//
// Chỉ tô phần nằm trong tile. Chia màn hình thành nhiều ô, mỗi nhân CPU tô vài ô thì không ai
// ghi đè lên ai, và hình ra y như tô một mình.
//
// Ba giá trị w0, w1, w2 (tọa độ trọng tâm) thay đổi một lượng cố định khi x tăng 1,
// nên chỉ tính đầy đủ ở đầu dòng rồi cộng dồn. z cũng thay đổi đều: sau khi chia phối cảnh,
// z của một mặt phẳng là đường thẳng trên màn hình, không cần nội suy 1/z. Riêng z, wb, wc là
// số thực nên không cộng dồn mà tính từ cột đầu của tam giác, để ô nào tô cũng ra cùng kết quả.
inline constexpr int SUBPIXELS = 256;

template <typename Draw>
void rasterizeTriangle(const ScreenPoint &a, const ScreenPoint &b,
                       const ScreenPoint &c, const Tile &tile, Draw draw) {
  const int64_t SUB = SUBPIXELS;
  const auto snap = [](float v) {
    return static_cast<int64_t>(std::floor(v * SUBPIXELS + 0.5f));
  };
  const int64_t ax = snap(a.x), ay = snap(a.y);
  const int64_t bx = snap(b.x), by = snap(b.y);
  const int64_t cx = snap(c.x), cy = snap(c.y);

  const int64_t area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
  if (area <= 0)
    return;

  // hộp bao quanh tam giác, đã cắt theo ô
  // (ngoặc quanh std::min, std::max để không dính macro cùng tên của windows.h)
  const int firstColumn = static_cast<int>((std::max)(int64_t{0}, (std::min)({ax, bx, cx}) / SUB));
  const int xMin = (std::max)(tile.left, firstColumn);
  const int xMax = static_cast<int>((std::min)(int64_t{tile.right - 1}, (std::max)({ax, bx, cx}) / SUB));
  const int yMin = static_cast<int>((std::max)(int64_t{tile.bottom}, (std::min)({ay, by, cy}) / SUB));
  const int yMax = static_cast<int>((std::min)(int64_t{tile.top - 1}, (std::max)({ay, by, cy}) / SUB));
  if (xMin > xMax || yMin > yMax)
    return;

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
    const int64_t px = firstColumn * SUB, py = y * SUB;
    int64_t w0 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
    int64_t w1 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
    int64_t w2 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    const float wb = w1 * inverseArea;
    const float wc = w2 * inverseArea;
    const float z = a.z + wb * (b.z - a.z) + wc * (c.z - a.z);
    w0 += (xMin - firstColumn) * stepW0 - bias0;
    w1 += (xMin - firstColumn) * stepW1 - bias1;
    w2 += (xMin - firstColumn) * stepW2 - bias2;
    for (int x = xMin; x <= xMax; x++) {
      if ((w0 | w1 | w2) >= 0) { // cả ba đều không âm
        const float n = static_cast<float>(x - firstColumn);
        draw(x, y, z + n * stepZ, wb + n * stepB, wc + n * stepC);
      }
      w0 += stepW0;
      w1 += stepW1;
      w2 += stepW2;
    }
  }
}

template <typename Draw>
void rasterizeTriangle(const ScreenPoint &a, const ScreenPoint &b,
                       const ScreenPoint &c, int width, int height, Draw draw) {
  rasterizeTriangle(a, b, c, Tile{0, 0, width, height}, draw);
}
#endif

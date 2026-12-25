/**
 * @file Bloom.h
 * @brief Quầng sáng quanh chỗ chói, và mắt quen dần với chỗ tối chỗ sáng
 * @detail Thu nhỏ hình nhiều lần rồi phóng dần lên, cách của Jimenez trong Call of Duty: Advanced Warfare
 * (SIGGRAPH 2014). Lần thu đầu tiên chia bớt cho độ sáng để một điểm chói lẻ không nhấp nháy thành cả đám.
 * Làm trên lượng ánh sáng thật, trước khi đổi ra màu màn hình.
 */
#ifndef BLOOM_H
#define BLOOM_H
#include "engine/math/Math.h"
#include <vector>

class Bloom {
private:
  struct Layer {
    int width = 0, height = 0;
    std::vector<Vec3> cells;

    void resize(int width, int height);

    Vec3 at(float x, float y) const; // pha giữa bốn ô, ra ngoài thì lấy ô ở mép
  };

  std::vector<Layer> layers;
  Layer streaks; // chỗ chói kéo dài sang hai bên

  static void shrink(const Layer &from, Layer &to, bool first);

public:
  // threshold: sáng hơn mức này mới tỏa quầng, 1 là trắng hết cỡ trên màn hình
  // light(x, y) trả về ánh sáng của điểm ảnh, gọi từ nhiều luồng
  template <typename Light> void build(int width, int height, float threshold, bool wantsStreaks, Light light) {
    prepare(width, height);
    fill(threshold, [&](int x, int y) { return light(x, y); });
    if (wantsStreaks)
      stretch();
    spread();
  }

  // quầng sáng tại điểm ảnh này
  Vec3 at(int x, int y) const;

  // vệt ngang của đèn chói tại điểm ảnh này, ngả xanh như ống kính phim
  Vec3 streakAt(int x, int y) const;

private:
  void prepare(int width, int height);

  template <typename Light> void fill(float threshold, Light light);

  void spread();

  void stretch();
};

#include "engine/platform/Parallel.h"
#include <algorithm>

template <typename Light> void Bloom::fill(float threshold, Light light) {
  Layer &whole = layers[0];
  parallelFor(whole.height, [&](int first, int last) {
    for (int y = first; y < last; y++)
      for (int x = 0; x < whole.width; x++) {
        const Vec3 own = light(x, y);
        const float top = (std::max)({own.x, own.y, own.z});
        // qua ngưỡng thì tăng dần chứ không bật cái phụt, không thì mép quầng nhấp nháy
        const float over = (std::max)(0.0f, top - threshold);
        const float share = top > 0 ? over * over / ((over + 0.25f) * top) : 0;
        whole.cells[static_cast<size_t>(y) * whole.width + x] = own * share;
      }
  });
}
#endif

/**
 * @file Clouds.h
 * @brief Mây và những dãy núi xa tít trên nền trời
 * @detail Tính một lần lúc dựng cảnh rồi giữ thành bảng, lúc vẽ chỉ tra bảng nên gần như không tốn gì.
 * Mây: nhiễu nhiều tầng bẻ cong lẫn nhau (Inigo Quilez, domain warping), rồi đi ngược về phía mặt trời xem phải
 * xuyên qua bao nhiêu mây để biết chỗ nào sáng chỗ nào khuất, như mây của Horizon Zero Dawn nhưng chỉ một lớp phẳng.
 */
#ifndef CLOUDS_H
#define CLOUDS_H
#include "engine/math/Math.h"
#include <cstdint>
#include <vector>

class CloudMap {
private:
  static constexpr int SIZE = 512;
  std::vector<float> dense, lit; // lặp lại được cả hai chiều

  float sample(const std::vector<float> &table, float u, float v) const;

public:
  // cover: mây phủ bao nhiêu phần trời, từ 0 tới 1. sunAngle: mặt trời ở hướng nào (radian, atan2(x, z)).
  CloudMap(uint32_t seed, float cover, float sunAngle);

  struct Spot {
    float dense, lit; // dày cỡ nào, được nắng rọi cỡ nào, đều từ 0 tới 1
  };

  // u, v đi hết 1 là lặp lại
  Spot at(float u, float v) const { return {sample(dense, u, v), sample(lit, u, v)}; }
};

// Bóng những dãy núi nối nhau ở chân trời, dãy sau cao và nhạt hơn dãy trước
class RidgeMap {
public:
  static constexpr int LAYERS = 4;

private:
  static constexpr int COLUMNS = 4096;
  std::vector<float> tops[LAYERS], sides[LAYERS];

public:
  // height: dãy cao nhất vươn lên bao nhiêu so với chân trời (tang của góc nhìn). rough: nhọn cỡ nào, 0 là đồi tròn.
  RidgeMap(uint32_t seed, float height, float rough, float sunAngle);

  struct Spot {
    int layer = -1;   // -1 là trời, 0 là dãy gần nhất
    float deep = 0;   // thấp hơn đỉnh bao nhiêu phần, từ 0 tới 1
    float lit = 0.5f; // sườn này quay về phía nắng cỡ nào
  };

  Spot at(const Vec3 &direction) const;
};
#endif

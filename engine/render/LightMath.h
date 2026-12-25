/**
 * @file LightMath.h
 * @brief Đổi qua lại giữa màu trên màn hình và lượng ánh sáng thật
 * @detail Số 128 trên màn hình không sáng bằng nửa số 255 mà chỉ khoảng một phần năm. Cộng hai ngọn đèn,
 * trộn sương, nhìn xuyên kính đều phải làm trên lượng ánh sáng thật, xong hết mới đổi ra màu màn hình
 * đúng một lần. Cách vẽ thường và cách dò tia dùng chung các công thức ở đây (bản cho card màn hình
 * nằm trong shaders/PathTracer.hlsl, sửa thì sửa cả hai).
 */
#ifndef LIGHT_MATH_H
#define LIGHT_MATH_H
#include "engine/math/Math.h"
#include "engine/render/Color.h"
#include <algorithm>
#include <cmath>

namespace LightMath {
inline float toLinear(float c) { return c <= 0.04045f ? (std::max)(0.0f, c) / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

inline float toDisplay(float x) { return x <= 0.0031308f ? 12.92f * (std::max)(0.0f, x) : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }

// chỗ quá sáng thì dịu dần về trắng chứ không cắt cụt, nên giữa trưa vẫn thấy khối
inline float soften(float light) { return light > 0.8f ? 0.8f + 0.2f * (1 - std::exp(-(light - 0.8f) / 0.2f)) : light; }

// ngược lại của soften, để vẽ thêm lên một hình đã qua nó rồi
inline float unsoften(float light) { return light > 0.8f ? 0.8f - 0.2f * std::log(1 - ((std::min)(light, 0.995f) - 0.8f) / 0.2f) : light; }

struct Tables {
  float linear[256];
  float light[2049]; // toLinear của 0 tới 2
  uint8_t low[1025], high[1025]; // từ ánh sáng ra màu màn hình: 0 tới 1/32, và 0 tới 1

  Tables() {
    for (int i = 0; i < 256; i++)
      linear[i] = toLinear(i / 255.0f);
    for (int i = 0; i <= 2048; i++)
      light[i] = toLinear(i / 1024.0f);
    for (int i = 0; i <= 1024; i++) {
      low[i] = static_cast<uint8_t>(toDisplay(i / 1024.0f / 32) * 255 + 0.5f);
      high[i] = static_cast<uint8_t>(toDisplay(i / 1024.0f) * 255 + 0.5f);
    }
  }
};

inline const Tables TABLES;

inline Vec3 linearOf(const Color &c) { return {TABLES.linear[c.r], TABLES.linear[c.g], TABLES.linear[c.b]}; }

// Độ sáng của đèn, nắng, ánh sáng nền trong engine được chỉnh bằng mắt trên màn hình, nên phải đổi ra
// lượng ánh sáng thật. Chỉ đổi độ sáng, giữ nguyên sắc, không thì nắng hơi vàng thành cam đậm.
inline Vec3 linearLight(const Vec3 &light) {
  const float top = (std::max)({light.x, light.y, light.z});
  if (top <= 0)
    return Vec3();
  float real;
  if (top < 2) {
    const float at = top * 1024;
    const int i = static_cast<int>(at);
    real = TABLES.light[i] + (TABLES.light[i + 1] - TABLES.light[i]) * (at - i);
  } else {
    real = toLinear(top);
  }
  const float scale = real / top;
  return {light.x * scale, light.y * scale, light.z * scale};
}

// từ 0 tới 1 thôi, đã qua soften
inline uint8_t encode(float light) {
  return light < 1 / 32.0f ? TABLES.low[static_cast<int>((std::max)(0.0f, light) * 32 * 1024 + 0.5f)]
                           : TABLES.high[static_cast<int>((std::min)(1.0f, light) * 1024 + 0.5f)];
}

// Chiều "sang phải" và "lên trên" của ảnh dán trên một tam giác. ab, ac là hai cạnh; u1, v1, u2, v2 là toạ độ ảnh
// ở b và c trừ đi ở a. Ảnh bị dẹp thành một vạch thì trả về hai số 0, tức là coi như phẳng.
inline void imageAxes(const Vec3 &ab, const Vec3 &ac, float u1, float v1, float u2, float v2, Vec3 &right, Vec3 &up) {
  const float area = u1 * v2 - u2 * v1;
  if (std::abs(area) < 1e-12f) {
    right = up = Vec3();
    return;
  }
  const float side = area < 0 ? -1.0f : 1.0f;
  right = ((ab * v2 - ac * v1) * side).normalize();
  up = ((ac * u1 - ab * u2) * side).normalize();
}

// ngả pháp tuyến theo chỗ lồi lõm của ảnh. tiltRight, tiltUp từ -1 tới 1.
inline Vec3 tilt(const Vec3 &normal, const Vec3 &right, const Vec3 &up, float tiltRight, float tiltUp) {
  const Vec3 r = right - normal * Vec3::multi(right, normal), u = up - normal * Vec3::multi(up, normal);
  const float ahead = std::sqrt((std::max)(0.05f, 1 - tiltRight * tiltRight - tiltUp * tiltUp));
  return (normal * ahead + r * tiltRight + u * tiltUp).normalize();
}

// tỉ lệ sáng bật lại khi nhìn xiên (Schlick)
inline float schlick(float cosine, float straight) {
  const float m = std::clamp(1 - cosine, 0.0f, 1.0f);
  return straight + (1 - straight) * m * m * m * m * m;
}

// mặt bóng cỡ này thì phần nào bật lại như gương
inline float mirrorShare(float cosine, float gloss) { return schlick(cosine, 0.04f + 0.86f * gloss * gloss); }

// Đốm loáng của một ngọn đèn trên mặt bóng (Blinn-Phong, chia cho đúng tổng năng lượng). nh: cos giữa
// pháp tuyến và hướng chính giữa mắt với đèn. nl: cos giữa pháp tuyến và hướng tới đèn.
inline float highlight(float nh, float nl, float gloss) {
  const float power = 8 + 500 * gloss * gloss;
  return nh <= 0 || nl <= 0 ? 0.0f : (power + 8) / 8 * std::pow(nh, power) * nl;
}
} // namespace LightMath
#endif

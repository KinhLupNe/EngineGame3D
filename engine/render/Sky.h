/**
 * @file Sky.h
 * @brief Bầu trời: màu từ chân trời lên đỉnh, mặt trời, mặt trăng, sao
 */
#ifndef SKY_H
#define SKY_H
#include "engine/math/Math.h"
#include "engine/render/Clouds.h"
#include "engine/render/Color.h"
#include <memory>

struct Sky {
  Color horizon{0, 0, 0};
  Color zenith{0, 0, 0};
  bool hasSun = false; // có vẽ mặt trời, mặt trăng, sao không
  Vec3 toSun{0, 1, 0}; // mặt trăng luôn ở phía đối diện
  Color sunColor{255, 244, 200};
  float stars = 0; // 0 là không thấy sao, 1 là rõ hết

  // Màu trời chuyển mượt thay vì chia thành từng dải
  bool smooth = false;

  // Mây trôi, trống là trời quang. Tự dời cloudX, cloudZ mỗi bước thì mây trôi.
  std::shared_ptr<const CloudMap> clouds;
  float cloudX = 0, cloudZ = 0, cloudSize = 1; // size lớn thì từng cụm to hơn
  bool cloudBelow = false; // phủ cả nửa trời dưới, cho tinh vân ngoài không gian
  Color cloudLit{255, 250, 240}, cloudDark{150, 160, 184};

  // các dãy núi xa ở chân trời, trống là không có
  std::shared_ptr<const RidgeMap> ridges;
  Color ridgeLit{150, 160, 180}, ridgeDark{60, 70, 96};

  // màu trời khi nhìn theo hướng ray, ray dài bao nhiêu cũng được
  Color at(const Vec3 &ray) const;

  // như at nhưng không có mây, núi xa: bản gọn mà lúc dò tia card vẫn dùng cho tia phản chiếu
  Color plainAt(const Vec3 &ray) const;

  bool hasExtras() const { return clouds || ridges || smooth; }

  // hướng này nhìn trúng mặt trời hay mặt trăng không
  bool hitsDisc(const Vec3 &ray) const;

  // như trên nhưng bỏ mặt trời, trăng, sao, dùng cho sương mù
  Color hazeAt(const Vec3 &ray) const;
};

inline Color mixColor(const Color &a, const Color &b, float t) {
  const auto channel = [&](int x, int y) { return static_cast<uint8_t>(x + (y - x) * t + 0.5f); };
  return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b)};
}
#endif

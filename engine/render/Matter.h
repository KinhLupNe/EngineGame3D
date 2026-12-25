/**
 * @file Matter.h
 * @brief Chất của bề mặt: đá, gỗ, cỏ, kim loại... Chế độ ký tự chọn loại chữ theo cái này
 */
#ifndef MATTER_H
#define MATTER_H
#include "engine/render/Color.h"
#include <cstdint>
#include <iterator>

enum class Matter : uint8_t {
  AUTO, // chưa nói thì engine đoán từ màu, độ bóng, độ sáng, độ trong
  STONE,
  WOOD,
  PLANT,
  METAL,
  GLASS,
  WATER,
  CLOUD, // mây, tuyết, bông: trắng và mềm
  CLOTH, // vải, da, đồ sơn màu
  LIGHT, // tự phát sáng: đèn, lửa, pha lê
  CLASSIC, // không theo chất nào: bộ chữ của phiên bản đầu tiên, sáng tối chỉ do chữ, màu thì giữ nguyên
  // hai loại dưới do engine tự đặt
  SMOKE,
  TEXT,
  SKY
};

struct MatterName {
  Matter matter;
  const char *key;   // trong file màn chơi, file vật liệu
  const char *label; // trong cửa sổ biên tập
};

inline constexpr MatterName MATTERS[] = {
    {Matter::AUTO, "", "tự đoán"},       {Matter::STONE, "stone", "đá"},      {Matter::WOOD, "wood", "gỗ"},
    {Matter::PLANT, "plant", "cỏ cây"},  {Matter::METAL, "metal", "kim loại"}, {Matter::GLASS, "glass", "kính"},
    {Matter::WATER, "water", "nước"},    {Matter::CLOUD, "cloud", "mây, tuyết"}, {Matter::CLOTH, "cloth", "vải, sơn màu"},
    {Matter::LIGHT, "light", "vật sáng"}, {Matter::CLASSIC, "classic", "chữ đời đầu"}};

// Đoán chất. color là màu của chính bề mặt, chưa tính ánh sáng chiếu vào.
inline Matter guessMatter(const Color &color, float gloss, float glow, float refraction) {
  if (glow > 0.45f)
    return Matter::LIGHT;
  if (refraction > 0)
    return refraction > 1.28f && refraction < 1.38f ? Matter::WATER : Matter::GLASS;
  if (gloss >= 0.7f)
    return Matter::METAL;
  const int high = color.r > color.g ? (color.r > color.b ? color.r : color.b) : (color.g > color.b ? color.g : color.b);
  const int low = color.r < color.g ? (color.r < color.b ? color.r : color.b) : (color.g < color.b ? color.g : color.b);
  const float spread = static_cast<float>(high - low), rich = high > 0 ? spread / high : 0;
  if (rich < 0.17f)
    return gloss >= 0.35f ? Matter::METAL : low > 222 ? Matter::CLOUD : Matter::STONE;
  float hue = high == color.r ? (color.g - color.b) / spread : high == color.g ? 2 + (color.b - color.r) / spread : 4 + (color.r - color.g) / spread;
  hue = (hue < 0 ? hue + 6 : hue) * 60;
  if (hue > 66 && hue < 165)
    return Matter::PLANT;
  if (hue > 14 && hue < 48 && high < 215)
    return rich > 0.36f ? Matter::WOOD : Matter::STONE; // nâu đậm là gỗ, nâu nhạt là đá, đất
  return Matter::CLOTH;
}
#endif

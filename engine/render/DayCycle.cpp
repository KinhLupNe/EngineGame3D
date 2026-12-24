#include "engine/render/DayCycle.h"
#include <algorithm>
#include <cmath>

struct Moment {
  float hour;
  Vec3 light;   // nắng hoặc ánh trăng
  Vec3 ambient; // ánh sáng nền từ trời, mặt úp xuống đất nhận khoảng một nửa
  Color horizon, zenith;
  float stars;
};

// Giữa hai mốc thì pha dần. Lúc 5:30 và 18:30 ánh sáng bằng 0 vì khi đó đổi vai
// giữa mặt trời và mặt trăng, bóng đổ nhảy sang hướng khác mà mắt không thấy.
static const Moment DAY[] = {
    {0, {0.10f, 0.13f, 0.22f}, {0.09f, 0.11f, 0.20f}, {18, 24, 48}, {5, 7, 20}, 1},
    {4.5f, {0.10f, 0.13f, 0.22f}, {0.09f, 0.11f, 0.20f}, {24, 30, 58}, {6, 9, 24}, 1},
    {5.5f, {0, 0, 0}, {0.18f, 0.18f, 0.27f}, {150, 96, 92}, {38, 46, 90}, 0.4f},
    {6.5f, {0.62f, 0.38f, 0.20f}, {0.30f, 0.29f, 0.34f}, {246, 170, 112}, {86, 122, 186}, 0},
    {8.5f, {0.85f, 0.78f, 0.66f}, {0.38f, 0.42f, 0.50f}, {178, 210, 238}, {88, 148, 220}, 0},
    {12, {0.88f, 0.84f, 0.76f}, {0.40f, 0.44f, 0.52f}, {170, 208, 242}, {78, 142, 222}, 0},
    {15.5f, {0.85f, 0.78f, 0.66f}, {0.38f, 0.42f, 0.50f}, {178, 210, 238}, {88, 148, 220}, 0},
    {17.5f, {0.66f, 0.36f, 0.16f}, {0.30f, 0.27f, 0.32f}, {250, 150, 84}, {92, 104, 168}, 0},
    {18.5f, {0, 0, 0}, {0.17f, 0.16f, 0.26f}, {140, 78, 88}, {34, 38, 82}, 0.4f},
    {19.5f, {0.10f, 0.13f, 0.22f}, {0.09f, 0.11f, 0.20f}, {24, 30, 58}, {6, 9, 24}, 1},
    {24, {0.10f, 0.13f, 0.22f}, {0.09f, 0.11f, 0.20f}, {18, 24, 48}, {5, 7, 20}, 1},
};

void setTimeOfDay(Render &render, float hour) {
  hour = hour - std::floor(hour / 24) * 24;
  const Moment *next = DAY + 1;
  while (next->hour < hour)
    next++;
  const Moment &a = next[-1], &b = *next;
  const float t = (hour - a.hour) / (b.hour - a.hour);
  const auto mix = [&](const Vec3 &x, const Vec3 &y) { return x + (y - x) * t; };

  // mặt trời đi từ đông (+x) qua đỉnh rồi sang tây, hơi chếch về phía trước cho có bóng
  const float angle = (hour - 6) / 12 * 3.14159265f;
  const Vec3 toSun = Vec3(std::cos(angle), std::sin(angle), 0.45f).normalize();
  const bool isDay = hour > 5.5f && hour < 18.5f;
  // Trăng ở phía đối diện mặt trời. Lúc sát đường chân trời thì nâng đèn lên một chút,
  // không thì bóng dài vô tận.
  Vec3 toLight = isDay ? toSun : toSun * -1;
  toLight.y = (std::max)(toLight.y, 0.15f);

  FragmentShader &shader = render.getShader();
  shader.getDistantLight().setDir(toLight.normalize());
  shader.getDistantLight().setColor(mix(a.light, b.light) * 1.1f);
  shader.getDistantLight().setIntensity(1);
  const Vec3 ambient = mix(a.ambient, b.ambient) * 1.2f;
  shader.setAmbientLight(AmbientLight(ambient, ambient * 0.5f));

  Sky sky;
  sky.horizon = mixColor(a.horizon, b.horizon, t);
  sky.zenith = mixColor(a.zenith, b.zenith, t);
  sky.stars = a.stars + (b.stars - a.stars) * t;
  sky.hasSun = true;
  sky.toSun = toSun;
  render.setSky(sky);
}

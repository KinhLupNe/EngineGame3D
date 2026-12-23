/**
 * @file PointLight.h
 * @brief Đèn tỏa ra mọi hướng từ một điểm: đuốc, lửa, đèn đường
 */
#ifndef POINT_LIGHT_H
#define POINT_LIGHT_H
#include "engine/render/Light.h"
#include "engine/scene/Roster.h"
#include <algorithm>
#include <string>

class PointLight : public Light, public Listed<PointLight> {
private:
  Vec3 position;
  float radius; // xa hơn khoảng này thì tối hẳn
  bool shadows = false;

public:
  std::string name; // để nhận ra trong cửa sổ biên tập

  PointLight(const Vec3 &position, float radius, const Vec3 &color, float intensity = 1.0f)
    : Light(intensity, color), position(position), radius(radius) {
  }

  // hướng từ điểm cần chiếu tới đèn
  Vec3 getDirection(const Vec3 &point) const override { return (position - point).normalize(); }

  float getDistance(const Vec3 &point) const override {
    const Vec3 d = position - point;
    return std::sqrt(Vec3::multi(d, d));
  }

  // yếu dần theo khoảng cách và về đúng 0 ở mép, không bị cắt cụt
  Vec3 getRadiance(const Vec3 &point) const override {
    const Vec3 d = position - point;
    const float left = 1 - Vec3::multi(d, d) / (radius * radius);
    return left > 0 ? color * (intensity * left * left) : Vec3();
  }

  const Vec3 &getPosition() const { return position; }

  void setPosition(const Vec3 &position) { this->position = position; }

  float getRadius() const { return radius; }

  void setRadius(float radius) { this->radius = (std::max)(0.01f, radius); }

  // Vật đứng trước đèn có đổ bóng không. Tốn thêm sức tính, nên chỉ bật cho đèn đáng chú ý.
  void setShadows(bool on) { shadows = on; }

  bool hasShadows() const { return shadows; }

  // hướng đèn chĩa tới, và nửa góc mở (radian) nếu là đèn nón, 0 là tỏa mọi hướng
  virtual Vec3 getAim() const { return Vec3(0, -1, 0); }

  virtual float getConeAngle() const { return 0; }
};

// Đèn nón: đèn pin, đèn pha, đèn sân khấu
class SpotLight : public PointLight {
private:
  Vec3 aim;
  float cone;
  float softness;

public:
  // cone: nửa góc mở (radian), softness: mép nhòe chiếm bao nhiêu phần của góc, từ 0 tới 1
  SpotLight(const Vec3 &position, const Vec3 &aim, float cone, float radius, const Vec3 &color,
            float intensity = 1.0f, float softness = 0.3f)
    : PointLight(position, radius, color, intensity), aim(aim.normalize()), cone(cone),
      softness(softness) {
  }

  Vec3 getRadiance(const Vec3 &point) const override {
    const float ahead = -Vec3::multi(getDirection(point), aim);
    const float edge = std::cos(cone), full = std::cos(cone * (1 - softness));
    if (ahead <= edge)
      return Vec3();
    const float t = ahead >= full ? 1.0f : (ahead - edge) / (full - edge);
    return PointLight::getRadiance(point) * (t * t * (3 - 2 * t));
  }

  void setAim(const Vec3 &aim) { this->aim = aim.normalize(); }

  Vec3 getAim() const override { return aim; }

  float getConeAngle() const override { return cone; }

  void setConeAngle(float cone) { this->cone = std::clamp(cone, 0.02f, 1.5f); }

  float getSoftness() const { return softness; }

  void setSoftness(float softness) { this->softness = std::clamp(softness, 0.0f, 1.0f); }
};
#endif

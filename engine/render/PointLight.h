/**
 * @file PointLight.h
 * @brief Đèn tỏa ra mọi hướng từ một điểm: đuốc, lửa, đèn đường
 */
#ifndef POINT_LIGHT_H
#define POINT_LIGHT_H
#include "engine/render/Light.h"

class PointLight : public Light {
private:
  Vec3 position;
  float radius; // xa hơn khoảng này thì tối hẳn

public:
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
};
#endif

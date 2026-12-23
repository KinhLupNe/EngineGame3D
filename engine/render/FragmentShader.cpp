#include "engine/render/FragmentShader.h"
#include <algorithm>


FragmentPayLoad::FragmentPayLoad(const Vec3 &normal,
                                 const float &depth,
                                 const Vec3 &position,
                                 const Vec3 &color)
  : normal(normal), depth(depth), posW(position), color(color) {
}


// FragmentShader() = default;
FragmentShader::FragmentShader(const AmbientLight &ambientLight,
                               const DistantLight &distantLight)
  : ambientLight(ambientLight), distantLight(distantLight) {
}


Vec3 FragmentShader::shade() const {
  const Vec3 L = distantLight.getDirection(fragmentPayLoad.posW);
  Vec3 N = fragmentPayLoad.normal;
  N = N.normalize(); // chuẩn hóa vector pháp tuyến
  // diffuse: quay lưng với đèn thì không nhận được gì, chứ không bị trừ bớt
  const float lambertian = (std::max)(0.0f, Vec3::multi(L, N));
  const Vec3 diffuse = distantLight.getRadiance(fragmentPayLoad.posW) * lambertian;
  // ambient: chiếu mọi hướng như nhau
  const Vec3 ambient = ambientLight.getRadiance(fragmentPayLoad.posW);

  const Vec3 light = diffuse + ambient;
  return Vec3(std::clamp(light.x, 0.0f, 1.0f), std::clamp(light.y, 0.0f, 1.0f),
              std::clamp(light.z, 0.0f, 1.0f));
}

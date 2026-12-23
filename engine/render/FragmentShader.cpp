#include "engine/render/FragmentShader.h"
#include <algorithm>

Vec3 FragmentShader::direct(const Vec3 &normal) const {
  const Vec3 anywhere; // mặt trời ở xa vô tận nên đứng đâu cũng như nhau
  const float lambertian = Vec3::multi(distantLight.getDirection(anywhere), normal);
  return distantLight.getRadiance(anywhere) * (std::max)(0.0f, lambertian);
}

Vec3 FragmentShader::ambient(const Vec3 &normal) const {
  return ambientLight.getRadianceFor(normal);
}

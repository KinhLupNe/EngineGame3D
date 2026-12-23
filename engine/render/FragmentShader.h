/**
 * @file FragmentShader.h
 * @brief Đèn trong cảnh và cách nó rơi lên một mặt
 */
#ifndef FRAGMENTSHADER_H
#define FRAGMENTSHADER_H
#include "engine/math/Math.h"
#include "engine/render/AmbientLight.h"
#include "engine/render/DistantLight.h"

class FragmentShader {
private:
  AmbientLight ambientLight;
  DistantLight distantLight;

public:
  FragmentShader()
    : distantLight(Mat4::getRotationMatrix(Vec3(0, 0, 0)), 1.0f, Vec3(1.0f, 1.0f, 1.0f)) {
  }

  // ánh sáng đi thẳng từ mặt trời, bị bóng đổ che được. Quay lưng lại thì bằng 0.
  Vec3 direct(const Vec3 &normal) const;

  // ánh sáng nền, tới từ mọi hướng nên bóng đổ không che được
  Vec3 ambient(const Vec3 &normal) const;

  //------getter, setter-----------------------------
  AmbientLight &getAmbientLight() { return ambientLight; }

  void setAmbientLight(const AmbientLight &ambient_light) { ambientLight = ambient_light; }

  DistantLight &getDistantLight() { return distantLight; }

  const DistantLight &getDistantLight() const { return distantLight; }

  void setDistantLight(const DistantLight &distant_light) { distantLight = distant_light; }
};
#endif

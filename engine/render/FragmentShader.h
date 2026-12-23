#ifndef FRAGMENTSHADER_H
#define FRAGMENTSHADER_H
#include "engine/render/AmbientLight.h"
#include "engine/render/DistantLight.h"

#include "engine/math/Math.h"


struct FragmentPayLoad {
  Vec3 normal; // vector pháp tuyến tại điểm ảnh
  float depth; // độ sâu của điểm ảnh
  Vec3 posW; // vị trí của điểm ảnh trong không gian thế giới
  Vec3 color; // màu sắc của điểm ảnh

  FragmentPayLoad() = default;

  ~FragmentPayLoad() = default;

  FragmentPayLoad(const Vec3 &normal,
                  const float &depth,
                  const Vec3 &position,
                  const Vec3 &color);
};

class FragmentShader {
private:
  FragmentPayLoad fragmentPayLoad; // thông tin về điểm ảnh
  AmbientLight ambientLight;
  DistantLight distantLight;

public:
  // FragmentShader() = default;
  FragmentShader(const AmbientLight &ambientLight = AmbientLight(),
                 const DistantLight &distantLight =
                     DistantLight(Mat4::getRotationMatrix(Vec3(0, 0, 0)), 1.0f,
                                  Vec3(1.0f, 1.0f, 1.0f)));

  ~FragmentShader() = default;

  // ánh sáng đỏ, lục, lam rơi vào điểm này, mỗi kênh từ 0 tới 1
  Vec3 shade() const;

  //------getter, setter-----------------------------
  FragmentPayLoad &getFragmentPayLoad() {
    return fragmentPayLoad;
  }

  void setFragmentPayLoad(const FragmentPayLoad &fragment_pay_load) {
    fragmentPayLoad = fragment_pay_load;
  }

  AmbientLight &getAmbientLight() {
    return ambientLight;
  }

  void setAmbientLight(const AmbientLight &ambient_light) {
    ambientLight = ambient_light;
  }

  DistantLight &getDistantLight() {
    return distantLight;
  }

  void setDistantLight(const DistantLight &distant_light) {
    distantLight = distant_light;
  }
};
#endif

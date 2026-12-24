/**
 * @file Reflector.h
 * @brief Dò tia bằng CPU cho những mặt gương thật (Look::mirror) khi vẽ thường
 * @detail Dùng chung kiểu cây với path tracing (GpuWorld), nhưng chỉ bắn tia từ các điểm ảnh nằm trên gương.
 * Nhờ vậy gương soi được cả những gì ở sau lưng camera, và gương cong thì hình cong theo đúng mặt của nó.
 */
#ifndef REFLECTOR_H
#define REFLECTOR_H
#include "engine/render/GpuWorld.h"

class Reflector {
private:
  GpuWorld world;

  float texelAt(int image, float repeat, uint32_t facet, float b, float c, int level, Vec3 &color) const;

public:
  struct Hit {
    float distance = 0;
    Vec3 position, normal;
    Vec3 color;   // lượng ánh sáng thật, đã nhân ảnh dán
    float gloss = 0, glow = 0;
    bool clear = false; // nhìn xuyên qua được: thủy tinh, tấm trong mờ
  };

  // gọi mỗi khung hình có gương, trước khi bắn tia
  void update(const Scene &scene, const FragmentShader &shader, const Sky &sky) { world.update(scene, shader, sky, 0, 0); }

  // Vật gần nhất trên đường tia, trả về false nếu ra tới trời. way phải dài đúng 1. behind: tia đã đi bao xa trước đó.
  // pixelSize: một điểm ảnh rộng bao nhiêu ở khoảng cách 1, để chọn bản thu nhỏ của ảnh dán.
  bool cast(const Vec3 &from, const Vec3 &way, float behind, float pixelSize, Hit &hit) const;
};
#endif

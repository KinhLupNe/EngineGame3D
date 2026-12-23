#include "engine/render/Pipeline.h"

Vec4 Pipeline::vertexShader(const Vec3 &position, const Mat4 &mvp) {
  return mvp * Vec4(position.x, position.y, position.z, 1.0f);
}

bool Pipeline::backFaceCull(const Vec4 &a, const Vec4 &b, const Vec4 &c) {
  // Định thức của (x, y, w). Không chia cho w, vì đỉnh nằm sau lưng camera có w âm,
  // chia xong thì hình lộn ngược và mặt lớn như sàn nhà bị bỏ nhầm.
  return a.x * (b.y * c.w - b.w * c.y) - a.y * (b.x * c.w - b.w * c.x) +
             a.w * (b.x * c.y - b.y * c.x) >= 0.0f;
}

bool Pipeline::primitiveClipping(ClipPolygon &polygon) {
  return clipPolygon(polygon);
}

ScreenPoint Pipeline::toScreen(const Mat4 &viewport, const Vec4 &clipVertex) {
  // clip -> ndc
  const Vec4 ndc(clipVertex.x / clipVertex.w, clipVertex.y / clipVertex.w,
                 clipVertex.z / clipVertex.w, 1);
  // ndc -> viewport
  const Vec4 screen = viewport * ndc;
  return {screen.x, screen.y, screen.z};
}

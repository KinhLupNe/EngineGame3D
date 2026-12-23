#include "engine/render/Pipeline.h"

Vec4 Pipeline::vertexShader(const Vec3 &position, const Mat4 &mvp) {
  return mvp * Vec4(position.x, position.y, position.z, 1.0f);
}

bool Pipeline::backFaceCull(const Vec4 &a, const Vec4 &b, const Vec4 &c) {
  const Vec3 ndcA(a.x / a.w, a.y / a.w, 0);
  const Vec3 ndcB(b.x / b.w, b.y / b.w, 0);
  const Vec3 ndcC(c.x / c.w, c.y / c.w, 0);
  return Vec3::crossPro(ndcA, ndcB, ndcC) >= 0.0f;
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

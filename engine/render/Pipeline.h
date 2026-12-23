/** * @file Pipeline.h
 * @brief Các bước của pipeline đồ họa, Render::present gọi lần lượt
 * @detail vertex shader -> back-face culling -> clipping -> viewport ->
 * rasterization (Rasterization.h) -> fragment shader (FragmentShader.h)
 * */
#ifndef PIPELINE_H
#define PIPELINE_H
#include "engine/scene/Vertex.h"
#include "engine/math/Math.h"
#include "engine/render/Culling.h"

struct Pipeline {
  // Vertex shader: đưa đỉnh vào không gian clip.
  // mvp = Projection * View * Model, tính một lần cho cả model rồi dùng chung.
  static Vec4 vertexShader(const Vec3 &position, const Mat4 &mvp);

  // trả về true nếu tam giác quay mặt về phía camera
  static bool backFaceCull(const Vec4 &a, const Vec4 &b, const Vec4 &c);

  // cắt tam giác theo frustum, trả về false nếu không còn gì để vẽ
  static bool primitiveClipping(ClipPolygon &polygon);

  // clip -> ndc -> viewport
  static ScreenPoint toScreen(const Mat4 &viewport, const Vec4 &clipVertex);
};

#endif

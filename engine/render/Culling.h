/**
 * @file Culling.h
 * @brief các hàm culling: cắt tam giác -> cắt đa diện -> cắt mesh
 */
#ifndef CULLING_H
#define CULLING_H
#include "engine/scene/Vertex.h"
#include "engine/math/Math.h"

// tính bitmark của vector
int computeClipCode(const Vec4 &a);

// is culling ?
bool linePrimitiveCulling(Vec4 a, Vec4 b);

// clip line with one plane
bool clipLineOnePlane(Vec4 &a, Vec4 &b, int plane);

// clip line with all 6 planes
bool ClipLine(Vec4 &a, Vec4 &b);

// point in or out the frustum ?
bool isInFrustum(const Vec4 &a, int plane);

// Đa giác trong không gian clip. Tam giác cắt qua 6 mặt phẳng, mỗi mặt thêm nhiều
// nhất một đỉnh, nên 9 chỗ là đủ, khỏi cần vector.
struct ClipPolygon {
  static const int MAX_VERTICES = 9;
  Vec4 vertices[MAX_VERTICES];
  int count = 0;
};

// cắt đa giác theo 6 mặt frustum (Sutherland-Hodgman), trả về false nếu nằm ngoài
bool clipPolygon(ClipPolygon &polygon);
#endif

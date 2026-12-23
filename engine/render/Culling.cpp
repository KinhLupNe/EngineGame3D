#include "engine/render/Culling.h"

// Khoảng cách tới một mặt của khung nhìn, dương là nằm trong.
// Mặt 0-5: trái, phải, dưới, trên, gần, xa.
static float planeDistance(const Vec4 &p, int plane) {
  switch (plane) {
  case 0:
    return p.w + p.x;
  case 1:
    return p.w - p.x;
  case 2:
    return p.w + p.y;
  case 3:
    return p.w - p.y;
  case 4:
    return p.w + p.z;
  default:
    return p.w - p.z;
  }
}

// Giao điểm của cạnh với mặt cắt. Luôn tính từ đỉnh trong ra đỉnh ngoài: hai tam giác
// chung một cạnh sẽ ra đúng cùng một điểm, không hở kẽ.
static ClipVertex intersect(const ClipVertex &inside, float insideDistance,
                            const ClipVertex &outside, float outsideDistance) {
  const float t = insideDistance / (insideDistance - outsideDistance);
  return {inside.position + (outside.position - inside.position) * t,
          inside.b + (outside.b - inside.b) * t, inside.c + (outside.c - inside.c) * t};
}

static void clipWithPlane(ClipPolygon &polygon, int plane) {
  ClipPolygon result;
  for (int i = 0; i < polygon.count; i++) {
    const ClipVertex &a = polygon.vertices[i];
    const ClipVertex &b = polygon.vertices[(i + 1) % polygon.count];
    const float da = planeDistance(a.position, plane);
    const float db = planeDistance(b.position, plane);
    if (da >= 0 && db < 0)
      result.vertices[result.count++] = intersect(a, da, b, db);
    else if (da < 0 && db >= 0)
      result.vertices[result.count++] = intersect(b, db, a, da);
    if (db >= 0)
      result.vertices[result.count++] = b;
  }
  polygon = result;
}

bool clipPolygon(ClipPolygon &polygon) {
  int outsideAny = 0;
  int outsideAll = ~0;
  for (int i = 0; i < polygon.count; i++) {
    int code = 0;
    for (int plane = 0; plane < 6; plane++)
      if (planeDistance(polygon.vertices[i].position, plane) < 0)
        code |= 1 << plane;
    outsideAny |= code;
    outsideAll &= code;
  }
  if (outsideAll != 0)
    return false; // mọi đỉnh cùng nằm ngoài một mặt

  // Mặt nào không có đỉnh nằm ngoài thì bỏ qua, nên hầu hết tam giác không phải cắt.
  for (int plane = 0; plane < 6 && polygon.count >= 3; plane++)
    if (outsideAny & (1 << plane))
      clipWithPlane(polygon, plane);
  return polygon.count >= 3;
}

#include "engine/render/Culling.h"
// tính bitmark của vector
int computeClipCode(const Vec4 &a) {
  int code = 0;
  if (a.x < -a.w)
    code = code | 1 << 0;
  if (a.x > a.w)
    code = code | 1 << 1;
  if (a.y < -a.w)
    code = code | 1 << 2;
  if (a.y > a.w)
    code = code | 1 << 3;
  if (a.z < -a.w)
    code = code | 1 << 4;
  if (a.z > a.w)
    code = code | 1 << 5;

  return code;
}

// is culling ?
bool linePrimitiveCulling(Vec4 a, Vec4 b) {
  int codeA = computeClipCode(a);
  int codeB = computeClipCode(b);

  if ((codeA & codeB) != 0) {
    return true; // bị culling
  }
  return false; // không bị culling̣̣(nằm trong hoặc bị cắt)
}

// 2 điểm nằm ở phía ngoài thì trả về false;
// 2 điểm nằm ở phía trong hoặc cắt thì trả về true, đồng thơi cập nhât tọa độ
// mới
//
bool clipLineOnePlane(Vec4 &a, Vec4 &b, int plane) {
  float fa, fb;
  switch (plane) {
    case 1:
      fa = a.x + a.w;
      fb = b.x + b.w;
      break;
    case 2:
      fa = a.x - a.w;
      fb = b.x - b.w;
      break;
    case 3:
      fa = a.y + a.w;
      fb = b.y + b.w;
      break;
    case 4:
      fa = a.y - a.w;
      fb = b.y - b.w;
      break;
    case 5:
      fa = a.z + a.w;
      fb = b.z + b.w;
      break;
    case 6:
      fa = a.z - a.w;
      fb = b.z - b.w;
      break;
  }
  bool isNegPlane = (plane % 2 == 1);
  if (isNegPlane) {
    if (fa >= 0 && fb >= 0)
      return true; // ca 2 o trong
    if (fa < 0 && fb < 0)
      return false; // ca 2 o ngoai
  } else {
    if (fa <= 0 && fb <= 0)
      return true; // ca 2 o trong
    if (fa > 0 && fb > 0)
      return false; // ca 2 o ngoai
  }
  float t = fa / (fa - fb);
  // cat: tim diem moi, cap nhat
  Vec4 P = Vec4(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y),
                a.z + t * (b.z - a.z), a.w + t * (b.w - a.w));
  if (isNegPlane) {
    if (fa < 0)
      a = P;
    else
      b = P;
  } else {
    if (fa > 0)
      a = P;
    else
      b = P;
  }
  return true; // hoan thien cat, 2 diem o trong
}

// trả về false nếu nó nằm ngoài
// trả về true vơi các trường hợp còn lại;

// clip line with all 6 planes
bool ClipLine(Vec4 &a, Vec4 &b) {
  for (int i = 1; i <= 6; i++) {
    if (!clipLineOnePlane(a, b, i)) {
      return false; // no nam ngoai roi cu oi
    }
  }
  return true; // hoan thanh viec cat
}

bool isInFrustum(const Vec4 &a, int plane) {
  switch (plane) {
    case 1:
      return (a.x >= -a.w);
    case 2:
      return (a.x <= a.w);
    case 3:
      return (a.y >= -a.w);
    case 4:
      return (a.y <= a.w);
    case 5:
      return (a.z >= -a.w);
    case 6:
      return (a.z <= a.w);
  }
  return false;
}

static void clipPolygonWithPlane(ClipPolygon &polygon, int plane) {
  ClipPolygon result;
  for (int i = 0; i < polygon.count; i++) {
    Vec4 a = polygon.vertices[i];
    Vec4 b = polygon.vertices[(i + 1) % polygon.count];

    const bool aInside = isInFrustum(a, plane);
    const bool bInside = isInFrustum(b, plane);
    if (aInside && bInside) {
      // cả 2 điểm đều nằm trong thì thêm b
      result.vertices[result.count++] = b;
    } else if (aInside) {
      // a trong, b ngoài: thêm giao điểm
      clipLineOnePlane(a, b, plane);
      result.vertices[result.count++] = b;
    } else if (bInside) {
      // a ngoài, b trong: thêm giao điểm rồi thêm b
      clipLineOnePlane(a, b, plane);
      result.vertices[result.count++] = a;
      result.vertices[result.count++] = b;
    }
  }
  polygon = result;
}

bool clipPolygon(ClipPolygon &polygon) {
  int outsideAny = 0;
  int outsideAll = ~0;
  for (int i = 0; i < polygon.count; i++) {
    const int code = computeClipCode(polygon.vertices[i]);
    outsideAny |= code;
    outsideAll &= code;
  }
  if (outsideAll != 0)
    return false; // mọi đỉnh cùng nằm ngoài một mặt

  // Bit k của mã ứng với mặt k + 1. Mặt nào không có đỉnh nằm ngoài thì bỏ qua,
  // nên hầu hết tam giác không phải cắt lần nào.
  for (int plane = 1; plane <= 6 && polygon.count >= 3; plane++) {
    if (outsideAny & (1 << (plane - 1)))
      clipPolygonWithPlane(polygon, plane);
  }
  return polygon.count >= 3;
}

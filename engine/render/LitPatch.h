#ifndef LIT_PATCH_H
#define LIT_PATCH_H
#include "engine/math/Math.h"
#include <cstdint>

// Một mảnh bề mặt đang được đèn chiếu thẳng vào. Nó hắt ánh sáng ra xung quanh,
// coi như một bóng đèn yếu mang màu của bề mặt.
struct LitPatch {
  Vec3 position;
  uint32_t triangle; // số thứ tự tam giác trong cả cảnh
  Vec3 light;        // tổng ánh sáng rơi lên mảnh = độ sáng x diện tích hứng sáng
  float area;
};
#endif

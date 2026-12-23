#ifndef DAY_CYCLE_H
#define DAY_CYCLE_H
#include "engine/render/Render.h"

// Chỉnh mặt trời, ánh sáng nền và bầu trời theo giờ trong ngày, từ 0 tới 24.
// 6 giờ mặt trời mọc, 12 giờ đứng bóng, 18 giờ lặn. Ban đêm trăng soi thay mặt trời.
void setTimeOfDay(Render &render, float hour);
#endif

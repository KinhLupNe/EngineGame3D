#ifndef GAME_HOLD_H
#define GAME_HOLD_H
#include <string>

// Các cửa sổ công cụ cùng điều khiển việc game chạy hay đứng
struct GameHold {
  bool held = false;     // game và hẹn giờ đứng yên
  bool wantStep = false; // cho đi đúng một bước rồi lại đứng
  std::string error;     // vì sao phải dừng, trống là không có lỗi
};
#endif

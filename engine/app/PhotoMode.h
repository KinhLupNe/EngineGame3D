/**
 * @file PhotoMode.h
 * @brief Chế độ chụp ảnh, game nào cũng có: thời gian đứng lại, camera bay tự do, vẽ bằng cách
 * dò tia nên có gương, thủy tinh, bóng mềm
 */
#ifndef PHOTO_MODE_H
#define PHOTO_MODE_H
#include "engine/app/Game.h"

class PhotoMode {
private:
  bool active = false;
  Camera camera;               // bay riêng, camera của game giữ nguyên
  Camera *gameCamera = nullptr;
  bool wasSilent = false;      // game đã tự tắt tiếng từ trước
  bool onGpu = true;           // đang xin tính bằng card hay CPU
  float middle = 5;            // vật ở giữa màn hình cách bao xa

  void begin(Engine &engine);

  // đưa cài đặt ống kính vào bộ dò tia
  void applySettings(Engine &engine);

public:
  bool isActive() const { return active; }

  void enter(Engine &engine);

  void leave(Engine &engine);

  // mỗi bước, thay cho game
  void update(Engine &engine);
};
#endif

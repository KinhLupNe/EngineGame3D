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
  bool lens = false;           // làm mờ những gì không nằm ở điểm giữa

  void focus(Engine &engine);

public:
  bool isActive() const { return active; }

  void enter(Engine &engine);

  void leave(Engine &engine);

  // mỗi bước, thay cho game
  void update(Engine &engine);

  void drawHint(Engine &engine, Canvas &canvas, const Font &font) const;
};
#endif

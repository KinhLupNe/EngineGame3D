/**
 * @file Editor.h
 * @brief Cửa sổ biên tập, chạy song song với game: cây cảnh, thuộc tính, kho vật liệu
 * @detail Bấm F12 trong bất kỳ game nào, hoặc mở game với --editor. Sửa gì thấy ngay trong game.
 * Vật thêm ở đây thuộc về engine.stage, lưu được ra file. Vật do code tạo cũng xem và sửa thử
 * được, nhưng không lưu.
 */
#ifndef EDITOR_H
#define EDITOR_H
#include "engine/app/Game.h"
#include "engine/editor/GameHold.h"

class Editor {
private:
  struct Impl; // giấu windows.h, Direct3D và Dear ImGui
  std::unique_ptr<Impl> impl;

public:
  // startHeld: mở lên là đứng yên chờ, bấm Chạy mới chạy
  Editor(Engine &engine, GameHold &hold, const std::wstring &title, bool startHeld);

  ~Editor();

  // false khi người dùng đã đóng
  bool isOpen() const;

  // nhận chuột, phím của riêng cửa sổ này
  void poll();

  // true: game và hẹn giờ phải đứng yên ở bước này
  bool holdsGame();

  // Gọi sau khi khung hình của game đã đưa ra màn hình, vì nó có thể vẽ lại cảnh từ góc nhìn khác
  void draw();
};
#endif

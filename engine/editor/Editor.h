/**
 * @file Editor.h
 * @brief Cửa sổ biên tập, chạy song song với game: cây cảnh, thuộc tính, kho vật liệu, nhật ký lỗi
 * @detail Bấm F12 trong bất kỳ game nào, hoặc mở game với --editor. Sửa gì thấy ngay trong game.
 * Vật thêm ở đây thuộc về engine.stage, lưu được ra file. Vật do code tạo cũng xem và sửa thử
 * được, nhưng không lưu.
 */
#ifndef EDITOR_H
#define EDITOR_H
#include "engine/app/Game.h"

class Editor {
private:
  struct Impl; // giấu windows.h, Direct3D và Dear ImGui
  std::unique_ptr<Impl> impl;

public:
  // startHeld: mở lên là đứng yên chờ, bấm Chạy mới chạy
  Editor(Engine &engine, const std::wstring &title, bool startHeld);

  ~Editor();

  // false khi người dùng đã đóng
  bool isOpen() const;

  // nhận chuột, phím của riêng cửa sổ này
  void poll();

  // true: game và hẹn giờ phải đứng yên ở bước này
  bool holdsGame();

  // có lỗi trong game: dừng lại cho người dùng xem thay vì thoát
  void stopOnError(const std::string &message);

  // Gọi sau khi khung hình của game đã đưa ra màn hình, vì nó có thể vẽ lại cảnh từ góc nhìn khác
  void draw();
};
#endif

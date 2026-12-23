
#include "games/hust/Game.h"
#include <chrono>
#include <conio.h>
#define WIN32_LEAN_AND_MEAN // bỏ phần windows.h có kiểu byte trùng với std::byte
#include <windows.h>

#include "engine/platform/UtilitiesManager.h" // cần windows.h ở trước
using namespace std;

// thông số màn hình
#define WIDTH 200
#define HEIGHT 70
// TODO ray-casting

int main() {
  // khởi tạo game
  Game game = Game();
  hide_cursor();

  // Xử lý fps tối ưu hiệu năng
  const double FPS_SET = 60.0;
  const double UPS_SET = 60.0;
  const double timePerFrame = 1e9 / FPS_SET;
  const double timePerUpdate = 1e9 / UPS_SET;

  // Thời điểm bắt đầu vòng lặp
  auto previousTime = std::chrono::high_resolution_clock::now();

  double deltaU = 0.0;
  double deltaF = 0.0;

  // Game lopp / Vàng lặp game
  while (true) {
    // FPS UPS/ xử lý fps ps
    auto currentTime = std::chrono::high_resolution_clock::now();
    double elapsed =
        std::chrono::duration<double, std::nano>(currentTime - previousTime)
            .count();
    previousTime = currentTime;

    deltaU += elapsed / timePerUpdate;
    deltaF += elapsed / timePerFrame;

    // logic update / nơi logic của game cập nhật
    if (deltaU >= 1.0) {
      game.updateLogic();
      deltaU -= 1.0;
    }
    // render update / nơi hiển thị
    if (deltaF >= 1.0) {
      game.updateRender();
      deltaF -= 1.0;
    }

    // theo chatGPT bảo cho máy nghỉ 1ms để khỏi quá tải, mất ổn dinh//
    Sleep(1);
  }

  return 0;
}

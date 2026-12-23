
#include "games/hust/Game.h"
#include "engine/platform/FixedStep.h"
#include <chrono>
#define WIN32_LEAN_AND_MEAN // bỏ phần windows.h có kiểu byte trùng với std::byte
#include <windows.h>

#include "engine/platform/UtilitiesManager.h" // cần windows.h ở trước
// TODO ray-casting

int main() {
  Game game;
  hide_cursor();

  FixedStep clock(60.0);
  auto previousTime = std::chrono::steady_clock::now();

  // Game loop / Vòng lặp game
  while (true) {
    const auto currentTime = std::chrono::steady_clock::now();
    const int steps = clock.advance(
        std::chrono::duration<double>(currentTime - previousTime).count());
    previousTime = currentTime;

    for (int i = 0; i < steps; i++)
      game.updateLogic();
    // logic có thay đổi thì mới cần vẽ lại
    if (steps > 0)
      game.updateRender();

    Sleep(1); // nhường CPU cho máy
  }
}

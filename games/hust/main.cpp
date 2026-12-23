#include "engine/platform/FixedStep.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/WindowDisplay.h"
#include "games/hust/Game.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
// TODO ray-casting

// hust.exe             : hiện cả cửa sổ lẫn terminal
// hust.exe --window    : chỉ cửa sổ
// hust.exe --terminal  : chỉ terminal
// thêm --ascii         : terminal dùng ký tự thay cho ô màu (đang chơi bấm c để đổi)
// thêm --hour=21       : bắt đầu lúc 21 giờ trong game
// thêm --here          : dùng luôn terminal đang gõ lệnh, không mở cái mới chữ nhỏ
int main(int argc, char **argv) {
  const auto has = [&](const char *option) {
    for (int i = 1; i < argc; i++)
      if (std::strcmp(argv[i], option) == 0)
        return true;
    return false;
  };

  if (!has("--window") && !has("--here")) {
    std::wstring arguments = L"--here";
    for (int i = 1; i < argc; i++)
      arguments += L' ' + std::wstring(argv[i], argv[i] + std::strlen(argv[i]));
    if (openOwnTerminal(arguments))
      return 0;
  }

  float hour = 9;
  for (int i = 1; i < argc; i++)
    if (std::strncmp(argv[i], "--hour=", 7) == 0)
      hour = static_cast<float>(std::atof(argv[i] + 7));
  Game game(hour);
  const FrameBuffer &frame = game.getGameRender().getRenderer().getFrameBuffer();

  std::unique_ptr<WindowDisplay> window;
  std::unique_ptr<TerminalDisplay> terminal;
  if (!has("--terminal"))
    window = std::make_unique<WindowDisplay>(L"HUST", frame.getWidth(), frame.getHeight());
  if (!has("--window")) {
    terminal = std::make_unique<TerminalDisplay>(
        has("--ascii") ? TerminalMode::ASCII : TerminalMode::COLOR, frame.getWidth(),
        frame.getHeight());
  }
  std::vector<Display *> displays;
  if (window)
    displays.push_back(window.get());
  if (terminal)
    displays.push_back(terminal.get());

  const auto hasMouse = [&] {
    for (const Display *display : displays)
      if (display->hasMouse())
        return true;
    return false;
  };

  Input input;
  using Clock = std::chrono::steady_clock;
  FixedStep clock(60.0);
  auto previousTime = Clock::now();
  auto titleTime = previousTime;

  // Game loop / Vòng lặp game
  bool running = true;
  while (running) {
    const auto currentTime = Clock::now();
    const int steps =
        clock.advance(std::chrono::duration<double>(currentTime - previousTime).count());
    previousTime = currentTime;
    if (steps == 0) { // chưa tới nhịp kế tiếp
      std::this_thread::sleep_for(std::chrono::milliseconds(1)); // nhường CPU cho máy
      continue;
    }

    for (Display *display : displays) {
      display->poll(input);
      running = running && display->isOpen();
    }
    // Esc: đang giữ chuột thì thả chuột ra, bấm lần nữa mới thoát
    if (input.takePress(Key::Escape)) {
      const bool mouseHeld = hasMouse();
      for (Display *display : displays)
        display->releaseMouse();
      running = running && mouseHeld;
    }
    if (input.takePress(Key::C) && terminal)
      terminal->toggleMode();

    for (int i = 0; i < steps; i++) {
      game.updateLogic(input);
      input.endStep();
    }
    game.updateRender();
    for (Display *display : displays)
      display->show(frame);

    if (currentTime - titleTime >= std::chrono::seconds(1)) {
      const std::wstring hint = hasMouse() ? L" hình/giây - Esc để thả chuột"
                                           : L" hình/giây - bấm chuột vào đây để nhìn quanh";
      for (Display *display : displays)
        display->setTitle(L"HUST - " + std::to_wstring(display->takeShownFrames()) + hint);
      titleTime = currentTime;
    }
  }
}

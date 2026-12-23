#include "engine/app/Game.h"
#include "engine/platform/FixedStep.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/WindowDisplay.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>

std::optional<std::string> Engine::option(const std::string &name) const {
  for (const std::string &text : options) {
    if (text == name)
      return "";
    if (text.starts_with(name + "="))
      return text.substr(name.size() + 1);
  }
  return std::nullopt;
}

static void play(const GameConfig &config, Engine &engine, Game &game) {
  const bool hasWindow = !engine.option("--terminal"), hasTerminal = !engine.option("--window");
  // chỉ có terminal thì vẽ đúng cỡ nó hiện luôn, vừa nhanh vừa đẹp hơn vẽ to rồi thu nhỏ
  // console cũ của Windows in chữ nhiều màu rất chậm, nên chỉ hiện một nửa mỗi chiều
  const int shrink = engine.option("--gpu-console") ? 1 : 2;
  int width = hasWindow ? config.width : config.width / shrink;
  int height = hasWindow ? config.height : config.height / shrink;
  if (const auto text = engine.option("--size"))
    if (std::sscanf(text->c_str(), "%dx%d", &width, &height) != 2 || width < 16 || height < 16 ||
        width > 4096 || height > 4096)
      throw std::invalid_argument("--size phải có dạng 320x180");
  engine.render = Render(width, height);
  engine.step = 1 / config.stepsPerSecond;
  game.start(engine);
  const FrameBuffer &frame = engine.render.getFrameBuffer();

  std::unique_ptr<WindowDisplay> window;
  std::unique_ptr<TerminalDisplay> terminal;
  if (hasWindow)
    window = std::make_unique<WindowDisplay>(config.title, frame.getWidth(), frame.getHeight());
  if (hasTerminal)
    terminal = std::make_unique<TerminalDisplay>(
        engine.option("--ascii") ? TerminalMode::ASCII : TerminalMode::COLOR, hasWindow ? shrink : 1);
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

  using Clock = std::chrono::steady_clock;
  FixedStep clock(config.stepsPerSecond);
  auto previousTime = Clock::now();
  auto titleTime = previousTime;

  // Game loop / Vòng lặp game
  while (engine.running) {
    const auto currentTime = Clock::now();
    const int steps =
        clock.advance(std::chrono::duration<double>(currentTime - previousTime).count());
    previousTime = currentTime;
    if (steps == 0) { // chưa tới nhịp kế tiếp
      std::this_thread::sleep_for(std::chrono::milliseconds(1)); // nhường CPU cho máy
      continue;
    }

    for (Display *display : displays) {
      display->poll(engine.input);
      engine.running = engine.running && display->isOpen();
    }
    // Esc: đang giữ chuột thì thả chuột ra, bấm lần nữa mới thoát
    if (engine.input.takePress(Key::Escape)) {
      const bool mouseHeld = hasMouse();
      for (Display *display : displays)
        display->releaseMouse();
      engine.running = engine.running && mouseHeld;
    }
    if (engine.input.takePress(Key::F1) && terminal)
      terminal->toggleMode();
    if (engine.input.takePress(Key::F2)) {
      // cỡ kế tiếp lớn hơn cỡ đang dùng, hết thì quay về nhỏ nhất
      static const int SIZES[][2] = {{160, 90}, {214, 120}, {320, 180}, {480, 270}};
      const int *next = SIZES[0];
      for (const auto &size : SIZES)
        if (size[0] > frame.getWidth()) {
          next = size;
          break;
        }
      engine.render.resize(next[0], next[1]);
      if (Camera *camera = engine.render.getScene().get_camera())
        camera->aspect = engine.getAspect();
    }

    for (int i = 0; i < steps; i++) {
      game.update(engine);
      engine.input.endStep();
    }
    engine.render.drawFrame();
    for (Display *display : displays)
      display->show(frame);

    if (currentTime - titleTime >= std::chrono::seconds(1)) {
      const std::wstring hint = hasMouse() ? L" hình/giây - Esc để thả chuột"
                                           : L" hình/giây - bấm chuột vào đây để nhìn quanh";
      for (Display *display : displays)
        display->setTitle(config.title + L" " + std::to_wstring(frame.getWidth()) + L"x" +
                          std::to_wstring(frame.getHeight()) + L" (F2 đổi) - " + std::to_wstring(display->takeShownFrames()) + hint);
      titleTime = currentTime;
    }
  }
}

int runGame(int argc, char **argv, const GameConfig &config, Game &game) {
  Engine engine;
  engine.options.assign(argv + 1, argv + argc);
  if (!engine.option("--window") && !engine.option("--here")) {
    std::wstring arguments = L"--here";
    for (const std::string &text : engine.options)
      arguments += L' ' + std::wstring(text.begin(), text.end());
    if (openOwnTerminal(arguments))
      return 0;
  }
  try {
    play(config, engine, game);
  } catch (const std::exception &error) {
    showError(config.title, error.what());
    return 1;
  }
  return 0;
}

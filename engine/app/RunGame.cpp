#include "engine/app/Game.h"
#include "engine/app/PhotoMode.h"
#include "engine/editor/Editor.h"
#include "engine/platform/CrashHandler.h"
#include "engine/platform/Log.h"
#include "engine/platform/FixedStep.h"
#include "engine/platform/ImageFile.h"
#include "engine/platform/Profiler.h"
#include "engine/platform/TerminalDisplay.h"
#include "engine/platform/WindowDisplay.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <thread>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

static std::optional<std::string> findOption(const std::vector<std::string> &options,
                                             const std::string &name) {
  for (const std::string &text : options) {
    if (text == name)
      return "";
    if (text.starts_with(name + "="))
      return text.substr(name.size() + 1);
  }
  return std::nullopt;
}

Engine::Engine(std::vector<std::string> given)
  : audio(findOption(given, "--mute") ? Audio::Output::NONE : Audio::Output::SPEAKERS),
    options(std::move(given)) {
}

std::optional<std::string> Engine::option(const std::string &name) const {
  return findOption(options, name);
}

void Engine::change(std::unique_ptr<Game> next) { this->next = std::move(next); }

// Bảng soi lỗi ở góc trên trái
static void drawDebug(Engine &engine, Canvas &canvas, const Font &font) {
  const auto &entries = Profiler::get().getEntries();
  const Scene &scene = engine.render.getScene();
  size_t triangles = 0, particles = 0;
  for (const Model *model : scene.get_models())
    if (model->mesh)
      triangles += model->mesh->indices.size() / 3;
  for (const Particles *cloud : scene.get_particles())
    particles += cloud->getParticles().size();
  std::vector<std::pair<std::string, std::string>> rows;
  for (const Profiler::Entry &entry : entries) {
    char number[32];
    std::snprintf(number, sizeof(number), "%.1f ms", entry.shown);
    rows.emplace_back(entry.name, number);
  }
  rows.emplace_back("vật", std::to_string(scene.get_models().size()));
  rows.emplace_back("tam giác", std::to_string(triangles));
  rows.emplace_back("đèn đang bật", std::to_string(scene.get_lights().size()));
  rows.emplace_back("hạt", std::to_string(particles));
  rows.emplace_back("tiếng", std::to_string(engine.audio.getVoiceCount()));

  int left = 0, right = 0;
  for (const auto &[name, value] : rows) {
    left = (std::max)(left, font.measure(name));
    right = (std::max)(right, font.measure(value));
  }
  // khung hình thấp thì ép các dòng sát lại cho đủ
  const int line = std::clamp((canvas.getHeight() - 5) / static_cast<int>(rows.size()), 8,
                              font.getLineHeight() - 2);
  const int width = left + right + 14;
  canvas.fillRect({0, 0, width, static_cast<int>(rows.size()) * line + 5}, {0, 0, 0}, 0.6f);
  for (size_t i = 0; i < rows.size(); i++) {
    const int y = 1 + static_cast<int>(i) * line;
    canvas.drawText(font, rows[i].first, 4, y, {{200, 210, 220}});
    canvas.drawText(font, rows[i].second, width - 4, y, {{255, 230, 120}, 1, true, Align::RIGHT});
  }
}

// Lưu khung hình vào thư mục Ảnh của người chơi, trả về dòng để báo lên màn hình
static std::string takePicture(const FrameBuffer &frame) {
  PWSTR pictures = nullptr;
  const HRESULT result = SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pictures);
  const std::filesystem::path folder =
      (SUCCEEDED(result) ? std::filesystem::path(pictures) : std::filesystem::temp_directory_path()) /
      "EngineGame3D";
  CoTaskMemFree(pictures);
  try {
    std::filesystem::create_directories(folder);
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", &local);
    std::filesystem::path path = folder / (std::string(stamp) + ".png");
    for (int i = 2; std::filesystem::exists(path); i++) // bấm hai lần trong một giây
      path = folder / (std::string(stamp) + " (" + std::to_string(i) + ").png");
    savePicture(path, frame, (std::max)(1, 1280 / frame.getWidth()));
  } catch (const std::exception &) {
    return "Không lưu được ảnh";
  }
  return "Đã lưu vào thư mục Ảnh";
}

static void play(const GameConfig &config, Engine &engine, Game &first) {
  const bool hasWindow = !engine.option("--terminal"), hasTerminal = !engine.option("--window");
  // chỉ có terminal thì vẽ đúng cỡ nó hiện luôn, vừa nhanh vừa đẹp hơn vẽ to rồi thu nhỏ
  // console cũ của Windows in chữ nhiều màu rất chậm, nên chỉ hiện một nửa mỗi chiều
  const int shrink = engine.option("--gpu-console") ? 1 : 2;
  int width = hasWindow ? config.width : config.width / shrink;
  int height = hasWindow ? config.height : config.height / shrink;
  if (engine.settings.width > 0) {
    width = engine.settings.width;
    height = engine.settings.height;
  }
  if (const auto text = engine.option("--size"))
    if (std::sscanf(text->c_str(), "%dx%d", &width, &height) != 2 || width < 16 || height < 16 ||
        width > 4096 || height > 4096)
      throw std::invalid_argument("--size phải có dạng 320x180");
  engine.render = Render(width, height);
  engine.step = 1 / config.stepsPerSecond;
  try {
    engine.materials.load(engine.assets.path("materials.json"));
  } catch (const std::exception &error) {
    Log::error(std::string("Không đọc được kho vật liệu: ") + error.what());
  }
  Game *game = &first;
  std::unique_ptr<Game> owned; // màn mở bằng change
  game->start(engine);
  std::shared_ptr<const Font> debugFont;
  const auto smallFont = [&]() -> const Font & {
    if (!debugFont)
      debugFont = engine.assets.font("tahoma.ttf", 10);
    return *debugFont;
  };
  PhotoMode photo;
  bool wantPicture = false;
  std::string notice; // dòng báo của engine, tự tắt sau hai giây
  std::chrono::steady_clock::time_point noticeEnd;

  const auto changeGame = [&] {
    owned.reset(); // màn cũ đi trước, để nó còn dọn được những gì nó thêm vào
    const FrameBuffer &old = engine.render.getFrameBuffer();
    engine.render = Render(old.getWidth(), old.getHeight());
    engine.timers.clear();
    engine.audio.stopAll();
    engine.stage.clear();
    engine.shortcuts.clear();
    engine.speed = 1;
    engine.paused = false;
    owned = std::move(engine.next);
    game = owned.get();
    game->start(engine);
  };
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

  // đổi độ phân giải bằng F2 hay trong bảng Cài đặt đều qua đây
  int wantedWidth = engine.settings.width, wantedHeight = engine.settings.height;
  const auto followSize = [&] {
    const Settings &s = engine.settings;
    if (s.width <= 0 || (s.width == wantedWidth && s.height == wantedHeight))
      return;
    wantedWidth = s.width;
    wantedHeight = s.height;
    engine.render.resize(s.width, s.height);
    if (Camera *camera = engine.render.getScene().get_camera())
      camera->aspect = engine.getAspect();
  };
  std::string savedSettings = engine.settings.toData().toText();
  const auto keepSettings = [&] {
    std::string now = engine.settings.toData().toText();
    if (now == savedSettings)
      return;
    savedSettings = std::move(now);
    try {
      saveData(savePath("settings.json"), engine.settings.toData());
    } catch (const std::exception &error) {
      Log::warn(std::string("Không lưu được cài đặt: ") + error.what());
    }
  };

  const auto hasMouse = [&] {
    for (const Display *display : displays)
      if (display->hasMouse())
        return true;
    return false;
  };

  std::unique_ptr<Editor> editor;
  const auto openEditor = [&](bool held) {
    for (Display *display : displays) {
      display->releaseMouse();
      display->waitForClick();
    }
    try {
      editor = std::make_unique<Editor>(engine, config.title, held);
    } catch (const std::exception &error) {
      Log::error(std::string("Không mở được cửa sổ biên tập: ") + error.what());
    }
  };
  if (engine.option("--editor") || (config.openEditor && !engine.option("--play")))
    openEditor(true);

  // Lỗi trong code của game: đang mở cửa sổ biên tập thì đứng lại cho xem, không thì thoát như cũ
  const auto guarded = [&](const char *where, auto work) {
    try {
      work();
    } catch (const std::exception &error) {
      // một lỗi một dòng nhật ký: chỗ gây lỗi nằm ngay dòng đầu, ai gọi nó thì ở các dòng sau
      std::string text = std::string("Lỗi trong ") + where + ": " + error.what();
      const std::string place = describeLastThrow();
      for (size_t at = 0; at < place.size();) {
        const size_t end = (std::min)(place.find('\n', at), place.size());
        const std::string line = place.substr(at, end - at);
        if (line.find("RunGame.cpp") != std::string::npos)
          break; // từ đây trở ra là vòng lặp của engine
        text += (at ? "\n   gọi từ " : "   ở ") + line;
        at = end + 1;
      }
      Log::error(text);
      if (!editor)
        throw;
      editor->stopOnError(error.what());
    }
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
    if (editor) {
      editor->poll();
      if (!editor->isOpen())
        editor.reset();
    }
    if (engine.input.takePress(Key::F12)) {
      if (editor)
        editor.reset();
      else
        openEditor(false);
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
    if (engine.input.takePress(Key::F3)) {
      engine.debug = !engine.debug;
      engine.render.setDebugLines({});
    }
    if (engine.input.takePress(Key::F4)) {
      if (photo.isActive())
        photo.leave(engine);
      else
        photo.enter(engine);
    }
    wantPicture = engine.input.takePress(Key::F5) || wantPicture;
    if (engine.input.takePress(Key::F6)) {
      engine.settings.rayTraced = !engine.settings.rayTraced;
      notice = engine.settings.rayTraced ? "Path tracing: bật" : "Path tracing: tắt";
      noticeEnd = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    }
    if (engine.input.takePress(Key::F2)) {
      // cỡ kế tiếp lớn hơn cỡ đang dùng, hết thì quay về nhỏ nhất
      static const int SIZES[][2] = {{160, 90}, {214, 120}, {320, 180}, {480, 270}};
      const int *next = SIZES[0];
      for (const auto &size : SIZES)
        if (size[0] > frame.getWidth()) {
          next = size;
          break;
        }
      engine.settings.width = next[0];
      engine.settings.height = next[1];
      wantedWidth = 0; // kể cả khi trùng cỡ đã lưu mà đang chạy bằng --size
    }

    followSize();
    if (engine.settings.rayTraced != engine.render.isLive() && !engine.render.setLive(engine.settings.rayTraced)) {
      engine.settings.rayTraced = false;
      notice = "Máy không có card màn hình phù hợp";
      noticeEnd = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    }
    engine.render.setLiveSmooth(engine.settings.photoSmooth);
    engine.audio.setMasterVolume(engine.settings.volume);

    {
      ProfileScope scope("game");
      for (int i = 0; i < steps; i++) {
        engine.step = engine.speed / config.stepsPerSecond;
        if (photo.isActive()) {
          photo.update(engine);
        } else if (editor && editor->holdsGame()) {
          // cửa sổ biên tập đang giữ, game đứng yên
        } else if (engine.paused) {
          guarded("updatePaused", [&] { game->updatePaused(engine); });
        } else {
          guarded("update", [&] {
            engine.timers.update(engine.step);
            game->update(engine);
            engine.stage.update(engine.step);
          });
        }
        engine.input.endStep();
        if (engine.next)
          changeGame();
      }
      if (const Camera *camera = engine.render.getScene().get_camera())
        engine.audio.setListener(camera->pos, camera->getForward(), camera->getUp());
      engine.audio.update(static_cast<float>(steps) / config.stepsPerSecond);
    }
    engine.render.drawFrame();
    {
      ProfileScope scope("chữ và ảnh");
      Canvas canvas(engine.render.getFrameBuffer());
      if (!photo.isActive())
        guarded("draw", [&] { game->draw(engine, canvas); });
      canvas.clearClip();
      if (wantPicture) { // trước khi engine viết chữ của mình lên
        notice = takePicture(engine.render.getFrameBuffer());
        noticeEnd = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        wantPicture = false;
      }
      if (engine.debug)
        drawDebug(engine, canvas, smallFont());
      if (std::chrono::steady_clock::now() < noticeEnd)
        canvas.drawText(smallFont(), notice, canvas.getWidth() / 2, 6,
                        {{255, 226, 120}, 1, true, Align::CENTER});
    }
    {
      ProfileScope scope("đưa ra màn hình");
      for (Display *display : displays)
        display->show(frame);
    }
    if (editor) {
      ProfileScope scope("cửa sổ biên tập");
      editor->draw();
    }
    Profiler::get().endFrame(static_cast<double>(steps) / config.stepsPerSecond);

    if (currentTime - titleTime >= std::chrono::seconds(1)) {
      keepSettings();
      std::wstring hint = hasMouse() ? L"Esc thả chuột" : L"bấm chuột để nhìn quanh";
      if (const PathTracer *tracer = engine.render.getPhoto())
        hint = L"Chụp ảnh, lượt " + std::to_wstring(tracer->getPasses()) + L", F4 thoát";
      for (Display *display : displays)
        display->setTitle(config.title + L" " + std::to_wstring(frame.getWidth()) + L"x" +
                          std::to_wstring(frame.getHeight()) + L" - " + std::to_wstring(display->takeShownFrames()) +
                          L" hình/giây - " + hint + L" - F12 xem phím tắt");
      titleTime = currentTime;
    }
  }
  keepSettings();
}

int runGame(int argc, char **argv, const GameConfig &config, Game &game) {
  const std::vector<std::string> options(argv + 1, argv + argc);
  if (!findOption(options, "--window") && !findOption(options, "--here")) {
    std::wstring arguments = L"--here";
    for (const std::string &text : options)
      arguments += L' ' + std::wstring(text.begin(), text.end());
    if (openOwnTerminal(arguments))
      return 0;
  }
  try {
    const std::filesystem::path log = savePath("log.txt");
    Log::openFile(log);
    installCrashHandler(log.parent_path());
  } catch (const std::exception &) {
    // không ghi được nhật ký ra file thì vẫn chơi được
  }
  // Mặc định Windows ngủ mỗi lần cả 15 ms, khung hình sẽ cái nhanh cái chậm
  timeBeginPeriod(1);
  try {
    Engine engine(options);
    try {
      if (const auto saved = loadData(savePath("settings.json")))
        engine.settings = Settings::fromData(*saved);
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được cài đặt, dùng mặc định: ") + error.what());
    }
    Log::info("Mở game" + (engine.audio.isSilent() ? std::string(", không ra tiếng") : std::string()));
    play(config, engine, game);
    Log::info("Đóng game bình thường");
  } catch (const std::exception &error) {
    Log::error(std::string("Game phải dừng: ") + error.what());
    showError(config.title, error.what());
    return 1;
  }
  return 0;
}

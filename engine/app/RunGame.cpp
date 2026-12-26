#include "engine/app/Game.h"
#include "engine/app/PhotoMode.h"
#include "engine/app/Replay.h"
#include "engine/editor/Editor.h"
#include "engine/editor/LogWindow.h"
#include "engine/platform/AssetPath.h"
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
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <utility>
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

void Engine::open(const std::string &stage) {
  nextStage = stage;
  nextProgress.reset();
}

void Engine::resume(const Data &progress) {
  nextProgress = progress;
  nextStage.reset();
}

// thay cho màn không mở được, để cửa sổ công cụ còn sống mà xem lỗi
class BrokenGame : public Game {
  Camera camera;

  void start(Engine &engine) override {
    engine.render.getScene().set_camera(&camera);
    engine.render.setBackground({40, 0, 40});
  }

  void update(Engine &) override {}
};

// Lưu khung hình vào thư mục Ảnh của người chơi, trả về dòng để báo lên màn hình
static std::string takePicture(const FrameBuffer &frame) {
  PWSTR pictures = nullptr;
  const HRESULT result = SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pictures);
  const std::filesystem::path folder = SUCCEEDED(result) ? std::filesystem::path(pictures) / "EngineGame3D" : "";
  CoTaskMemFree(pictures);
  if (folder.empty())
    return "Không tìm thấy thư mục Ảnh";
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

// Khung hình nào khựng hẳn thì ghi vào nhật ký, kèm phần việc tốn nhất, để sau này còn lần ra
// --times: mấy giây cuối mỗi phần tốn bao nhiêu mili giây mỗi khung, để so trước và sau khi sửa
static void printTimes() {
  const auto &history = Profiler::get().getHistory();
  const auto &entries = Profiler::get().getEntries();
  if (history.empty())
    return;
  std::vector<float> sums(entries.size()), whole;
  for (const Profiler::Frame &frame : history) {
    whole.push_back(frame.interval);
    for (size_t i = 0; i < frame.parts.size(); i++)
      sums[i] += frame.parts[i];
  }
  std::sort(whole.begin(), whole.end());
  std::printf("%zu khung, giữa %.1f ms, 5%% chậm nhất từ %.1f ms\n", whole.size(), whole[whole.size() / 2], whole[whole.size() * 95 / 100]);
  for (size_t i = 0; i < entries.size(); i++)
    if (sums[i] / whole.size() >= 0.05f)
      std::printf("  %6.2f  %s\n", sums[i] / whole.size(), entries[i].name.c_str());
}

static void reportSlowFrame() {
  using Clock = std::chrono::steady_clock;
  static auto quietUntil = Clock::now();
  const auto now = Clock::now();
  const Profiler::Frame &frame = Profiler::get().getHistory().back();
  if (frame.interval < 60 || now < quietUntil)
    return;
  quietUntil = now + std::chrono::seconds(5);
  const auto worst = std::max_element(frame.parts.begin(), frame.parts.end());
  char text[256];
  if (worst != frame.parts.end() && *worst > frame.interval * 0.3f)
    std::snprintf(text, sizeof(text), "Khựng %.0f ms, tốn nhất là \"%s\" %.0f ms", frame.interval,
                  Profiler::get().getEntries()[worst - frame.parts.begin()].name.c_str(), *worst);
  else
    std::snprintf(text, sizeof(text), "Khựng %.0f ms, game không tính nhiều, chắc máy bận",
                  frame.interval);
  Log::warn(text);
}

// Mỗi game có hai file chạy từ cùng một mã, chỉ khác loại ghi trong file: loại console thì hiện trong
// terminal, loại cửa sổ thì hiện trong cửa sổ đồ họa
static bool isWindowProgram() {
  const auto *start = reinterpret_cast<const std::byte *>(GetModuleHandleW(nullptr));
  const auto *header = reinterpret_cast<const IMAGE_NT_HEADERS *>(start + reinterpret_cast<const IMAGE_DOS_HEADER *>(start)->e_lfanew);
  return header->OptionalHeader.Subsystem == IMAGE_SUBSYSTEM_WINDOWS_GUI;
}

static bool wantsTerminal(const std::vector<std::string> &options) {
  return !findOption(options, "--headless") && (findOption(options, "--terminal") || (!findOption(options, "--window") && !isWindowProgram()));
}

static bool wantsWindow(const std::vector<std::string> &options) {
  return !findOption(options, "--headless") && (findOption(options, "--window") || !wantsTerminal(options));
}

static void play(const GameConfig &config, Engine &engine, std::unique_ptr<Game> game, ReplayPlayer *player) {
  const bool hasWindow = wantsWindow(engine.options), hasTerminal = wantsTerminal(engine.options);
  const bool tools = isDeveloping() || config.playerTools || engine.option("--tools");
  if (DWORD other; !hasTerminal && GetConsoleProcessList(&other, 1) == 1)
    FreeConsole(); // Windows tự mở một console trống cho riêng mình, không ai cần nó
  if (!tools)
    engine.settings.logWindow = false;
  int width = config.width, height = config.height;
  engine.settings.rayTraced = engine.option("--path-tracing").has_value();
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
  engine.assets.setAudio(&engine.audio);
  engine.stage.loadPrefabs();
  engine.assets.watch(engine.assets.path("materials.json"), "vật liệu",
                      [&engine] { engine.materials.load(engine.assets.path("materials.json")); }, true);
  const std::filesystem::path tuningFile = engine.assets.path("chinh-so.json");
  const auto readTuning = [&engine, tuningFile] { engine.tuning.fromData(loadData(tuningFile).value_or(Data())); };
  try {
    readTuning();
  } catch (const std::exception &error) {
    Log::error(std::string("Không đọc được bảng chỉnh số: ") + error.what());
  }
  engine.assets.watch(tuningFile, "chỉnh số", readTuning, true);
  std::optional<ReplayRecorder> recorder;
  if (const auto path = engine.option("--record"))
    recorder.emplace(std::filesystem::path(std::u8string(path->begin(), path->end())), config.saveName, config.stepsPerSecond, engine.options);
  const bool everyStep = engine.option("--every-step").has_value();
  int skipped = std::atoi(engine.option("--from").value_or("0").c_str()); // còn mấy nhịp phải chạy cho qua, không vẽ
  if (const auto path = engine.option("--capture-sound"))
    engine.audio.capture(std::filesystem::path(std::u8string(path->begin(), path->end())));
  engine.render.setLiveSamples(std::atoi(engine.option("--samples").value_or("0").c_str()));
  // Quay phim từng khung: vẽ xong thì báo cho chương trình quay, nó chụp xong mới đi tiếp. Máy chậm cũng không rớt khung.
  HANDLE frameReady = nullptr, frameTaken = nullptr;
  if (const auto name = engine.option("--lockstep")) {
    frameReady = CreateEventA(nullptr, FALSE, FALSE, (*name + "-ready").c_str());
    frameTaken = CreateEventA(nullptr, FALSE, FALSE, (*name + "-taken").c_str());
  }
  int frameNumber = 0;
  game->start(engine);
  int framesLeft = std::atoi(engine.option("--frames").value_or("0").c_str());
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

  const auto cleanUp = [&] {
    engine.assets.forgetSceneWatches();
    game.reset(); // màn cũ đi trước, để nó còn dọn được những gì nó thêm vào
    const FrameBuffer &old = engine.render.getFrameBuffer();
    engine.stage.abandonStep();
    engine.stage.clear(); // trước khi bỏ bộ vẽ cũ, vật của màn đang nằm trong đó
    engine.render = Render(old.getWidth(), old.getHeight());
    engine.stage.clearTypes();
    engine.timers.clear();
    engine.audio.stopAll();
    engine.audio.setPaused(false);
    engine.shortcuts.clear();
    engine.actions.clear();
    engine.stats.clear();
    engine.speed = 1;
    engine.paused = false;
    engine.nextStage.reset();
    engine.nextProgress.reset();
  };
  const FrameBuffer &frame = engine.render.getFrameBuffer();

  std::unique_ptr<WindowDisplay> window;
  std::unique_ptr<TerminalDisplay> terminal;
  if (hasWindow)
    window = std::make_unique<WindowDisplay>(config.title, frame.getWidth(), frame.getHeight());
  if (hasTerminal)
    terminal = std::make_unique<TerminalDisplay>(
        engine.option("--color") ? TerminalMode::COLOR : TerminalMode::ASCII, engine.option("--gpu-console").has_value(), engine.option("--fullscreen").has_value());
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
  std::string savedSettings = engine.settings.toData().toText(), savedKeys = engine.actions.toData().toText();
  const auto keepSettings = [&] {
    const auto keep = [](std::string &saved, const Data &data, const char *file) {
      std::string now = data.toText();
      if (now == saved)
        return;
      saved = std::move(now);
      try {
        saveData(savePath(file), data);
      } catch (const std::exception &error) {
        Log::warn(std::string("Không lưu được cài đặt: ") + error.what());
      }
    };
    keep(savedSettings, engine.settings.toData(), "settings.json");
    keep(savedKeys, engine.actions.toData(), "keys.json");
  };

  const auto hasMouse = [&] {
    for (const Display *display : displays)
      if (display->hasMouse())
        return true;
    return false;
  };

  GameHold hold;
  std::unique_ptr<Editor> editor;
  std::unique_ptr<LogWindow> logWindow;
  const auto openEditor = [&](bool held) {
    for (Display *display : displays) {
      display->releaseMouse();
      display->waitForClick();
    }
    try {
      editor = std::make_unique<Editor>(engine, hold, config.title, held);
      Profiler::get().skipFrames();
    } catch (const std::exception &error) {
      Log::error(std::string("Không mở được cửa sổ biên tập: ") + error.what());
    }
  };
  if (tools && (engine.option("--editor") || (config.openEditor && !engine.option("--play"))))
    openEditor(true);

  // đóng cửa sổ biên tập thì không còn gì giữ game lại nữa
  const auto closeEditor = [&] {
    editor.reset();
    if (hold.error.empty() || !logWindow)
      hold = {};
  };
  // mở hay đóng theo engine.settings.logWindow, để phím F3, nút trong cửa sổ biên tập và lần chơi
  // sau đều dùng chung một chỗ
  const auto followLogWindow = [&] {
    if (engine.settings.logWindow == (logWindow != nullptr))
      return;
    if (logWindow) {
      logWindow.reset();
      if (!editor)
        hold = {};
      return;
    }
    for (Display *display : displays) {
      display->releaseMouse();
      display->waitForClick();
    }
    try {
      logWindow = std::make_unique<LogWindow>(engine, hold, config.title);
      Profiler::get().skipFrames();
    } catch (const std::exception &error) {
      Log::error(std::string("Không mở được cửa sổ Log: ") + error.what());
      engine.settings.logWindow = false;
    }
  };

  // Lỗi trong code của game: đang mở cửa sổ công cụ thì đứng lại cho xem, không thì thoát như cũ
  const auto guarded = [&](const char *where, auto work) -> bool {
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
      if (!editor && !logWindow)
        throw;
      hold.held = true;
      hold.error = error.what();
      return false;
    }
    return true;
  };

  const auto changeGame = [&] {
    std::unique_ptr<Game> next = std::move(engine.next); // cleanUp không được đụng tới nó
    cleanUp();
    game = std::move(next);
    if (!guarded("start", [&] { game->start(engine); })) { // mới dựng dở, không chơi tiếp được
      cleanUp();
      game = std::make_unique<BrokenGame>();
      game->start(engine);
    }
    engine.assets.releaseUnused();
  };

  const auto openStage = [&] {
    engine.timers.clear();
    engine.audio.stopAll();
    if (const auto progress = std::exchange(engine.nextProgress, std::nullopt))
      engine.stage.resume(*progress);
    else
      engine.stage.load(*std::exchange(engine.nextStage, std::nullopt));
    engine.assets.releaseUnused();
  };

  using Clock = std::chrono::steady_clock;
  FixedStep clock(config.stepsPerSecond);
  auto previousTime = Clock::now();
  // vừa nạp một màn lâu cả giây, đừng bắt game chạy đuổi theo và đừng coi là khựng
  const auto forgetWait = [&] {
    previousTime = Clock::now();
    Profiler::get().skipFrames();
  };
  auto titleTime = previousTime, refreshTime = previousTime, fpsTime = previousTime;
  int fps = 0, fpsFrames = 0; // số đang hiện, và số khung đã vẽ kể từ lần tính trước

  // Game loop / Vòng lặp game
  while (engine.running) {
    const auto currentTime = Clock::now();
    int steps = clock.advance(std::chrono::duration<double>(currentTime - previousTime).count());
    if (everyStep)
      steps = 1; // mỗi khung đúng một nhịp, không theo đồng hồ, để xuất phim
    if (skipped > 0) {
      steps = (std::min)(skipped, 100); // vẫn quay lại nhận phím, cửa sổ không bị coi là treo
      skipped -= steps;
    }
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
        closeEditor();
    }
    if (logWindow) {
      logWindow->poll();
      if (!logWindow->isOpen())
        engine.settings.logWindow = false;
    }
    if (engine.input.takePress(Key::F3) && tools)
      engine.settings.logWindow = !engine.settings.logWindow;
    followLogWindow();
    if (engine.input.takePress(Key::F12) && tools) {
      if (editor)
        closeEditor();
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
    if (engine.input.takePress(Key::F4)) {
      if (photo.isActive())
        photo.leave(engine);
      else
        photo.enter(engine);
    }
    wantPicture = engine.input.takePress(Key::F5) || wantPicture;
    if (engine.input.takePress(Key::F6))
      engine.settings.rayTraced = !engine.settings.rayTraced;
    if (engine.input.takePress(Key::F2)) {
      // mức kế tiếp lớn hơn cỡ đang dùng, hết thì quay về nhỏ nhất
      Resolution next = RESOLUTIONS[0];
      for (const Resolution &one : RESOLUTIONS)
        if (one.width > frame.getWidth()) {
          next = one;
          break;
        }
      engine.settings.width = next.width;
      engine.settings.height = next.height;
      wantedWidth = 0; // kể cả khi trùng cỡ đã chọn mà đang chạy bằng --size
    }
    // ô chữ của terminal không vuông vức, camera bù lại cho hình khỏi méo
    if (terminal && !window && terminal->getPixelShape() != engine.pixelShape) {
      engine.pixelShape = terminal->getPixelShape();
      if (Camera *camera = engine.render.getScene().get_camera())
        camera->aspect = engine.getAspect();
    }

    followSize();
    // đang chụp ảnh thì bộ dò tia giữ địa chỉ của ảnh và lưới, đừng động vào
    if (!photo.isActive() && currentTime - refreshTime >= std::chrono::milliseconds(500)) {
      refreshTime = currentTime;
      engine.assets.refresh();
    }
    if (engine.settings.rayTraced != engine.render.isLive() && !engine.render.setLive(engine.settings.rayTraced)) {
      engine.settings.rayTraced = false;
      notice = "Máy không có card màn hình phù hợp";
      noticeEnd = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    }
    engine.render.setLiveSmooth(engine.settings.photoSmooth);
    engine.audio.setMasterVolume(engine.settings.volume);
    for (const auto &[group, volume] : engine.settings.volumes)
      engine.audio.setGroupVolume(group, volume);

    {
      ProfileScope scope("game");
      const Input typed = engine.input; // đang phát lại thì game nhận phím trong file, phím thật chỉ còn điều khiển engine
      for (int i = 0; i < steps; i++) {
        const bool playing = !photo.isActive() && !(editor ? editor->holdsGame() : hold.held); // game có chạy nhịp này không
        if (playing && player && !player->before(engine.input)) {
          engine.running = false;
          break;
        }
        if (playing && recorder)
          recorder->before(engine.input);
        engine.step = engine.speed / config.stepsPerSecond;
        if (photo.isActive()) {
          photo.update(engine);
        } else if (editor ? editor->holdsGame() : hold.held) {
          // cửa sổ công cụ đang giữ, game đứng yên
        } else if (engine.paused) {
          guarded("updatePaused", [&] { game->updatePaused(engine); });
        } else {
          guarded("update", [&] {
            engine.stage.beginStep();
            try {
              engine.timers.update(engine.step);
              engine.render.passTime(engine.step);
              engine.stage.runBehaviors(engine);
              game->update(engine);
              engine.stage.endStep(engine);
            } catch (...) {
              engine.stage.abandonStep();
              throw;
            }
            engine.stage.update(engine.step);
          });
        }
        if (playing && recorder)
          recorder->after(engine.render.getScene());
        if (playing && player)
          player->after(engine.render.getScene());
        engine.input.endStep();
        if (engine.next) {
          changeGame();
          forgetWait();
          break;
        }
        if (engine.nextStage || engine.nextProgress) {
          openStage();
          forgetWait();
          break;
        }
      }
      if (player) {
        engine.input = typed;
        engine.input.endStep();
      }
      if (const Camera *camera = engine.render.getScene().get_camera())
        engine.audio.setListener(camera->pos, camera->getForward(), camera->getUp());
      engine.audio.update(static_cast<float>(steps) / config.stepsPerSecond);
    }
    if (skipped > 0 && engine.running)
      continue;
    engine.render.setMatters(terminal && terminal->showsLetters());
    engine.render.drawFrame();
    {
      ProfileScope scope("chữ và ảnh");
      engine.render.getFrameBuffer().startCaptions(!displays.empty() && (!terminal || frame.getWidth() <= (terminal->writesDots() ? DOT_CELLS : LARGE_CELLS)));
      Canvas canvas(engine.render.getFrameBuffer());
      if (!photo.isActive())
        guarded("draw", [&] { game->draw(engine, canvas); });
      canvas.clearClip();
      if (wantPicture) { // trước khi engine viết chữ của mình lên
        notice = takePicture(engine.render.getFrameBuffer());
        noticeEnd = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        wantPicture = false;
      }
      fpsFrames++;
      if (const double seconds = std::chrono::duration<double>(currentTime - fpsTime).count(); seconds >= 0.5) {
        fps = static_cast<int>(fpsFrames / seconds + 0.5);
        fpsFrames = 0;
        fpsTime = currentTime;
      }
      if (engine.settings.showStatus && !photo.isActive()) {
        // góc trên bên trái: tốc độ, rồi từng thứ đổi được kèm phím của nó
        std::vector<std::string> lines{"FPS " + std::to_string(fps)};
        if (terminal)
          lines.push_back(terminal->showsLetters() ? "F1 Dạng: ký tự ASCII" : "F1 Dạng: tô kín");
        lines.push_back("F2 Độ phân giải: " + std::to_string(frame.getWidth()) + "x" + std::to_string(frame.getHeight()));
        lines.push_back(engine.render.isLive() ? "F6 Path tracing: bật" : "F6 Path tracing: tắt");
        lines.push_back(engine.render.isLive() ? "Vẽ bằng: GPU" : "Vẽ bằng: CPU");
        const bool captions = frame.takesCaptions(), letters = terminal && terminal->showsLetters();
        const std::shared_ptr<const Font> bold = letters && !captions ? engine.assets.font("tahomabd.ttf", 12) : nullptr;
        const Font &font = bold ? *bold : smallFont(); // ghép từ ký tự thì nét phải dày mới đọc ra
        // chữ thật thì thấp hơn chữ tô, xếp sát lại cho gọn
        const int step = !captions ? font.getLineHeight() : window ? (std::max)(4, (frame.getHeight() + 29) / 30) : frame.getWidth() > LARGE_CELLS ? 8 : 2;
        int y = captions ? step - font.getLineHeight() / 2 : 3;
        for (const std::string &line : lines) {
          // ghép chữ từ ký tự thì phải có nền trống phía sau mới đọc ra
          if (!captions && letters)
            canvas.fillRect({2, y, static_cast<int>(font.measure(line)) + 5, step}, {0, 0, 0});
          if (captions)
            engine.render.getFrameBuffer().addCaption({frame.getWidth() / 80, y + font.getLineHeight() / 2, lettersOf(line), {255, 255, 255}});
          else
            canvas.drawText(font, line, 4, y, {{255, 255, 255}});
          y += step;
        }
      }
      if (std::chrono::steady_clock::now() < noticeEnd)
        canvas.drawText(smallFont(), notice, canvas.getWidth() / 2, 6,
                        {{255, 226, 120}, 1, true, Align::CENTER});
    }
    {
      ProfileScope scope("đưa ra màn hình");
      if (frameReady && terminal) {
        terminal->showAndWait(frame, frameNumber++);
        SetEvent(frameReady);
        if (WaitForSingleObject(frameTaken, 20000) != WAIT_OBJECT_0)
          throw std::runtime_error("Không thấy chương trình quay phim trả lời");
      } else {
        for (Display *display : displays)
          display->show(frame);
      }
    }
    if (editor) {
      ProfileScope scope("cửa sổ biên tập");
      editor->draw();
    }
    if (logWindow) {
      ProfileScope scope("cửa sổ Log");
      logWindow->draw();
    }
    engine.stats.endFrame();
    if (Profiler::get().endFrame())
      reportSlowFrame();
    if (framesLeft > 0 && --framesLeft == 0)
      engine.running = false;

    if (currentTime - titleTime >= std::chrono::seconds(1)) {
      keepSettings();
      if (engine.tuning.isDirty())
        guarded("lưu bảng chỉnh số", [&] {
          saveData(tuningFile, engine.tuning.toData());
          engine.assets.noteSaved(tuningFile);
        });
      std::wstring keys = std::wstring(terminal ? L"F1 đổi ký tự / tô kín - " : L"") + L"F2 đổi độ phân giải - F6 bật tắt path tracing";
      if (tools)
        keys = (hasMouse() ? L"Esc thả chuột - " : L"bấm chuột để nhìn quanh - ") + keys + L" - F3 mở bảng log - F4 chụp ảnh";
      if (const PathTracer *tracer = engine.render.getPhoto())
        keys = L"Chụp ảnh, lượt " + std::to_wstring(tracer->getPasses()) + L", F4 thoát";
      for (Display *display : displays) {
        const int fps = display->takeShownFrames();
        // người chơi chỉ cần biết ba phím, còn cỡ hình với tốc độ là chuyện của người làm game
        const std::wstring size = L" " + std::to_wstring(frame.getWidth()) + L"x" + std::to_wstring(frame.getHeight()) + L" - " + std::to_wstring(fps) + L" hình/giây";
        display->setTitle(config.title + (tools ? size : L"") + (recorder ? L" - ĐANG GHI PHÍM" : player ? L" - đang phát lại" : L"") + L" - " + keys);
      }
      titleTime = currentTime;
    }
  }
  keepSettings();
  if (engine.option("--times"))
    printTimes();
}

// viết theo đúng luật tách dòng lệnh của Windows, để chỗ có dấu cách và dấu nháy không bị cắt đôi
static std::wstring quoted(const std::string &text) {
  const int length = static_cast<int>(text.size());
  std::wstring wide(MultiByteToWideChar(CP_ACP, 0, text.data(), length, nullptr, 0), L'\0');
  MultiByteToWideChar(CP_ACP, 0, text.data(), length, wide.data(), static_cast<int>(wide.size()));
  if (!wide.empty() && wide.find_first_of(L" \t\"") == std::wstring::npos)
    return wide;
  std::wstring out = L"\"";
  size_t slashes = 0;
  for (const wchar_t c : wide) {
    if (c == L'\\') {
      slashes++;
      continue;
    }
    out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
    slashes = 0;
    out += c;
  }
  out.append(slashes * 2, L'\\');
  return out + L'"';
}

int runGame(int argc, char **argv, const GameConfig &config, std::unique_ptr<Game> game) {
  setSaveName(config.saveName);
  std::vector<std::string> options(argv + 1, argv + argc);
  if (wantsTerminal(options) && !findOption(options, "--here")) {
    std::wstring arguments = L"--here";
    for (const std::string &text : options)
      arguments += L' ' + quoted(text);
    if (openOwnTerminal(arguments))
      return 0;
  }
  std::filesystem::path marker;
  try {
    const std::filesystem::path log = savePath("log.txt");
    const std::filesystem::path unfinished = savePath("dang-chay.txt");
    // Còn file này là lần trước chưa kịp đóng game đàng hoàng. Cất nhật ký lần đó, kẻo mở lại vài lần
    // là mất.
    const bool cut = std::filesystem::exists(unfinished);
    std::error_code ignored;
    if (cut)
      std::filesystem::copy_file(log, savePath("log-lan-tat-dot-ngot.txt"), std::filesystem::copy_options::overwrite_existing, ignored);
    Log::openFile(log);
    installCrashHandler(log.parent_path(), !findOption(options, "--headless"));
    if (cut)
      Log::warn("Lần chạy trước tắt đột ngột, nhật ký của nó là log-lan-tat-dot-ngot.txt (hoặc còn một bản khác đang mở)");
    std::ofstream(unfinished) << "game đang chạy";
    marker = unfinished;
  } catch (const std::exception &) {
    // không ghi được nhật ký ra file thì vẫn chơi được
  }
  // Mặc định Windows ngủ mỗi lần cả 15 ms, khung hình sẽ cái nhanh cái chậm
  timeBeginPeriod(1);
  bool matched = true;
  try {
    std::optional<ReplayPlayer> player;
    if (const auto path = findOption(options, "--replay")) {
      player.emplace(std::filesystem::path(std::u8string(path->begin(), path->end())));
      if (player->getGame() != config.saveName)
        throw std::runtime_error("File ghi phím này của game " + player->getGame() + ", không phải " + config.saveName);
      if (player->getStepsPerSecond() != config.stepsPerSecond)
        throw std::runtime_error("File ghi phím này ghi ở nhịp khác với game");
      std::erase_if(options, [](const std::string &option) { return !isReplayNeutral(option); });
      options.insert(options.end(), player->getOptions().begin(), player->getOptions().end()); // mở ra đúng như lúc ghi
    }
    Engine engine(options);
    try {
      if (const auto saved = loadData(savePath("settings.json")))
        engine.settings = Settings::fromData(*saved);
      if (const auto keys = loadData(savePath("keys.json")))
        engine.actions.fromData(*keys);
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được cài đặt, dùng mặc định: ") + error.what());
    }
    Log::info("Mở game" + (engine.audio.isSilent() ? std::string(", không ra tiếng") : std::string()));
    play(config, engine, std::move(game), player ? &*player : nullptr);
    if (player) {
      const std::string report = player->report();
      matched = player->matches();
      Log::info("Phát lại: " + report);
      std::ofstream(std::filesystem::path(player->getPath()) += ".ket-qua.txt") << report << '\n';
      if (findOption(options, "--headless"))
        std::printf("%s\n", report.c_str());
    }
    Log::info("Đóng game bình thường");
  } catch (const std::exception &error) {
    Log::error(std::string("Game phải dừng: ") + error.what());
    if (!findOption(options, "--headless"))
      showError(config.title, error.what());
    return 1;
  }
  std::error_code ignored;
  std::filesystem::remove(marker, ignored);
  return matched ? 0 : 3;
}

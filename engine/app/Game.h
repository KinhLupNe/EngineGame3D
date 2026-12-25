/**
 * @file Game.h
 * @brief Khung chạy chung: engine lo cửa sổ, terminal, phím chuột, nhịp thời gian.
 * @detail Game chỉ viết start (dựng cảnh) và update (mỗi bước làm gì), rồi gọi runGame.
 */
#ifndef GAME_H
#define GAME_H
#include "engine/app/Actions.h"
#include "engine/app/Assets.h"
#include "engine/app/Settings.h"
#include "engine/app/Stats.h"
#include "engine/app/Timers.h"
#include "engine/app/Tuning.h"
#include "engine/audio/Audio.h"
#include "engine/draw/Canvas.h"
#include "engine/platform/Display.h"
#include "engine/platform/Input.h"
#include "engine/render/Render.h"
#include "engine/stage/Stage.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct GameConfig {
  std::wstring title = L"Game";
  // Kích thước khung hình lúc mở game, F2 thì tăng dần. Cửa sổ giữ nguyên cỡ.
  int width = RESOLUTIONS[0].width;
  int height = RESOLUTIONS[0].height;
  float stepsPerSecond = 60;
  // Tên thư mục chứa ván lưu và cài đặt trong %APPDATA%\EngineGame3D. Đặt rồi thì đừng đổi: đổi là
  // người chơi mất ván đang lưu. Trống thì lấy tên file chạy, tức đổi tên file .exe cũng mất.
  std::string saveName;
  // Bản đóng gói đưa cho người chơi thì F3 (Log) và F12 (biên tập) không mở được, trừ khi đặt true
  // hay chạy với --tools. Bản build trên máy mình thì lúc nào cũng mở được.
  bool playerTools = false;
  bool openEditor = false; // mở sẵn cửa sổ biên tập, như thể có --editor. --play thì không mở.
};

class Game;

// những thứ engine đưa cho game dùng
struct Engine {
  Render render;
  Input input;
  Audio audio;
  Assets assets;
  Settings settings;
  Actions actions{input}; // hành động nối với phím, người chơi đổi được. Khai trong start.
  // Những gì không đổi phím được mà vẫn nên cho người chơi biết, hiện trong bảng Phím tắt:
  //   engine.shortcuts = {{"Lăn chuột", "lùi xa, lại gần"}};
  std::vector<Shortcut> shortcuts;
  Stats stats;   // thông số của game, hiện trong cửa sổ Log (F3)
  Tuning tuning; // xem tune
  Timers timers; // hẹn giờ, tính theo thời gian trong game
  MaterialLibrary materials{assets}; // vật liệu, tự đọc từ assets/materials.json
  Stage stage{render, assets, materials}; // màn chơi dựng bằng cửa sổ biên tập

  float step = 1.0f / 60; // lần update này dài bao nhiêu giây trong game
  float speed = 1;        // thời gian trong game trôi nhanh gấp mấy, 0.3 là quay chậm
  bool paused = false;    // tạm dừng: update và hẹn giờ nghỉ, chỉ updatePaused còn chạy
  bool running = true;    // đặt false để thoát
  bool debug = false;     // người dùng muốn xem khung va chạm, bật trong cửa sổ Log hay cửa sổ biên tập
  std::vector<std::string> options;

  explicit Engine(std::vector<std::string> options);

  // giá trị của tùy chọn khi mở game, ví dụ option("--hour") với "--hour=21" ra "21"
  std::optional<std::string> option(const std::string &name) const;

  // Chuyển sang màn khác sau khi xong lần update này. Màn cũ bị hủy, cảnh, đèn, trời, sương và
  // hẹn giờ đều dọn sạch. Nhạc nền vẫn chạy tiếp.
  void change(std::unique_ptr<Game> next);

  // Mở màn khác (file dựng bằng cửa sổ biên tập) sau khi xong bước này, vẫn trong cùng một Game. Hẹn giờ
  // và tiếng động của màn cũ bị bỏ. Xong thì stage.getRun() đổi, game đưa người chơi về chỗ xuất phát.
  //   engine.open(door->note("sang màn").text());
  void open(const std::string &stage);

  // mở lại ván đã lưu bằng stage.progress, cũng đợi xong bước này
  void resume(const Data &progress);

  // Một con số chỉnh được bằng thanh trượt lúc đang chơi, xem Tuning.h
  float tune(const std::string &name, float normal, float low, float high) { return tuning.get(name, normal, low, high); }

  float getAspect() const {
    const FrameBuffer &frame = render.getFrameBuffer();
    return static_cast<float>(frame.getWidth()) / static_cast<float>(frame.getHeight()) * pixelShape;
  }

  float pixelShape = 1; // điểm ảnh hiện ra rộng gấp mấy lần cao, trong terminal thì hơi khác 1

  // sắp chuyển tới đâu, dùng change, open, resume để đặt
  std::unique_ptr<Game> next;
  std::optional<std::string> nextStage;
  std::optional<Data> nextProgress;
};

// Một màn chơi. Game nhỏ thì chỉ có một.
class Game {
public:
  virtual ~Game() = default;

  virtual void start(Engine &engine) = 0;

  virtual void update(Engine &engine) = 0;

  // thay cho update khi engine.paused, để còn bắt phím mà chơi tiếp
  virtual void updatePaused(Engine &) {}

  // vẽ chữ và ảnh đè lên cảnh, mỗi khung hình một lần, kể cả lúc tạm dừng
  virtual void draw(Engine &, Canvas &) {}
};

// Gọi từ main, trả về mã thoát. Tùy chọn có sẵn cho mọi game:
// Mỗi game ra hai file chạy: <tên>_terminal.exe và <tên>_do_hoa.exe (cửa sổ đồ họa).
//   --window    hiện trong cửa sổ, --terminal trong terminal, bất kể file nào. Ghi cả hai thì hiện cả hai
//   --color     terminal dùng ô màu thay cho ký tự, đang chơi bấm F1 để đổi
//   --path-tracing  dò tia ngay từ lúc mở, như bấm F6
//   --size=320x180  độ phân giải lúc mở, không ghi thì là mức thấp nhất
//   --mute      không ra tiếng
//   --tools     bản đóng gói cũng mở được F3, F12
//   --frames=60 chạy đủ chừng đó khung hình rồi tự thoát, để thử game mà không cần người
//   --record=luot.txt  ghi phím và chuột của cả lượt chơi, xem Replay.h
//   --replay=luot.txt  phát lại đúng lượt đó, hết thì tự thoát, kết quả so khớp nằm ở luot.txt.ket-qua.txt
//   --every-step  mỗi khung hình đúng một nhịp của game, không theo đồng hồ, để xuất phim
//   --from=600  chạy cho qua chừng đó nhịp rồi mới bắt đầu vẽ, để phát lại từ giữa chừng
//   --fullscreen  terminal bỏ viền, phủ kín màn hình
//   --lockstep=tên, --samples=8, --capture-sound=tiếng.f32  cho tools/xuat-phim.ps1: chờ chụp từng khung, số tia cố định, ghi tiếng ra file
//   --headless  không mở cửa sổ nào, dùng kèm --frames
//   --times     lúc thoát thì in ra mỗi phần tốn bao nhiêu mili giây mỗi khung
//   --cpu       chế độ chụp ảnh tính bằng CPU thay vì card màn hình
//   --here      dùng luôn terminal đang gõ lệnh, không mở cái mới chữ nhỏ
// F1 đổi giữa ký tự và ô màu trong terminal. F2 tăng độ phân giải, hết mức thì về thấp nhất. F3 mở cửa sổ Log: tốc độ, thông số, lỗi.
// F4 chế độ chụp ảnh: thời gian đứng lại, bay tự do, vẽ bằng cách dò tia. F5 lưu ảnh màn hình.
// F6 vừa chơi vừa dò tia (path tracing) bằng card màn hình.
// F12 mở cửa sổ biên tập kiểu Godot, mở game với --editor thì có sẵn và game đứng yên chờ.
// Esc thả chuột, bấm lần nữa để thoát.
int runGame(int argc, char **argv, const GameConfig &config, std::unique_ptr<Game> game);
#endif

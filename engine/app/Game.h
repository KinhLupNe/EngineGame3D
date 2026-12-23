/**
 * @file Game.h
 * @brief Khung chạy chung: engine lo cửa sổ, terminal, phím chuột, nhịp thời gian.
 * @detail Game chỉ viết start (dựng cảnh) và update (mỗi bước làm gì), rồi gọi runGame.
 */
#ifndef GAME_H
#define GAME_H
#include "engine/platform/Input.h"
#include "engine/render/Render.h"
#include <optional>
#include <string>
#include <vector>

struct GameConfig {
  std::wstring title = L"Game";
  // kích thước khung hình, điểm ảnh vuông, cửa sổ tự phóng to
  int width = 320;
  int height = 180;
  float stepsPerSecond = 60;
};

// những thứ engine đưa cho game dùng
struct Engine {
  Render render;
  Input input;
  float step = 1.0f / 60; // một lần update dài bao nhiêu giây
  bool running = true;    // đặt false để thoát
  std::vector<std::string> options;

  // giá trị của tùy chọn khi mở game, ví dụ option("--hour") với "--hour=21" ra "21"
  std::optional<std::string> option(const std::string &name) const;

  float getAspect() const {
    const FrameBuffer &frame = render.getFrameBuffer();
    return static_cast<float>(frame.getWidth()) / static_cast<float>(frame.getHeight());
  }
};

class Game {
public:
  virtual ~Game() = default;

  virtual void start(Engine &engine) = 0;

  virtual void update(Engine &engine) = 0;
};

// Gọi từ main, trả về mã thoát. Tùy chọn có sẵn cho mọi game:
//   --window    chỉ cửa sổ, --terminal chỉ terminal, không ghi gì thì cả hai
//   --ascii     terminal dùng ký tự thay cho ô màu, đang chơi bấm F1 để đổi
//   --size=320x180  độ phân giải lúc mở. Chỉ có terminal thì bình thường là một nửa mỗi chiều,
//               vì console của Windows in chữ nhiều màu rất chậm.
//   --here      dùng luôn terminal đang gõ lệnh, không mở cái mới chữ nhỏ
// F2 đổi độ phân giải ngay trong lúc chơi.
// Esc thả chuột, bấm lần nữa để thoát.
int runGame(int argc, char **argv, const GameConfig &config, Game &game);
#endif

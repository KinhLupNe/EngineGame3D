/**
 * @file Replay.h
 * @brief Ghi lại một lượt chơi rồi phát lại y hệt, để quay cùng một cảnh ở nhiều kiểu hình
 * @detail Cách của Doom: không ghi hình, chỉ ghi phím và chuột mà game nhận được ở từng nhịp. Game chạy nhịp cố
 * định nên phát lại đúng chừng đó phím thì ra đúng chừng đó cảnh, vẽ nhanh hay chậm cũng vậy. Mỗi nhịp ghi kèm chỗ
 * đứng của camera và một con số tóm tắt vị trí của mọi vật trong cảnh, lúc phát lại tính lại rồi so, lệch là biết ngay.
 *   physics_demo_terminal.exe --record=luot-1.txt
 *   physics_demo_terminal.exe --replay=luot-1.txt --path-tracing
 * File là chữ thường, mỗi dòng một nhịp:
 *   số nhịp, phím đang giữ, !phím vừa bấm, mouse dx dy, wheel n | camera x y z yaw pitch | số vật, số tóm tắt
 */
#ifndef REPLAY_H
#define REPLAY_H
#include "engine/platform/Input.h"
#include "engine/scene/Scene.h"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

// Cảnh đang ở thế nào sau một nhịp
struct ReplayState {
  std::string camera;  // năm số, để người đọc
  size_t models = 0;
  uint64_t digest = 0; // tính từ vị trí, hướng xoay, cỡ của mọi vật và camera, lệch một chút là ra số khác hẳn

  static ReplayState of(const Scene &scene);

  bool operator==(const ReplayState &) const = default;
};

class ReplayRecorder {
private:
  std::ofstream file;
  std::string keys;
  size_t step = 0;

public:
  // options: những tùy chọn làm game mở ra khác đi, ví dụ --co=5. Cách hiện hình thì không tính.
  // File đã có thì tự thêm số vào tên chứ không ghi đè.
  ReplayRecorder(const std::filesystem::path &wanted, const std::string &game, float stepsPerSecond, const std::vector<std::string> &options);

  // gọi ngay trước nhịp: game sắp nhận những phím này
  void before(const Input &input);

  // gọi ngay sau nhịp
  void after(const Scene &scene);
};

class ReplayPlayer {
private:
  struct Step {
    std::vector<uint8_t> held, pressed;
    int mouseX = 0, mouseY = 0, wheel = 0;
    std::optional<ReplayState> state; // file viết tay thì không có
  };

  std::filesystem::path path;
  std::string game;
  float stepsPerSecond = 0;
  std::vector<std::string> options;
  std::vector<Step> steps;
  Input input;
  size_t next = 0, compared = 0, wrong = 0;
  std::string firstWrong;

public:
  explicit ReplayPlayer(const std::filesystem::path &path);

  const std::filesystem::path &getPath() const { return path; }

  const std::string &getGame() const { return game; }

  float getStepsPerSecond() const { return stepsPerSecond; }

  const std::vector<std::string> &getOptions() const { return options; }

  // thay phím của người chơi bằng phím đã ghi cho nhịp sắp tới, false là hết
  bool before(Input &input);

  // so cảnh sau nhịp với lúc ghi
  void after(const Scene &scene);

  bool matches() const { return wrong == 0; }

  // một dòng kết luận: KHỚP hay LỆCH, lệch từ nhịp nào
  std::string report() const;
};

// tùy chọn này chỉ đổi cách hiện hình, không đổi diễn biến trong game
bool isReplayNeutral(const std::string &option);
#endif

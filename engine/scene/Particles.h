/**
 * @file Particles.h
 * @brief Đám hạt nhỏ bay ra từ một chỗ: khói, lửa, tia lửa, bụi
 */
#ifndef PARTICLES_H
#define PARTICLES_H
#include "engine/math/Math.h"
#include "engine/render/Color.h"
#include "engine/scene/Roster.h"
#include <string>
#include <cstdint>
#include <vector>

class Particles : public Listed<Particles> {
public:
  struct Range {
    float min, max;
  };

  struct Settings {
    float rate = 0;            // mỗi giây tự nhả bao nhiêu hạt, 0 là chỉ nhả khi gọi burst
    Range life{1, 1};          // sống mấy giây
    Range speed{1, 1};         // lúc bay ra
    float spread = 0.3f;       // lệch khỏi direction tối đa bao nhiêu radian, 3.15 là mọi hướng
    float area = 0;            // sinh ra trong quả cầu rộng chừng này quanh position
    Vec3 gravity;              // gia tốc, khói bay lên thì y dương
    float drag = 0;            // không khí cản, 1 là mỗi giây mất hơn nửa tốc độ
    float sizeStart = 0.1f, sizeEnd = 0.1f;   // bán kính
    Color colorStart, colorEnd;
    float alphaStart = 1, alphaEnd = 0;
    float fadeIn = 0;          // phần đầu đời dùng để hiện dần lên, từ 0 tới 1
    float glow = 0;            // 0 là chịu ánh sáng như vật thường, 1 là tự sáng như lửa
    bool additive = false;     // cộng thêm vào màu phía sau, chồng nhiều hạt thì chói lên
    int limit = 400;           // nhiều hơn thì không nhả nữa
  };

  struct Particle {
    Vec3 position, velocity;
    float age, life;
  };

  std::string name; // để nhận ra trong cửa sổ biên tập
  Settings settings;
  Vec3 position;
  Vec3 direction{0, 1, 0};
  bool emitting = true; // tắt thì thôi nhả, hạt cũ vẫn bay nốt

private:
  std::vector<Particle> particles;
  float waiting = 0; // phần lẻ của hạt chưa kịp nhả
  uint32_t state;

  float random(const Range &range);

  void emit();

public:
  explicit Particles(const Settings &settings = {}, uint32_t seed = 1)
    : settings(settings), state(seed * 2654435761u | 1) {
  }

  // nhả một loạt ngay lập tức
  void burst(int count);

  // gọi mỗi bước
  void update(float seconds);

  void clear() { particles.clear(); }

  const std::vector<Particle> &getParticles() const { return particles; }

  // ---------------- vài kiểu có sẵn, lấy về rồi sửa thêm ----------------
  static Settings smoke();

  static Settings fire();

  static Settings sparks();

  static Settings dust();
};
#endif

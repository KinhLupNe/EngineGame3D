/**
 * @file Synth.h
 * @brief Tạo tiếng động và nhạc bằng công thức, khỏi phải kèm file tiếng
 * @detail Đặt từng nốt lên một dải thời gian rồi lấy ra một Sound:
 *   Synth tune(8);
 *   tune.add(Synth::BELL, 0, 2, 69, 0.4f);   // giây thứ 0, dài 2 giây, nốt La
 *   auto sound = tune.finish();
 */
#ifndef CRAFT_SYNTH_H
#define CRAFT_SYNTH_H
#include "engine/audio/Audio.h"
#include <memory>
#include <vector>

class Synth {
public:
  enum Voice {
    PAD,   // dàn dây êm, to dần rồi nhỏ dần
    CHOIR, // như giọng ngân, có rung
    BELL,  // chuông
    PLUCK, // gảy đàn
    BASS,
    BOOM,  // nổ trầm
    HIT,   // gõ khô, như đá chạm đá
    WIND,  // gió, tiếng vút
    RISE   // to và cao dần, trước lúc nổ
  };

private:
  int rate;
  std::vector<float> left, right;
  uint32_t noise = 0x9E3779B9u;

  float hiss();

public:
  explicit Synth(float seconds, int rate = 32000);

  // note: số nốt kiểu MIDI, 60 là Đô giữa, 69 là La 440 Hz, lẻ cũng được. side: -1 trái, 1 phải.
  void add(Voice voice, float start, float seconds, float note, float level, float side = 0);

  // tiếng vang như trong đền đá. amount từ 0 tới 1.
  void echo(float amount, float seconds = 2.2f);

  // Nén: chỗ nhỏ to lên, chỗ to thì ghìm lại, cả bài nghe đầy hơn. force: chỗ to nhất được đẩy lên mấy lần.
  void press(float force);

  // Cho bài lặp: khúc vang quá giây thứ seconds được gập về đầu bài, nên chỗ nối không bị cụt.
  void wrap(float seconds);

  // cân cho chỗ to nhất vừa bằng peak. mono: một kênh, để phát từ một chỗ trong thế giới.
  std::shared_ptr<const Sound> finish(float peak = 0.8f, bool mono = false);
};

// vài tiếng hay dùng, đều một kênh
std::shared_ptr<const Sound> soundOf(Synth::Voice voice, float seconds, float note, float echo = 0);
std::shared_ptr<const Sound> soundOfFire(); // tí tách, lặp được
std::shared_ptr<const Sound> soundOfSea();  // sóng và gió, lặp được
#endif

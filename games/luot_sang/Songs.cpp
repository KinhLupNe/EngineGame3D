#include "games/luot_sang/Songs.h"
#include <algorithm>

namespace {
struct Score {
  float tempo;          // phách mỗi phút
  int roots[8];         // nốt gốc của tám ô nhịp
  bool minor[8];
  int tune[32];         // giai điệu, hai ô nhịp một câu, 0 là nghỉ, tính lệch so với nốt gốc của bài
  int key;
  int drums;            // 0 nhẹ, 1 bốn nhịp đều, 2 dồn dập
  Synth::Voice lead;
};
} // namespace

static const Score SCORES[] = {
    // Vịnh Neon: điện tử đêm
    {126, {33, 29, 36, 31, 33, 29, 26, 28}, {true, false, false, false, true, false, true, false},
     {12, 0, 15, 0, 19, 0, 17, 15, 12, 0, 0, 10, 12, 0, 0, 0, 12, 0, 15, 0, 19, 0, 22, 19, 24, 0, 22, 0, 19, 17, 15, 0}, 57, 1, Synth::PLUCK},
    // Hẻm Pha Lê: rộng rãi, ngả cam
    {116, {38, 36, 34, 36, 38, 41, 34, 33}, {true, false, false, false, true, false, false, false},
     {0, 0, 7, 0, 12, 0, 10, 0, 7, 0, 5, 3, 5, 0, 0, 0, 0, 0, 7, 0, 12, 0, 15, 14, 12, 0, 10, 0, 7, 0, 0, 0}, 62, 1, Synth::BELL},
    // Trạm Quỹ Đạo: nhanh, dồn
    {138, {28, 28, 31, 33, 28, 28, 24, 26}, {true, true, false, true, true, true, false, false},
     {12, 12, 0, 15, 0, 12, 19, 0, 17, 0, 15, 0, 14, 12, 0, 0, 12, 12, 0, 15, 0, 12, 22, 0, 24, 0, 22, 19, 17, 0, 15, 0}, 52, 2, Synth::PLUCK},
    // Đỉnh Cực Quang: lạnh, ngân
    {122, {35, 31, 38, 33, 35, 31, 28, 30}, {true, false, false, false, true, false, true, false},
     {12, 0, 0, 14, 15, 0, 0, 19, 17, 0, 15, 0, 14, 0, 0, 0, 12, 0, 0, 14, 15, 0, 22, 0, 19, 0, 17, 0, 15, 0, 14, 0}, 59, 1, Synth::CHOIR},
    // menu
    {100, {33, 36, 29, 31, 33, 36, 38, 40}, {true, false, false, false, true, false, true, false},
     {12, 0, 0, 0, 15, 0, 0, 0, 19, 0, 17, 0, 15, 0, 0, 0, 12, 0, 0, 0, 15, 0, 19, 0, 22, 0, 0, 0, 19, 0, 0, 0}, 57, 0, Synth::BELL}};

std::shared_ptr<const Sound> composeSong(int number) {
  const Score &score = SCORES[number];
  const float beat = 60 / score.tempo, bar = beat * 4, whole = bar * 16;
  Synth song(whole + 2);
  for (int i = 0; i < 16; i++) {
    const float at = i * bar;
    const int root = score.roots[i % 8], third = score.minor[i % 8] ? 3 : 4;
    const bool full = i >= 4; // bốn ô đầu còn thưa, sau đó mới đủ nhạc cụ
    for (const int note : {root + 24, root + 24 + third, root + 31})
      song.add(Synth::PAD, at, bar * 1.12f, static_cast<float>(note), 0.085f, (note % 3 - 1) * 0.6f);
    for (int k = 0; k < 16; k++) {
      const float t = at + k * beat / 4;
      if (score.drums > 0) { // bè trầm chạy đều, nhấn lệch phách
        if (k % 4 != 0 || score.drums == 2)
          song.add(Synth::BASS, t, beat * 0.24f, static_cast<float>(root + (k % 8 == 6 ? 12 : k % 16 == 11 ? 7 : 0)), full ? 0.24f : 0.15f);
      } else if (k % 8 == 0) {
        song.add(Synth::BASS, t, beat * 1.7f, static_cast<float>(root), 0.2f);
      }
      const int chord[] = {0, third, 7, 12};
      if (full || k % 2 == 0)
        song.add(Synth::PLUCK, t, beat * 0.6f, static_cast<float>(root + 36 + chord[(k * 3 + i) % 4]), k % 4 ? 0.05f : 0.08f, k % 2 ? 0.7f : -0.7f);
      if (score.drums > 0) {
        if (k % 4 == 0 || (score.drums == 2 && (k == 10 || k == 15)))
          song.add(Synth::BOOM, t, 0.22f, 40, full ? 0.55f : 0.35f);
        if (full && k % 4 == 2)
          song.add(Synth::HIT, t, 0.05f, 92, 0.11f, 0.3f);
        if (full && k % 8 == 4)
          song.add(Synth::HIT, t, 0.16f, 66, 0.26f);
        if (full && score.drums == 2)
          song.add(Synth::HIT, t, 0.03f, 96, 0.05f, -0.3f);
      }
    }
  }
  for (int i = 0; i < 128; i++) { // giai điệu vào từ ô thứ năm
    const int note = score.tune[i % 32];
    const float at = i * beat / 2;
    if (note && at >= bar * 4 && at < whole - beat)
      song.add(score.lead, at, beat * (score.lead == Synth::CHOIR ? 1.6f : 1.2f), static_cast<float>(score.key + note), score.lead == Synth::CHOIR ? 0.13f : 0.15f, 0.12f);
  }
  song.echo(0.2f, 1.4f);
  song.press(1.5f);
  song.wrap(whole);
  return song.finish(0.75f);
}

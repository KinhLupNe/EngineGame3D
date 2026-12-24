#include "modules/craft/Synth.h"
#include <algorithm>
#include <array>
#include <cmath>

// bảng sin, tra nhanh hơn tính lại hàng chục triệu lần. phase tính bằng vòng.
static float wave(float phase) {
  static const std::array<float, 2049> table = [] {
    std::array<float, 2049> t{};
    for (int i = 0; i <= 2048; i++)
      t[i] = std::sin(i * 6.2831853f / 2048);
    return t;
  }();
  phase -= std::floor(phase);
  const float at = phase * 2048;
  const int i = static_cast<int>(at);
  return table[i] + (table[i + 1] - table[i]) * (at - i);
}

Synth::Synth(float seconds, int rate) : rate(rate) {
  const size_t count = static_cast<size_t>(seconds * rate) + 1;
  left.assign(count, 0);
  right.assign(count, 0);
}

float Synth::hiss() {
  noise ^= noise << 13;
  noise ^= noise >> 17;
  noise ^= noise << 5;
  return static_cast<float>(noise >> 8) / 8388608.0f - 1;
}

void Synth::add(Voice voice, float start, float seconds, float note, float level, float side) {
  const float pitch = 440 * std::pow(2.0f, (note - 69) / 12);
  const float toLeft = level * std::sqrt((1 - side) / 2), toRight = level * std::sqrt((1 + side) / 2);
  const int first = static_cast<int>(start * rate), count = static_cast<int>(seconds * rate);
  const float step = 1.0f / rate;
  float low = 0, slow = 0; // tiếng xì đã lọc
  float turned = 0;        // số vòng của âm có cao độ thay đổi
  for (int i = 0; i < count; i++) {
    const int at = first + i;
    const float t = i * step, part = t / seconds;
    float l = 0, r = 0;
    // mép đầu mép cuối không được cụt, không thì nghe lụp bụp
    const float edge = (std::min)({1.0f, t * 400, (seconds - t) * 100});
    switch (voice) {
    case PAD: {
      const float swell = (std::min)({1.0f, part * 3.5f, (1 - part) * 2.5f});
      for (int k = 1; k <= 5; k++) {
        const float share = 0.5f / (k * std::sqrt(static_cast<float>(k)));
        l += wave(pitch * k * 0.9975f * t + k * 0.13f) * share;
        r += wave(pitch * k * 1.0025f * t + k * 0.37f) * share;
      }
      l *= swell;
      r *= swell;
      break;
    }
    case CHOIR: {
      const float swell = (std::min)({1.0f, part * 3, (1 - part) * 3});
      const float shake = 0.0016f * wave(t * 4.7f);
      static const float VOWEL[] = {0.55f, 0.75f, 0.5f, 0.16f, 0.1f, 0.12f};
      for (int k = 1; k <= 6; k++) {
        l += wave(pitch * k * (t + shake) + 0.21f * k) * VOWEL[k - 1] * 0.4f;
        r += wave(pitch * k * 1.0035f * (t + shake) + 0.43f * k) * VOWEL[k - 1] * 0.4f;
      }
      const float breath = hiss() * 0.02f;
      l = (l + breath) * swell;
      r = (r + breath) * swell;
      break;
    }
    case BELL: {
      static const float RATIO[] = {1, 2.0f, 2.76f, 4.07f, 5.4f}, SHARE[] = {0.6f, 0.35f, 0.22f, 0.12f, 0.07f};
      for (int k = 0; k < 5; k++)
        l += wave(pitch * RATIO[k] * t) * SHARE[k] * std::exp(-t * (1.6f + k * 1.5f));
      r = l;
      break;
    }
    case PLUCK:
      for (int k = 1; k <= 6; k++)
        l += wave(pitch * k * t) * 0.6f / k * std::exp(-t * (2.5f + k * 1.6f));
      r = l;
      break;
    case BASS: {
      const float body = (std::min)(1.0f, t * 30) * std::exp(-t * 0.7f);
      l = r = (wave(pitch * t) * 0.8f + wave(pitch * 2 * t) * 0.22f + wave(pitch * 3 * t) * 0.08f) * body;
      break;
    }
    case BOOM: {
      turned += (pitch * (1 + 3 * std::exp(-t * 14))) * step;
      low += (hiss() - low) * (0.02f + 0.25f * std::exp(-t * 7));
      l = r = wave(turned) * std::exp(-t * 2.2f) + low * 1.6f * std::exp(-t * 2.8f);
      break;
    }
    case HIT:
      low += (hiss() - low) * 0.35f;
      l = low * 1.2f * std::exp(-t * 45);
      for (const float k : {1.0f, 1.63f, 2.41f})
        l += wave(pitch * k * t) * 0.35f * std::exp(-t * 26 * k);
      r = l;
      break;
    case WIND: {
      const float swell = std::sin(part * 3.14159f);
      low += (hiss() - low) * (0.02f + 0.0004f * pitch * swell);
      slow += (low - slow) * 0.01f;
      l = r = (low - slow) * 2.2f * swell;
      break;
    }
    case RISE: {
      const float climb = part * part;
      turned += pitch * (1 + climb * 3) * step;
      low += (hiss() - low) * (0.02f + climb * 0.5f);
      l = r = (low * 0.7f + (wave(turned) + wave(turned * 1.5f)) * 0.22f) * climb;
      break;
    }
    }
    if (at >= 0 && at < static_cast<int>(left.size())) {
      left[at] += l * toLeft * edge;
      right[at] += r * toRight * edge;
    }
  }
}

// Schroeder: bốn vòng lặp trễ khác nhau chạy song song, rồi hai tầng làm nhòe
void Synth::echo(float amount, float seconds) {
  static const float DELAYS[] = {0.0297f, 0.0371f, 0.0411f, 0.0437f}, BLURS[] = {0.0050f, 0.0017f};
  for (std::vector<float> *side : {&left, &right}) {
    const float wide = side == &right ? 1.03f : 1;
    std::vector<float> wet(side->size(), 0);
    for (const float delay : DELAYS) {
      const int size = static_cast<int>(delay * wide * rate);
      const float keep = std::pow(0.001f, delay * wide / seconds);
      std::vector<float> ring(size, 0);
      float dull = 0;
      for (size_t i = 0; i < wet.size(); i++) {
        float &cell = ring[i % size];
        wet[i] += cell * 0.25f;
        dull += (cell - dull) * 0.55f; // tường đá hút bớt tiếng cao
        cell = (*side)[i] + dull * keep;
      }
    }
    for (const float delay : BLURS) {
      const int size = static_cast<int>(delay * wide * rate);
      std::vector<float> ring(size, 0);
      for (size_t i = 0; i < wet.size(); i++) {
        float &cell = ring[i % size];
        const float out = cell - 0.7f * wet[i];
        cell = wet[i] + 0.7f * out;
        wet[i] = out;
      }
    }
    for (size_t i = 0; i < wet.size(); i++)
      (*side)[i] = (*side)[i] * (1 - amount * 0.5f) + wet[i] * amount;
  }
}

void Synth::press(float force) {
  float top = 1e-6f;
  for (size_t i = 0; i < left.size(); i++)
    top = (std::max)({top, std::abs(left[i]), std::abs(right[i])});
  const float full = std::tanh(force);
  for (std::vector<float> *side : {&left, &right})
    for (float &sample : *side)
      sample = std::tanh(sample / top * force) / full;
}

void Synth::wrap(float seconds) {
  const size_t whole = static_cast<size_t>(seconds * rate);
  for (std::vector<float> *side : {&left, &right}) {
    for (size_t i = whole; i < side->size(); i++)
      (*side)[i % whole] += (*side)[i];
    side->resize((std::min)(side->size(), whole));
  }
}

std::shared_ptr<const Sound> Synth::finish(float peak, bool mono) {
  float top = 1e-6f;
  for (size_t i = 0; i < left.size(); i++) {
    if (mono)
      left[i] = right[i] = (left[i] + right[i]) / 2;
    top = (std::max)({top, std::abs(left[i]), std::abs(right[i])});
  }
  auto sound = std::make_shared<Sound>();
  sound->rate = rate;
  sound->channels = mono ? 1 : 2;
  sound->samples.reserve(left.size() * sound->channels);
  for (size_t i = 0; i < left.size(); i++) {
    sound->samples.push_back(left[i] * peak / top);
    if (!mono)
      sound->samples.push_back(right[i] * peak / top);
  }
  return sound;
}

std::shared_ptr<const Sound> soundOf(Synth::Voice voice, float seconds, float note, float echo) {
  Synth synth(seconds + echo * 1.5f);
  synth.add(voice, 0, seconds, note, 1);
  if (echo > 0)
    synth.echo(echo, 1.6f);
  return synth.finish(0.8f, true);
}

// đầu cuối khớp nhau nên lặp không bị khựng
std::shared_ptr<const Sound> soundOfFire() {
  auto sound = std::make_shared<Sound>();
  sound->rate = 32000;
  sound->samples.assign(static_cast<size_t>(sound->rate) * 4, 0);
  uint32_t state = 77;
  const auto random = [&] {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) / 16777216.0f;
  };
  const size_t count = sound->samples.size();
  for (int pop = 0; pop < 110; pop++) {
    const size_t start = static_cast<size_t>(random() * (count - 1));
    const float level = 0.06f + random() * random() * 0.6f, fall = 300 + random() * 900;
    for (int i = 0; i < 1200; i++)
      sound->samples[(start + i) % count] += (random() * 2 - 1) * level * std::exp(-i * fall / sound->rate);
  }
  for (float &sample : sound->samples)
    sample = std::clamp(sample, -0.9f, 0.9f);
  return sound;
}

std::shared_ptr<const Sound> soundOfSea() {
  auto sound = std::make_shared<Sound>();
  sound->rate = 24000;
  const int count = sound->rate * 10, extra = sound->rate * 2;
  std::vector<float> raw(count + extra);
  uint32_t state = 99;
  float low = 0, lower = 0;
  for (size_t i = 0; i < raw.size(); i++) {
    state = state * 1664525u + 1013904223u;
    const float t = static_cast<float>(i) / sound->rate;
    // hai đợt sóng dài 5 giây và 10/3 giây, nên sau 10 giây là lặp tròn
    const float swell = 0.55f + 0.3f * std::sin(t * 6.2831853f / 5) + 0.15f * std::sin(t * 6.2831853f * 0.3f + 1);
    low += (static_cast<float>(state >> 8) / 8388608.0f - 1 - low) * (0.02f + 0.1f * swell);
    lower += (low - lower) * 0.004f;
    raw[i] = (low - lower) * swell * 1.6f;
  }
  sound->samples.resize(count);
  for (int i = 0; i < count; i++) { // đoạn cuối pha dần vào đoạn đầu cho liền
    const float t = i < extra ? static_cast<float>(i) / extra : 1;
    sound->samples[i] = std::clamp(i < extra ? raw[i] * t + raw[count + i] * (1 - t) : raw[i], -0.9f, 0.9f);
  }
  return sound;
}

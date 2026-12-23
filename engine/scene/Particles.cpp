#include "engine/scene/Particles.h"
#include <algorithm>
#include <cmath>

float Particles::random(const Range &range) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return range.min + (range.max - range.min) * static_cast<float>(state >> 8) / 16777215.0f;
}

void Particles::emit() {
  if (static_cast<int>(particles.size()) >= settings.limit)
    return;
  const float turn = random({0, 6.2831853f});
  // chọn cos đều thì các hướng trong hình nón đều nhau, không dồn vào giữa
  const float across = random({std::cos((std::min)(settings.spread, 3.1415927f)), 1});
  const float aside = std::sqrt((std::max)(0.0f, 1 - across * across));
  const Vec3 ahead = direction.normalize();
  const Vec3 side = (ahead * (std::abs(ahead.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0))).normalize();
  const Vec3 other = ahead * side;
  const Vec3 way = ahead * across + side * (aside * std::cos(turn)) + other * (aside * std::sin(turn));
  Vec3 offset;
  if (settings.area > 0) {
    do
      offset = Vec3(random({-1, 1}), random({-1, 1}), random({-1, 1}));
    while (Vec3::multi(offset, offset) > 1);
    offset = offset * settings.area;
  }
  particles.push_back({position + offset, way * random(settings.speed), 0,
                       (std::max)(0.01f, random(settings.life))});
}

void Particles::burst(int count) {
  for (int i = 0; i < count; i++)
    emit();
}

void Particles::update(float seconds) {
  const float keep = std::exp(-settings.drag * seconds);
  for (Particle &p : particles) {
    p.age += seconds;
    p.velocity = (p.velocity + settings.gravity * seconds) * keep;
    p.position = p.position + p.velocity * seconds;
  }
  std::erase_if(particles, [](const Particle &p) { return p.age >= p.life; });
  if (!emitting)
    return;
  waiting += settings.rate * seconds;
  const int count = static_cast<int>(waiting);
  waiting -= count;
  burst(count);
}

Particles::Settings Particles::smoke() {
  Settings s;
  s.rate = 14;
  s.life = {1.6f, 2.6f};
  s.speed = {0.5f, 0.9f};
  s.spread = 0.25f;
  s.area = 0.1f;
  s.gravity = Vec3(0, 0.35f, 0);
  s.drag = 0.3f;
  s.sizeStart = 0.12f;
  s.sizeEnd = 0.5f;
  s.colorStart = {110, 106, 102};
  s.colorEnd = {170, 170, 174};
  s.alphaStart = 0.4f;
  s.fadeIn = 0.15f;
  return s;
}

Particles::Settings Particles::fire() {
  Settings s;
  s.rate = 60;
  s.life = {0.35f, 0.8f};
  s.speed = {0.6f, 1.3f};
  s.spread = 0.25f;
  s.area = 0.14f;
  s.gravity = Vec3(0, 1.6f, 0);
  s.sizeStart = 0.17f;
  s.sizeEnd = 0.03f;
  s.colorStart = {255, 176, 60};
  s.colorEnd = {214, 40, 8};
  s.alphaStart = 0.75f;
  s.alphaEnd = 0.1f;
  s.fadeIn = 0.1f;
  s.glow = 1;
  s.additive = true;
  return s;
}

Particles::Settings Particles::sparks() {
  Settings s;
  s.life = {0.25f, 0.7f};
  s.speed = {2, 6};
  s.spread = 1.1f;
  s.gravity = Vec3(0, -9.81f, 0);
  s.sizeStart = 0.035f;
  s.sizeEnd = 0.01f;
  s.colorStart = {255, 236, 170};
  s.colorEnd = {255, 96, 20};
  s.alphaEnd = 0.6f;
  s.glow = 1;
  return s;
}

Particles::Settings Particles::dust() {
  Settings s;
  s.life = {0.4f, 0.9f};
  s.speed = {0.4f, 1.3f};
  s.spread = 1.4f;
  s.drag = 2.5f;
  s.sizeStart = 0.07f;
  s.sizeEnd = 0.24f;
  s.colorStart = s.colorEnd = {190, 180, 164};
  s.alphaStart = 0.45f;
  return s;
}

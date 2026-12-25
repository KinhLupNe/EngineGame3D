/**
 * @file Realm.h
 * @brief Những thứ mọi phần của game cùng dùng: thế giới vật lý, tiếng, hiệu ứng, và vài phép tính nhỏ
 */
#ifndef REALM_H
#define REALM_H
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/physics/Physics.h"
#include "engine/scene/CameraRig.h"
#include "engine/scene/Particles.h"
#include "modules/craft/Shapes.h"
#include "modules/craft/Synth.h"

inline constexpr float GRAVITY = 20, PI = 3.14159265f;

inline Vec3 flat(const Vec3 &v) { return Vec3(v.x, 0, v.z); }
inline float flatLength(const Vec3 &v) { return std::sqrt(v.x * v.x + v.z * v.z); }
// hướng mặt: 0 là nhìn về -z, tăng dần thì quay sang trái
inline Vec3 forwardOf(float yaw) { return Vec3(-std::sin(yaw), 0, -std::cos(yaw)); }
inline float yawOf(const Vec3 &way) { return std::atan2(-way.x, -way.z); }
inline float turnBetween(float from, float to) { return std::remainder(to - from, 2 * PI); }
// quay dần về phía to, nhanh nhất là rate radian mỗi giây
inline float turnTo(float from, float to, float rate, float seconds) {
  return from + std::clamp(turnBetween(from, to), -rate * seconds, rate * seconds);
}
inline Vec3 lightOf(const Color &color) { return Vec3(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f); }

// Lúc nào trong động tác thì lưỡi vũ khí quét qua trước mặt, tính bằng giây
struct Strike {
  float from = 0.3f, to = 0.5f, length = 1;
};

// Tự tìm: lúc đầu mũi vũ khí ở phía trước người mà đang lao nhanh nhất
inline Strike findStrike(const std::shared_ptr<const ModelFile> &file, const std::string &clip) {
  AnimatedModel puppet(file);
  const Model &hand = puppet.getBone("handslot.r");
  Strike strike;
  strike.length = file->clips[file->findClip(clip)].length;
  const float tick = 1 / 60.0f;
  Vec3 last;
  float best = 0, peak = strike.length / 2;
  for (float time = 0; time <= strike.length; time += tick) {
    puppet.showAt(clip, time);
    const Vec4 tip = hand.getWorldMatrix() * Vec4(0, 1.1f, 0, 1);
    const Vec3 now(tip.x, tip.y, tip.z);
    const float speed = lengthOf(now - last) / tick;
    if (time > 0 && now.z > 0.35f && speed > best) {
      best = speed;
      peak = time;
    }
    last = now;
  }
  strike.from = (std::max)(0.05f, peak - 0.09f);
  strike.to = (std::min)(strike.length, peak + 0.1f);
  return strike;
}

struct Realm {
  Engine &engine;
  Scene &scene;
  PhysicsWorld physics{Vec3(0, -GRAVITY, 0)};
  CameraRig rig;
  Camera camera;
  PointLight lens{Vec3(), 7.5f, Vec3(0.92f, 0.86f, 1), 0.62f}; // đi theo camera, cho lưng nhân vật khỏi tối thui lúc ngược nắng
  float clock = 0;

  Particles dust{Particles::dust()}, sparks{Particles::sparks()}, bones, glitter;

  std::shared_ptr<const Sound> swing, heavySwing, cut, clang, parry, hurt, roll, step, land, drink, death, wake, growl, thud, shrine, chime, gate, shatter;

  explicit Realm(Engine &engine) : engine(engine), scene(engine.render.getScene()) {
    bones.settings.life = {0.5f, 1.1f};
    bones.settings.speed = {1.5f, 4.5f};
    bones.settings.spread = 1.0f;
    bones.settings.gravity = Vec3(0, -12, 0);
    bones.settings.sizeStart = 0.06f;
    bones.settings.sizeEnd = 0.04f;
    bones.settings.colorStart = {236, 228, 206};
    bones.settings.colorEnd = {200, 188, 160};
    glitter.settings.life = {0.6f, 1.6f};
    glitter.settings.speed = {0.4f, 1.8f};
    glitter.settings.spread = 3.15f;
    glitter.settings.gravity = Vec3(0, 0.8f, 0);
    glitter.settings.sizeStart = 0.05f;
    glitter.settings.sizeEnd = 0.01f;
    glitter.settings.colorStart = {255, 216, 120};
    glitter.settings.colorEnd = {255, 140, 40};
    glitter.settings.glow = 1.6f;
    glitter.settings.additive = true;
    for (Particles *cloud : {&dust, &sparks, &bones, &glitter})
      scene.addParticles(cloud);
    scene.addLight(&lens);

    swing = soundOf(Synth::WIND, 0.28f, 78);
    heavySwing = soundOf(Synth::WIND, 0.45f, 66);
    cut = soundOf(Synth::HIT, 0.22f, 58);
    clang = soundOf(Synth::BELL, 0.35f, 79);
    parry = soundOf(Synth::BELL, 0.9f, 86, 0.2f);
    hurt = soundOf(Synth::BOOM, 0.35f, 48);
    roll = soundOf(Synth::WIND, 0.3f, 58);
    step = soundOf(Synth::HIT, 0.12f, 36);
    land = soundOf(Synth::HIT, 0.2f, 34);
    death = soundOf(Synth::BOOM, 1.4f, 34, 0.3f);
    wake = soundOf(Synth::HIT, 0.5f, 44, 0.3f);
    growl = soundOf(Synth::CHOIR, 1.6f, 33, 0.3f);
    thud = soundOf(Synth::BOOM, 0.7f, 36);
    gate = soundOf(Synth::RISE, 1.6f, 34, 0.3f);
    shatter = soundOf(Synth::BELL, 0.6f, 92, 0.2f);
    const auto tune = [](std::initializer_list<std::pair<float, float>> notes, float seconds) {
      Synth synth(seconds);
      for (const auto &[at, note] : notes)
        synth.add(Synth::BELL, at, seconds - at, note, 0.6f);
      return synth.finish(0.7f, true);
    };
    drink = tune({{0, 67}, {0.12f, 71}, {0.24f, 74}}, 1.0f);
    shrine = tune({{0, 57}, {0.18f, 64}, {0.36f, 69}, {0.54f, 72}, {0.8f, 76}}, 3.0f);
    chime = tune({{0, 76}, {0.09f, 83}}, 1.0f);
  }

  void sound(const std::shared_ptr<const Sound> &which, const Vec3 &place, float volume = 0.6f, float pitch = 1) {
    engine.audio.playAt(which, place, {.volume = volume, .pitch = pitch, .fullWithin = 5, .silentBeyond = 34});
  }

  void burst(Particles &cloud, const Vec3 &place, int count, const Vec3 &way = Vec3(0, 1, 0)) {
    cloud.position = place;
    cloud.direction = way;
    cloud.burst(count);
  }

  void update(float seconds) {
    clock += seconds;
    for (Particles *cloud : {&dust, &sparks, &bones, &glitter})
      cloud->update(seconds);
  }
};

// Vệt sáng cong theo đường lưỡi vũ khí vừa quét qua
class SwingTrail {
private:
  static constexpr size_t LENGTH = 9;
  struct Edge {
    Vec3 low, high;
  };
  Realm &realm;
  std::vector<Edge> edges; // mới nhất nằm cuối
  Model model;

public:
  explicit SwingTrail(Realm &realm) : realm(realm) {
    // sát lưỡi thì đậm, đuôi mờ dần: mỗi đoạn một độ trong
    auto pictures = std::make_shared<std::vector<Texture>>();
    for (size_t i = 0; i < LENGTH; i++) {
      const float t = static_cast<float>(i + 1) / LENGTH;
      pictures->emplace_back(1, std::vector<Texel>{{{255, 255, 255}, static_cast<uint8_t>(18 + 150 * t * t)}});
    }
    model.mesh = std::make_shared<Mesh>();
    model.mesh->textures = pictures;
    model.castsShadow = false;
    model.takesDecals = false;
    model.name = "vệt vũ khí";
    model.visible = false;
    realm.scene.addModel(&model);
  }

  SwingTrail(const SwingTrail &) = delete;
  SwingTrail &operator=(const SwingTrail &) = delete;

  ~SwingTrail() { realm.scene.removeModel(&model); }

  // gọi mỗi bước. hand: xương cầm vũ khí, from và to: khúc nào của vũ khí để lại vệt.
  void update(bool swinging, const Model &hand, float from, float to, const Color &color, float glow) {
    if (swinging) {
      const Mat4 world = hand.getWorldMatrix();
      const auto at = [&](float along) {
        const Vec4 p = world * Vec4(0, along, 0, 1);
        return Vec3(p.x, p.y, p.z);
      };
      edges.push_back({at(from), at(to)});
      if (edges.size() > LENGTH + 1)
        edges.erase(edges.begin());
    } else if (!edges.empty()) {
      edges.erase(edges.begin(), edges.begin() + (std::min)(size_t{2}, edges.size()));
    }
    Mesh &mesh = *model.mesh;
    mesh.vertices.clear();
    mesh.indices.clear();
    mesh.cornerUVs.clear();
    mesh.triangleTextures.clear();
    model.visible = edges.size() > 1;
    if (!model.visible)
      return;
    model.color = color;
    model.glow = glow;
    for (const Edge &edge : edges)
      for (const Vec3 &place : {edge.low, edge.high})
        mesh.vertices.emplace_back(place, Vec3(0, 1, 0));
    for (uint32_t i = 0; i + 1 < edges.size(); i++) {
      const uint32_t a = i * 2, b = a + 1, c = a + 2, d = a + 3;
      for (const uint32_t k : {a, c, d, a, d, b, a, d, c, a, b, d}) // hai mặt
        mesh.indices.push_back(k);
      mesh.cornerUVs.insert(mesh.cornerUVs.end(), 12, Vec2(0, 0));
      mesh.triangleTextures.insert(mesh.triangleTextures.end(), 4, static_cast<uint16_t>(LENGTH - (edges.size() - 1) + i));
    }
  }
};
#endif

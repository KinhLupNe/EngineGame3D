/**
 * Khúc phim ngắn phô diễn engine: ngôi đền trên biển, từ hoàng hôn tới đêm trăng.
 * Camera tự bay, hết phim thì chiếu lại. Bật sẵn path tracing, F6 để so với cách vẽ thường.
 * Bấm W A S D bất cứ lúc nào là cầm được hiệp sĩ: Space nhảy, Ctrl chạy, chuột trái hay F chém. Chém vào khối
 * pha lê thì tượng thức dậy và tường nổ. Enter để xem phim tiếp.
 * C cầm camera tự bay (W A S D, Space lên, Shift xuống, Ctrl nhanh), bấm C lần nữa thì phim chạy tiếp.
 * R chiếu lại từ đầu, H ẩn hiện chú thích, P dừng phim.
 */
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/physics/Physics.h"
#include "engine/platform/ImageFile.h"
#include "engine/render/DayCycle.h"
#include "engine/scene/CameraRig.h"
#include "engine/scene/Particles.h"
#include "modules/craft/Shapes.h"
#include "modules/craft/Synth.h"
#include <array>
#include <deque>
#include <future>

static const float PI = 3.14159265f;
static const float FLOOR = 2.5f;                  // nền đền cao hơn mặt biển chừng này
static const Vec3 HEART(0, FLOOR + 4.6f, -16);    // tâm khối pha lê
static const float BLAST = 43.5f, ENDING = 69;    // giây thứ mấy trong phim

struct View {
  float time;
  Vec3 place, look;
  float lens = 1.0f; // góc nhìn dọc, radian
};

// một cảnh quay liền mạch, sang cảnh kế thì cắt
struct Shot {
  std::string caption;
  float mist; // sương dày cỡ nào: trong đền cần để thấy tia nắng, ngoài trời thì loãng cho nét
  std::vector<View> keys;

  static Vec3 curve(const Vec3 &a, const Vec3 &b, const Vec3 &c, const Vec3 &d, float t) {
    return (b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * (t * t) + (b * 3 - a - c * 3 + d) * (t * t * t)) * 0.5f;
  }

  View at(float time) const {
    size_t i = 0;
    while (i + 2 < keys.size() && keys[i + 1].time < time)
      i++;
    const View &b = keys[i], &c = keys[i + 1], &a = keys[i ? i - 1 : 0], &d = keys[(std::min)(i + 2, keys.size() - 1)];
    const float t = std::clamp((time - b.time) / (c.time - b.time), 0.0f, 1.0f);
    return {time, curve(a.place, b.place, c.place, d.place, t), curve(a.look, b.look, c.look, d.look, t), b.lens + (c.lens - b.lens) * smoothStep(t)};
  }
};

static const std::vector<Shot> &film() {
  static const std::vector<Shot> shots = {
      {"mặt nước soi bóng", 0,
       {{0, Vec3(-46, 1.2f, 46), Vec3(-90, 9, 30), 0.95f},
        {4, Vec3(-34, 1.5f, 47), Vec3(-30, 7, 0), 0.95f},
        {8, Vec3(-16, 2.6f, 46), Vec3(-3, 8, 0), 0.95f},
        {11.6f, Vec3(-1, 5, 36), Vec3(0, 8, -6), 1.0f}}},
      {"tia nắng qua khe cửa", 0.13f,
       {{11.6f, Vec3(2.6f, FLOOR + 1.1f, 23), Vec3(0, FLOOR + 3, 8), 1.05f},
        {16, Vec3(-2.4f, FLOOR + 1.7f, 15.5f), Vec3(0.4f, FLOOR + 2.6f, 2), 1.05f},
        {20, Vec3(2.2f, FLOOR + 2.0f, 7.5f), Vec3(0, FLOOR + 3.2f, -8), 1.05f},
        {24, Vec3(0.6f, FLOOR + 2.4f, 1.5f), Vec3(0, FLOOR + 4.2f, -16), 1.0f}}},
      {"vàng, pha lê, ngày sang đêm", 0,
       {{24, HEART + Vec3(-4.3f, -2.6f, 6.2f), HEART, 0.95f},
        {27.5f, HEART + Vec3(-2.4f, -1.6f, 7.2f), HEART + Vec3(0, 0.2f, 0), 0.9f},
        {31.5f, HEART + Vec3(2.2f, 0.6f, 7.0f), HEART, 0.85f},
        {35.6f, HEART + Vec3(4.3f, 2.4f, 5.6f), HEART, 0.8f}}},
      {"nhân vật có xương, lửa thật", 0,
       {{35.6f, Vec3(-1.9f, FLOOR + 1.0f, -8.4f), Vec3(0.1f, FLOOR + 1.35f, -5), 0.85f},
        {39.4f, Vec3(-1.0f, FLOOR + 1.35f, -7.9f), Vec3(0, FLOOR + 1.45f, -5), 0.8f}}},
      {"", 0,
       {{39.4f, Vec3(2.7f, FLOOR + 0.45f, 0.6f), Vec3(0, FLOOR + 4.4f, -14), 1.15f},
        {43.4f, Vec3(1.5f, FLOOR + 0.7f, -0.8f), Vec3(0, FLOOR + 4.8f, -16), 1.05f}}},
      {"vật lý, quay chậm", 0,
       {{43.4f, Vec3(-6.5f, FLOOR + 1.0f, -45), Vec3(0, FLOOR + 5.2f, -25), 0.8f},
        {47.6f, Vec3(-3.4f, FLOOR + 1.6f, -41.5f), Vec3(0.4f, FLOOR + 4.6f, -25), 0.86f}}},
      {"trăng soi qua lỗ thủng", 0,
       {{47.6f, Vec3(-1.4f, FLOOR + 2.4f, 1.5f), Vec3(0, FLOOR + 5, -20), 1.05f},
        {51, Vec3(1.6f, FLOOR + 7.8f, -9), Vec3(1, FLOOR + 5.5f, -40), 1.1f},
        {55, Vec3(2.0f, FLOOR + 9.6f, -22), Vec3(4, FLOOR + 3.5f, -56), 1.15f}}},
      {"đèn, trăng và biển đêm", 0,
       {{55, Vec3(-22, 2.6f, -48), Vec3(-2, 7.5f, -16), 0.95f},
        {59.5f, Vec3(2, 5.5f, -53), Vec3(0, 8.5f, -14), 0.95f},
        {64, Vec3(27, 9.5f, -44), Vec3(0, 9.5f, -10), 0.95f},
        {ENDING, Vec3(40, 14, -30), Vec3(0, 10.5f, -8), 0.95f}}},
  };
  return shots;
}

// nhạc cả phim, tính bằng công thức, các mốc khớp với chỗ cắt cảnh
static std::shared_ptr<const Sound> compose() {
  Synth tune(ENDING + 1.5f);
  struct Chord {
    float start, end;
    std::array<int, 4> notes; // nốt đầu là bè trầm
  };
  static const Chord CHORDS[] = {
      {0, 6.2f, {38, 57, 62, 65}},      {5.8f, 12, {34, 58, 62, 65}},     {11.6f, 15.2f, {41, 57, 60, 65}},
      {14.7f, 18.3f, {36, 55, 60, 64}}, {17.8f, 21.4f, {38, 57, 62, 65}}, {20.9f, 24.6f, {34, 58, 62, 65}},
      {24, 27.5f, {43, 58, 62, 67}},    {27, 30.5f, {41, 57, 62, 65}},    {30, 33.2f, {39, 58, 63, 67}},
      {32.7f, 36, {33, 57, 61, 64}},    {35.6f, 39.8f, {38, 57, 62, 65}}, {39.4f, 43.4f, {33, 57, 61, 67}},
      {45.6f, 48.8f, {34, 58, 62, 65}}, {48.3f, 51.5f, {36, 60, 64, 67}}, {51, 55.4f, {38, 62, 66, 69}},
      {55, 58.6f, {38, 57, 62, 66}},    {58.2f, 61.8f, {33, 57, 61, 64}}, {61.4f, 65, {35, 59, 62, 66}},
      {64.6f, 70, {31, 59, 62, 67}},
  };
  for (const Chord &chord : CHORDS) {
    const float length = chord.end - chord.start;
    const bool grand = chord.start > 45;
    tune.add(Synth::BASS, chord.start, length + 0.5f, static_cast<float>(chord.notes[0]), 0.5f);
    for (int i = 1; i < 4; i++) {
      const float side = (i - 2) * 0.55f;
      tune.add(Synth::PAD, chord.start, length + 0.6f, static_cast<float>(chord.notes[i]), 0.17f, side);
      if (chord.start >= 24)
        tune.add(Synth::CHOIR, chord.start, length + 0.6f, static_cast<float>(chord.notes[i] + (grand ? 12 : 0)), grand ? 0.2f : 0.12f, -side);
    }
    // đàn gảy rải từng nốt của hợp âm
    if (chord.start > 11 && chord.start < 35) {
      static const int WALK[] = {1, 2, 3, 2, 1, 3, 2, 3};
      int k = 0;
      for (float t = chord.start; t < chord.end - 0.5f; t += 0.3875f, k++)
        tune.add(Synth::PLUCK, t, 1.4f, static_cast<float>(chord.notes[WALK[k % 8]] + 12), 0.13f, k % 2 ? 0.5f : -0.5f);
    }
    if (grand) {
      int k = 0;
      for (float t = chord.start; t < chord.end - 0.6f; t += 0.45f, k++)
        tune.add(Synth::BELL, t, 2.4f, static_cast<float>(chord.notes[1 + (k * 2) % 3] + 24), 0.07f, std::sin(k * 1.3f) * 0.7f);
    }
  }
  for (const auto &[start, note] : {std::pair(1.0f, 81), std::pair(2.6f, 77), std::pair(4.4f, 74), std::pair(7.0f, 77), std::pair(9.0f, 74)})
    tune.add(Synth::BELL, start, 3, static_cast<float>(note), 0.14f, 0.3f);
  // trống dồn trước lúc nổ
  for (float t = 35.6f, gap = 0.775f; t < 42.7f; t += gap, gap = (std::max)(0.19f, gap * 0.92f))
    tune.add(Synth::BOOM, t, 0.7f, 31, 0.3f + (t - 35.6f) * 0.03f);
  tune.add(Synth::RISE, 38.6f, BLAST - 38.6f - 0.15f, 45, 0.55f);
  tune.echo(0.42f, 2.8f);
  tune.press(2.6f);
  tune.add(Synth::BOOM, BLAST, 4, 24, 0.9f);
  tune.add(Synth::BOOM, 51, 2.5f, 26, 0.6f);
  tune.add(Synth::BOOM, 55, 2.5f, 26, 0.5f);
  return tune.finish(0.85f);
}

// Nhạc nền lúc người xem cầm hiệp sĩ, lặp mãi. grand: sau khi tường đã nổ.
static std::shared_ptr<const Sound> composeLoop(bool grand) {
  static const int CALM[4][4] = {{38, 57, 62, 65}, {34, 58, 62, 65}, {41, 57, 60, 65}, {36, 55, 60, 64}};
  static const int GRAND[4][4] = {{38, 57, 62, 66}, {33, 57, 61, 64}, {35, 59, 62, 66}, {31, 59, 62, 67}};
  Synth tune(27);
  for (int i = 0; i < 4; i++) {
    const int(&chord)[4] = (grand ? GRAND : CALM)[i];
    const float at = i * 6.0f;
    tune.add(Synth::BASS, at, 6.2f, static_cast<float>(chord[0]), 0.45f);
    for (int k = 1; k < 4; k++) {
      tune.add(Synth::PAD, at, 6.6f, static_cast<float>(chord[k]), 0.17f, (k - 2) * 0.55f);
      tune.add(Synth::CHOIR, at, 6.6f, static_cast<float>(chord[k] + (grand ? 12 : 0)), grand ? 0.16f : 0.07f, (2 - k) * 0.55f);
    }
    for (int k = 0; k < 15; k++)
      tune.add(grand ? Synth::BELL : Synth::PLUCK, at + k * 0.4f, 1.6f, static_cast<float>(chord[1 + (k * 2 + k / 3) % 3] + (grand ? 24 : 12)),
               grand ? 0.07f : 0.11f, k % 2 ? 0.5f : -0.5f);
  }
  tune.echo(0.4f, 2.6f);
  tune.wrap(24);
  tune.press(1.8f);
  return tune.finish(0.7f);
}

// từ lúc kiếm chạm pha lê tới lúc tường nổ
static std::shared_ptr<const Sound> composeStrike(float seconds) {
  Synth tune(seconds + 5);
  tune.add(Synth::BELL, 0, 3, 74, 0.6f);
  tune.add(Synth::BELL, 0.05f, 3, 81, 0.4f);
  tune.add(Synth::RISE, 0.3f, seconds - 0.4f, 45, 0.7f);
  for (float t = 0.4f, gap = 0.6f; t < seconds - 0.4f; t += gap, gap = (std::max)(0.18f, gap * 0.88f))
    tune.add(Synth::BOOM, t, 0.6f, 31, 0.3f + t * 0.08f);
  tune.echo(0.3f, 2.4f);
  tune.add(Synth::BOOM, seconds, 4.5f, 24, 1.6f);
  return tune.finish(0.95f);
}

class Showcase : public Game {
private:
  Engine *engine = nullptr;
  Scene *scene = nullptr;
  Camera camera;
  std::future<std::shared_ptr<const Sound>> composing;
  bool started = false, free = false, captions = true, stopped = false;
  int lastPicture = -1;
  float time = 0;      // giây trong phim
  float world = 0;     // giây trong thế giới, quay chậm thì trôi chậm
  float flash = 0, shake = 0, power = 0;
  bool blasted = false, struck = false, swung = false;
  std::shared_ptr<const Font> small, big;
  std::shared_ptr<const Sound> stone, splash, clank, whoosh;

  struct Block {
    Model model;
    BodyId body = NO_BODY;
    bool wet = false;
  };

  struct Brazier {
    Particles fire{Particles::fire()}, smoke{Particles::smoke()};
    PointLight light{Vec3(), 11, Vec3(1, 0.52f, 0.2f), 0};
    float lit = 0, start = 0;
  };

  struct Shard { // mảnh pha lê bay quanh, mỗi mảnh một màu
    Model model;
    PointLight light{Vec3(), 9, Vec3(1, 1, 1), 0};
    float angle = 0, radius = 0, height = 0, speed = 1;
    bool sea = false; // nổ xong mới trồi lên từ biển
  };

  std::unique_ptr<PhysicsWorld> physics;
  std::deque<Model> fixed;
  std::deque<Block> blocks;
  std::deque<Brazier> braziers;
  std::deque<Shard> shards;
  std::array<Model, 3> rings;
  Model water, crystal, core, beam;
  PointLight heartLight{HEART, 24, Vec3(0.45f, 0.85f, 1), 1.2f};
  Particles motes, sparks{Particles::sparks()}, dust{Particles::dust()}, spray, gather;
  std::unique_ptr<AnimatedModel> knight;

  // người xem cầm hiệp sĩ. player phải mất trước thế giới vật lý nên khai sau nó.
  static constexpr float WAITING = 36, SETTLED = 59; // đồng hồ của cảnh đứng chờ ở đây trước khi chém, và sau khi mọi thứ xong
  bool playing = false, awake = false, swordLanded = true;
  std::unique_ptr<Character> player;
  CameraRig rig;
  Vec3 walk;
  float facing = 0, airTime = 0, viewDistance = 4.4f, sink = 0, skyTime = 0;
  std::future<std::array<std::shared_ptr<const Sound>, 3>> extras;
  std::array<std::shared_ptr<const Sound>, 3> tracks; // êm, hào hùng, cú đánh
  VoiceId music = NO_VOICE;
  std::array<std::unique_ptr<AnimatedModel>, 2> giants;
  std::shared_ptr<Material> gold;
  std::deque<PointLight> footlights; // rọi tượng từ dưới lên

  Model &put(std::shared_ptr<Mesh> mesh, const Color &color = {255, 255, 255}, const Vec3 &place = {}) {
    Model &model = fixed.emplace_back(place, std::move(mesh));
    model.color = color;
    scene->addModel(&model);
    return model;
  }

  void addFixed(const Vec3 &center, const Vec3 &size) {
    BodySettings settings;
    settings.motion = Motion::FIXED;
    physics->add(Shape::box(size), center, {}, settings);
  }

  // người đi không xuyên qua được: va chạm theo đúng từng tam giác, nên chui được qua cửa sổ
  void makeSolid(const Model &model) {
    BodySettings settings;
    settings.motion = Motion::FIXED;
    physics->add(Shape::triangles(*model.mesh), Vec3(), {}, settings);
  }

  // ---------------------------- dựng cảnh ----------------------------

  void buildSea() {
    water.mesh = makeWater(132, 62, 22, 0.09f);
    water.color = {104, 150, 166};
    water.gloss = 0.97f;
    water.name = "biển";
    water.castsShadow = false;
    water.matter = Matter::WATER;
    scene->addModel(&water);
    Builder far;
    far.tile = 50;
    const float inner = 54, outer = 420; // mặt biển phía xa, phẳng cho nhẹ
    for (int side = 0; side < 4; side++) {
      const Quat turn = Quat::around(Vec3(0, 1, 0), side * PI / 2);
      far.quad(turn.rotate(Vec3(-outer, -0.12f, outer)), turn.rotate(Vec3(outer, -0.12f, outer)), turn.rotate(Vec3(inner, -0.12f, inner)),
               turn.rotate(Vec3(-inner, -0.12f, inner)));
    }
    Model &rest = put(far.build(), water.color);
    rest.gloss = water.gloss;
    rest.castsShadow = false;
    rest.matter = Matter::WATER;

    // đảo đá, và mấy hòn đảo xa cho chân trời khỏi trống
    Builder rocks;
    rocks.tile = 5;
    rocks.color = {150, 138, 126};
    rocks.rock(Vec3(0, -1.6f, 0), Vec3(40, 6.4f, 74), 3, 18);
    Dice dice(11);
    for (int i = 0; i < 34; i++) {
      const float angle = i * 0.1848f + dice.between(-0.05f, 0.05f), wide = dice.between(2, 5.5f);
      rocks.rock(Vec3(std::sin(angle) * dice.between(15.5f, 19), dice.between(-0.6f, 0.6f), std::cos(angle) * dice.between(29, 35)),
                 Vec3(wide, dice.between(1.6f, 4), wide * dice.between(0.7f, 1.2f)), 40 + i);
    }
    for (int i = 0; i < 12; i++) {
      const float angle = 0.4f + i * 0.52f, away = dice.between(120, 190), wide = dice.between(18, 46);
      rocks.rock(Vec3(std::sin(angle) * away, -2, std::cos(angle) * away), Vec3(wide, dice.between(12, 44), wide * 0.8f), 90 + i, 8);
    }
    Model &island = put(rocks.build(onePicture(paintGround({205, 195, 182}, 5))));
    island.name = "đảo đá";
    makeSolid(island);
  }

  void buildTemple() {
    const Pictures pictures = std::make_shared<const std::vector<Texture>>(std::vector<Texture>{
        paintBricks({214, 198, 172}, 2), paintGround({224, 212, 190}, 8)});
    enum { BRICK, PLAIN };

    // sàn cẩm thạch bóng, tách riêng để soi gương
    Builder marble;
    marble.tile = 4;
    marble.quad(Vec3(-10, FLOOR, 24), Vec3(10, FLOOR, 24), Vec3(10, FLOOR, -26), Vec3(-10, FLOOR, -26));
    Model &floor = put(marble.build(onePicture(paintSlabs({196, 186, 170}, {52, 58, 72}, 4))));
    floor.gloss = 0.88f;
    floor.name = "sàn cẩm thạch";

    Builder base;
    base.tile = 3;
    base.box(Vec3(0, FLOOR / 2 - 0.52f, -1), Vec3(24, FLOOR + 1, 52));
    base.picture = PLAIN;
    base.box(Vec3(-11, FLOOR - 0.01f, -1), Vec3(2, 0.1f, 52));
    base.box(Vec3(11, FLOOR - 0.01f, -1), Vec3(2, 0.1f, 52));
    base.box(Vec3(0, FLOOR - 0.01f, 24.5f), Vec3(20, 0.1f, 1));
    for (int i = 0; i < 8; i++) // bậc thềm xuống tận mặt nước
      base.box(Vec3(0, FLOOR - 0.3f - i * 0.3f - 0.75f, 25.4f + i * 0.8f), Vec3(13 + i * 0.7f, 1.5f, 0.8f));
    Model &ground = put(base.build(pictures));
    ground.name = "nền đền";
    makeSolid(ground);

    // hai hàng cột, vài cây phía trước đã gãy
    Dice dice(21);
    for (const float side : {-1.0f, 1.0f}) {
      Builder row;
      row.tile = 2;
      for (int i = 0; i < 9; i++) {
        const float x = side * 5.6f, z = 20 - i * 4.0f;
        const bool broken = side < 0 ? i == 1 : i == 0;
        const float tall = broken ? 3.4f + i : 8;
        row.picture = PLAIN;
        row.box(Vec3(x, FLOOR + 0.25f, z), Vec3(1.7f, 0.5f, 1.7f));
        row.tube(Vec3(x, FLOOR + 0.5f, z), 0.72f, 0.7f, 0.25f, 14);
        row.tube(Vec3(x, FLOOR + 0.7f, z), 0.58f, 0.48f, tall - 0.7f, 14);
        if (broken) {
          row.rock(Vec3(x, FLOOR + tall, z), Vec3(1.05f, 0.7f, 1.05f), 300 + i, 7);
          row.tube(Vec3(x + side * 1.8f, FLOOR + 0.48f, z + 1), 0.5f, 0.47f, 3.2f, 14, Quat::around(Vec3(1, 0, side * 0.3f), 1.5708f));
          continue;
        }
        row.tube(Vec3(x, FLOOR + tall, z), 0.5f, 0.85f, 0.45f, 14);
        row.box(Vec3(x, FLOOR + tall + 0.6f, z), Vec3(1.8f, 0.3f, 1.8f));
        row.picture = BRICK;
        const bool nextBroken = side < 0 && i == 0;
        if (i < 8 && !nextBroken)
          row.box(Vec3(x, FLOOR + tall + 1.15f, z - 2), Vec3(1.1f, 0.8f, 4.02f));
      }
      Model &columns = put(row.build(pictures));
      columns.name = "hàng cột";
      makeSolid(columns);
    }

    // sườn mái vòm chỉ còn trơ xương, nhìn thấy trời
    Builder ribs;
    ribs.tile = 2;
    for (int i = 2; i < 9; i++) {
      if (i == 4)
        continue;
      const float z = 20 - i * 4.0f;
      ribs.arch(Vec3(-5.2f, FLOOR + 9.4f, z), Vec3(5.2f, FLOOR + 9.4f, z), 0.65f, 0.8f, 14);
    }
    put(ribs.build(pictures)).name = "vòm";

    // tường hai bên với cửa sổ cao: nắng xiên qua đây
    for (const float side : {-1.0f, 1.0f}) {
      Builder wall;
      wall.tile = 3;
      const float x = side * 10.3f;
      for (int i = 0; i < 10; i++) {
        const float z = 18 - i * 4.0f;
        const float tall = i == 0 ? 3.5f : i == 1 ? 6.2f : 9.2f;
        wall.box(Vec3(x, FLOOR + tall / 2, z), Vec3(1, tall, 1.5f));
        if (i == 9)
          break;
        wall.box(Vec3(x, FLOOR + 0.5f, z - 2), Vec3(0.8f, 1, 2.52f));
        if (i >= 2) {
          wall.arch(Vec3(x, FLOOR + 6.1f, z - 0.75f), Vec3(x, FLOOR + 6.1f, z - 3.25f), 0.45f, 0.95f, 8);
          wall.box(Vec3(x, FLOOR + 8.5f, z - 2), Vec3(0.8f, 1.4f, 2.52f));
        }
      }
      Model &windows = put(wall.build(pictures));
      windows.name = "tường";
      makeSolid(windows);
    }

    // bệ tròn ba bậc đỡ khối pha lê
    Builder dais;
    dais.tile = 2;
    dais.picture = PLAIN;
    for (int i = 0; i < 3; i++)
      dais.tube(Vec3(HEART.x, FLOOR + i * 0.3f, HEART.z), 4.6f - i * 0.8f, 4.5f - i * 0.8f, 0.3f, 36);
    Model &steps = put(dais.build(pictures));
    steps.name = "bệ";
    makeSolid(steps);

    addFixed(Vec3(0, FLOOR - 1.5f, -1), Vec3(24, 3, 52));
    addFixed(Vec3(0, -6, 0), Vec3(200, 1, 200)); // đáy biển
  }

  void buildHeart() {
    gold = std::make_shared<Material>();
    gold->name = "vàng";
    gold->color = {255, 196, 92};
    gold->gloss = 0.93f;
    for (int i = 0; i < 3; i++) {
      rings[i].mesh = makeRing(2.35f + i * 0.62f, 0.11f + i * 0.02f, 44, 6);
      rings[i].material = gold;
      rings[i].position = HEART;
      rings[i].name = "vòng vàng";
      scene->addModel(&rings[i]);
    }
    crystal.mesh = makeCrystal(0.95f, 3.7f);
    crystal.color = {190, 236, 255};
    crystal.refraction = 1.22f;
    crystal.position = HEART;
    crystal.name = "pha lê";
    scene->addModel(&crystal);
    core.mesh = std::make_shared<Mesh>(Mesh::createSphere(0.34f, 16));
    core.color = {150, 230, 255};
    core.glow = 3;
    core.position = HEART;
    core.castsShadow = beam.castsShadow = false;
    scene->addModel(&core);
    heartLight.setShadows(true);
    scene->addLight(&heartLight);

    beam.mesh = std::make_shared<Mesh>(Mesh::createCylinder(1, 1, 20));
    beam.color = {150, 225, 255};
    beam.glow = 2.5f;
    beam.scale = Vec3(0.01f, 0.01f, 0.01f);
    beam.position = Vec3(0, -30, 0);
    scene->addModel(&beam);

    // cổng vàng sau bệ, gắn mười hai viên sáng
    Model &gate = put(makeRing(5.4f, 0.32f, 52, 8), {255, 255, 255}, Vec3(0, FLOOR + 5.3f, -22.4f));
    gate.material = gold;
    gate.name = "cổng";
    Builder runes;
    for (int i = 0; i < 12; i++) {
      const float angle = i * PI / 6;
      runes.box(Vec3(std::sin(angle) * 5.4f, std::cos(angle) * 5.4f, 0.3f), Vec3(0.34f, 0.62f, 0.3f), Quat::around(Vec3(0, 0, -1), angle));
    }
    Model &lit = put(runes.build(), {40, 170, 255}, Vec3(0, FLOOR + 5.3f, -22.4f));
    lit.glow = 0.9f;

    struct Look5 {
      Color color;
      Vec3 light;
    };
    static const Look5 LOOKS[] = {{{255, 40, 120}, Vec3(1, 0.3f, 0.6f)},  {{255, 150, 30}, Vec3(1, 0.7f, 0.25f)},
                                  {{30, 255, 130}, Vec3(0.3f, 1, 0.6f)}, {{130, 60, 255}, Vec3(0.6f, 0.4f, 1)},
                                  {{30, 140, 255}, Vec3(0.3f, 0.7f, 1)}, {{255, 80, 30}, Vec3(1, 0.42f, 0.25f)}};
    const auto small = makeCrystal(0.17f, 0.8f), tall = makeCrystal(0.55f, 2.6f);
    Dice dice(5);
    for (int i = 0; i < 6; i++) {
      Shard &shard = shards.emplace_back();
      shard.model.mesh = small;
      shard.model.color = LOOKS[i].color;
      shard.model.glow = 0.9f;
      shard.angle = i * PI / 3;
      shard.radius = 4.4f;
      shard.speed = 0.55f;
      shard.light = PointLight(HEART, 6, LOOKS[i].light, 0.45f);
    }
    for (int i = 0; i < 12; i++) {
      Shard &shard = shards.emplace_back();
      const Look5 &look = LOOKS[(i * 5 + 1) % 6];
      shard.model.mesh = tall;
      shard.model.color = look.color;
      shard.model.glow = 1.1f;
      shard.angle = i * PI / 6 + 0.2f;
      shard.radius = dice.between(27, 39);
      shard.height = dice.between(2.4f, 7);
      shard.speed = 0.03f;
      shard.sea = true;
      shard.model.position = Vec3(0, -20, 0);
      shard.light = PointLight(Vec3(0, -20, 0), 17, look.light, 1.3f);
    }
    for (Shard &shard : shards) {
      shard.model.castsShadow = false;
      scene->addModel(&shard.model);
      scene->addLight(&shard.light);
    }
  }

  void buildBraziers() {
    Builder bowls;
    bowls.color = {92, 78, 66};
    for (int i = 0; i < 8; i++) {
      const Vec3 foot((i % 2 ? 1 : -1) * 3.9f, FLOOR, 14 - (i / 2) * 8.0f);
      bowls.tube(foot, 0.42f, 0.16f, 0.35f, 10);
      bowls.tube(foot + Vec3(0, 0.3f, 0), 0.13f, 0.13f, 0.75f, 8);
      bowls.tube(foot + Vec3(0, 1.0f, 0), 0.2f, 0.52f, 0.35f, 12);
      Brazier &brazier = braziers.emplace_back();
      brazier.start = 25.5f + i * 0.42f; // trời tối tới đâu lửa bùng lên tới đó
      brazier.fire.position = foot + Vec3(0, 1.36f, 0);
      brazier.fire.settings.sizeStart *= 1.2f;
      brazier.smoke.position = foot + Vec3(0, 2.1f, 0);
      brazier.smoke.settings.rate *= 0.5f;
      brazier.fire.emitting = brazier.smoke.emitting = false;
      brazier.light.setPosition(foot + Vec3(0, 1.95f, 0));
      brazier.light.setShadows(i >= 2 && i < 6);
      scene->addParticles(&brazier.fire);
      scene->addParticles(&brazier.smoke);
      scene->addLight(&brazier.light);
    }
    Model &model = put(bowls.build());
    model.gloss = 0.4f;
    model.name = "chậu lửa";
    makeSolid(model);
  }

  void buildPeople() {
    const auto file = engine->assets.model("knight.glb");
    const auto dress = [](AnimatedModel &one) {
      for (const char *spare : {"1H_Sword_Offhand", "2H_Sword", "Badge_Shield", "Rectangle_Shield", "Spike_Shield"})
        one.showPart(spare, false);
    };
    knight = std::make_unique<AnimatedModel>(file);
    knight->scale = 0.78f;
    dress(*knight);
    knight->getPart("1H_Sword").gloss = 0.8f;
    knight->getPart("Knight_Helmet").gloss = 0.6f;
    knight->addTo(*scene);
    // hai pho tượng vàng khổng lồ cũng là chàng hiệp sĩ đó, phóng to và mạ vàng
    for (int i = 0; i < 2; i++) {
      giants[i] = std::make_unique<AnimatedModel>(file);
      AnimatedModel &giant = *giants[i];
      giant.showPart("1H_Sword_Offhand", false);
      giant.showPart("1H_Sword", false);
      for (const char *spare : {"Badge_Shield", "Rectangle_Shield", "Spike_Shield", "Round_Shield"})
        giant.showPart(spare, false);
      giant.scale = 3.3f;
      giant.position = Vec3(i ? 6.9f : -6.9f, FLOOR, -18.6f);
      giant.orientation = Quat::around(Vec3(0, 1, 0), i ? -0.75f : 0.75f);
      giant.setMaterial(gold);
      giant.addTo(*scene);
      BodySettings still;
      still.motion = Motion::FIXED;
      physics->add(Shape::capsule(1.3f, 7), giant.position + Vec3(0, 3.5f, 0), {}, still);
      giant.showAt("2H_Melee_Idle", 0.2f);
      giant.update(0);
      footlights.emplace_back(Vec3(i ? 4.6f : -4.6f, FLOOR + 1.2f, -13.6f), 13.0f, Vec3(1, 0.62f, 0.28f), 0.0f);
      scene->addLight(&footlights.back());
    }
  }

  // bức tường cuối đền: từng viên là một vật thật, lúc nổ thì bay
  void buildWall() {
    const Vec3 size(1.6f, 0.8f, 0.9f);
    auto mesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    mesh->textures = onePicture(paintGround({222, 206, 180}, 9));
    BodySettings settings;
    settings.mass = 60;
    settings.friction = 0.9f;
    Dice dice(31);
    for (int row = 0; row < 13; row++) {
      const float shift = row % 2 ? 0.8f : 0;
      for (int i = 0; i < 12; i++) {
        const float x = -9.2f + i * 1.61f + shift;
        if (std::abs(x) > 9.4f)
          continue;
        if (row > 9 && dice.next() < (row - 9) * 0.22f)
          continue; // mép trên sứt mẻ
        Block &block = blocks.emplace_back();
        block.model.mesh = mesh;
        block.model.scale = size * 0.985f;
        block.model.color = shade({255, 255, 255}, dice.between(0.82f, 1));
        block.model.name = "viên đá";
        block.body = physics->add(Shape::box(size), Vec3(x, FLOOR + 0.4f + row * 0.8f, -25.4f), {}, settings);
        physics->attach(block.body, block.model);
        scene->addModel(&block.model);
      }
    }
  }

  void buildAir() {
    motes.settings.rate = 26;
    motes.settings.life = {5, 9};
    motes.settings.speed = {0.05f, 0.3f};
    motes.settings.spread = 3.15f;
    motes.settings.area = 9;
    motes.settings.sizeStart = motes.settings.sizeEnd = 0.028f;
    motes.settings.colorStart = {255, 224, 150};
    motes.settings.colorEnd = {255, 180, 90};
    motes.settings.fadeIn = 0.3f;
    motes.settings.glow = 1;
    motes.settings.additive = true;
    motes.settings.limit = 260;
    motes.position = Vec3(0, FLOOR + 3.5f, -4);

    spray.settings = Particles::dust();
    spray.settings.colorStart = spray.settings.colorEnd = {225, 238, 246};
    spray.settings.speed = {2.5f, 6};
    spray.settings.spread = 0.5f;
    spray.settings.gravity = Vec3(0, -8, 0);
    spray.settings.life = {0.6f, 1.3f};
    spray.settings.sizeStart = 0.12f;
    spray.settings.sizeEnd = 0.3f;

    // hạt sáng từ mọi phía hút về khối pha lê
    gather.settings.rate = 0;
    gather.settings.life = {0.7f, 1.1f};
    gather.settings.speed = {0, 0};
    gather.settings.area = 5;
    gather.settings.sizeStart = 0.05f;
    gather.settings.sizeEnd = 0.02f;
    gather.settings.colorStart = {120, 210, 255};
    gather.settings.colorEnd = {255, 255, 255};
    gather.settings.glow = 1.5f;
    gather.settings.additive = true;
    gather.settings.alphaStart = 0.4f;
    gather.settings.alphaEnd = 1;
    gather.position = HEART;

    dust.settings.sizeEnd *= 3;
    dust.settings.life = {1.2f, 3};
    dust.settings.limit = 500;
    sparks.settings.limit = 700;
    for (Particles *cloud : {&motes, &sparks, &dust, &spray, &gather})
      scene->addParticles(cloud);
  }

  // ---------------------------- diễn ----------------------------

  void setSky() {
    // chém sớm thì đồng hồ của cảnh nhảy vọt tới đêm, trời đuổi theo dần cho êm
    skyTime = playing ? (std::min)(time, skyTime + 0.12f) : time;
    const float time = skyTime;
    const float hour = time < 11.6f ? 16.9f + time * 0.045f
                       : time < 24  ? 16.9f + (time - 11.6f) * 0.03f
                       : time < 35.6f ? 17.3f + smoothStep((time - 24) / 9.5f) * 3.36f
                                      : 20.66f + (time - 35.6f) * 0.03f;
    setTimeOfDay(engine->render, hour);
    const bool day = hour < 18.5f;
    // Nắng chiều xiên từ trái, trăng thì mọc ngay sau bức tường sắp đổ
    const Vec3 way = day ? Vec3(-0.86f, time < 11.6f ? 0.2f - time * 0.003f : 0.44f, -0.36f) : Vec3(0.10f, 0.30f, -0.95f);
    Sky sky = engine->render.getSky();
    sky.toSun = way.normalize() * (day ? 1.0f : -1.0f);
    engine->render.setSky(sky);
    DistantLight &light = engine->render.getShader().getDistantLight();
    light.setDir(way.normalize());
    light.setIntensity(day ? time < 11.6f ? 1.7f : 2.6f : 3.6f);
  }

  void blast() {
    blasted = true;
    flash = 1;
    shake = 1;
    const Vec3 middle(0, FLOOR + 4, -21);
    Dice dice(77);
    for (Block &block : blocks) {
      const Vec3 way = physics->getPosition(block.body) - middle;
      const float away = lengthOf(way);
      const float speed = 95 / (away + 3.5f) * dice.between(0.7f, 1.3f);
      if (std::abs(way.x) > 7.6f || way.y < -3)
        continue; // hai bên và chân tường còn trụ lại, thành cái lỗ thủng
      physics->setVelocity(block.body, way.normalize() * speed + Vec3(0, 2.5f, -3));
    }
    for (int i = 0; i < 10; i++) {
      dust.position = Vec3(dice.between(-7, 7), FLOOR + dice.between(0.5f, 8), -24.5f);
      dust.burst(16);
    }
    for (const Vec3 &way : {Vec3(0, 1, 0), Vec3(0.7f, 0.4f, 0.6f), Vec3(-0.7f, 0.4f, 0.6f), Vec3(0, 0.3f, -1)}) {
      sparks.position = HEART;
      sparks.direction = way;
      sparks.burst(80);
    }
  }

  // trong phim: hiệp sĩ đi dọc điện, tới trước bệ thì dừng
  void actKnight(float step) {
    const float walked = std::clamp((time - 10.5f) / 13.5f, 0.0f, 1.0f);
    const float z = 17 - 22 * walked;
    knight->position = Vec3(0, FLOOR, z);
    float facing = PI; // file quay mặt về +z
    if (walked > 0 && walked < 1)
      knight->play("Walking_A", 0.3f, true, 1.15f);
    else if (!swung)
      knight->play(time > 36.5f ? "Spellcasting" : "Idle", 0.4f);
    if (time > 40.6f && !swung) {
      swung = true;
      knight->play("2H_Melee_Attack_Chop", 0.2f, false, 0.45f);
      engine->audio.play(whoosh, {0.6f, 0.7f});
    }
    if (time > 46 && swung)
      knight->play("Cheer", 0.5f);
    knight->orientation = Quat::around(Vec3(0, 1, 0), facing);
    knight->update(step);
    if (knight->passedMark("chân") && walked < 1)
      engine->audio.playAt(stone, knight->position, {0.35f, 0.8f});
  }

  void act(float real) {
    const float step = engine->step;
    if (!playing)
      actKnight(step);
    // tượng thức dậy, giơ kiếm rồi bổ xuống đúng lúc nổ
    if (time > 39.6f && !struck) {
      struck = true;
      for (auto &giant : giants)
        giant->play("2H_Melee_Attack_Chop", 0.6f, false, 0.3f);
      engine->audio.play(whoosh, {0.8f, 0.4f});
    }
    if (struck)
      for (auto &giant : giants)
        giant->update(step);

    // sức mạnh của khối pha lê: dâng dần tới lúc nổ rồi giữ ở mức cao
    const float charge = smoothStep((time - 36) / (BLAST - 36));
    power = blasted ? (std::max)(0.55f, power - step * 0.25f) : charge;
    for (int i = 0; i < 3; i++) {
      const float turn = world * (0.5f + i * 0.17f) * (1 + (blasted ? 1.2f : charge * 2.5f) * 0.4f);
      rings[i].orientation = Quat::around(Vec3(i == 0, i == 1, 0.3f), turn + i) * Quat::around(Vec3(0.4f, 1, i * 0.5f), turn * 0.7f + i * 2);
    }
    const float lift = blasted ? smoothStep((time - BLAST) / 6) * 1.2f : std::sin(world * 0.9f) * 0.12f;
    crystal.position = core.position = HEART + Vec3(0, lift, 0);
    crystal.orientation = Quat::around(Vec3(0, 1, 0), world * 0.5f);
    core.glow = 1.5f + power * 3;
    const float bump = 1 + power * 0.5f + 0.06f * std::sin(world * 7);
    core.scale = Vec3(bump, bump, bump);
    heartLight.setPosition(core.position + Vec3(0, 0, 1.3f));
    heartLight.setIntensity(0.55f + power * 0.8f + flash * 4);
    heartLight.setRadius(20 + power * 8 + flash * 30);
    gather.settings.rate = blasted ? 0 : charge * 150;
    if (blasted) { // cột sáng dựng lên trời
      const float grow = smoothStep((time - BLAST) / 0.7f), wide = (0.16f + 0.05f * std::sin(world * 9)) * (1 + flash * 4);
      beam.scale = Vec3(wide, 90 * grow, wide);
      beam.position = core.position + Vec3(0, 45 * grow + 1.6f, 0);
    }

    for (size_t i = 0; i < shards.size(); i++) {
      Shard &shard = shards[i];
      shard.angle += shard.speed * step * (shard.sea ? 1 : 1 + power * 3);
      Vec3 place = HEART + Vec3(std::sin(shard.angle) * shard.radius, 0.7f * std::sin(world * 0.8f + i), std::cos(shard.angle) * shard.radius);
      if (shard.sea) {
        const float risen = smoothStep((time - BLAST - 3 - (i % 5) * 0.8f) / 5);
        place = Vec3(std::sin(shard.angle) * shard.radius, -4 + (shard.height + 4) * risen + 0.3f * std::sin(world * 0.6f + i),
                     std::cos(shard.angle) * shard.radius * 1.15f);
        shard.light.setIntensity(risen * 1.5f);
      }
      if (!shard.sea) // sáng cả gian phòng rồi thì mấy ngọn nhỏ này không ai thấy nữa
        shard.light.setIntensity(blasted ? 0 : 0.45f);
      shard.model.position = place;
      shard.model.orientation = Quat::around(Vec3(0.2f, 1, 0), world * 0.8f + i);
      shard.light.setPosition(place);
    }

    for (Brazier &brazier : braziers) {
      const bool on = time > brazier.start;
      if (on && brazier.lit == 0)
        engine->audio.playAt(whoosh, brazier.fire.position, {0.5f, 1.4f});
      brazier.lit = (std::min)(1.0f, brazier.lit + (on ? step * 1.6f : 0));
      brazier.fire.emitting = brazier.smoke.emitting = on;
      const float flicker = 0.85f + 0.1f * std::sin(world * 13 + brazier.start * 9) + 0.08f * std::sin(world * 29 + brazier.start * 5);
      brazier.light.setIntensity(brazier.lit * 1.25f * flicker);
      brazier.fire.update(step);
      brazier.smoke.update(step);
    }

    for (PointLight &light : footlights)
      light.setIntensity(braziers.back().lit * 1.5f);

    for (Block &block : blocks)
      if (blasted && !block.wet && block.model.position.y < 0.2f && (std::abs(block.model.position.x) > 12 || block.model.position.z < -27)) {
        block.wet = true;
        spray.position = Vec3(block.model.position.x, 0.1f, block.model.position.z);
        spray.burst(12);
        engine->audio.playAt(splash, spray.position, {0.5f, 0.8f + (&block - &blocks[0]) % 5 * 0.1f, false, 8, 70});
      }
    int heard = 0;
    for (const PhysicsWorld::Contact &contact : physics->getContacts())
      if (blasted && contact.speed > 2.5f && heard++ < 3)
        engine->audio.playAt(stone, contact.point, {std::clamp(contact.speed / 14, 0.1f, 0.8f), 0.55f + 0.1f * heard, false, 8, 60});
    for (Particles *cloud : {&motes, &sparks, &dust, &spray, &gather})
      cloud->update(step);
    // nước trôi: dời đúng một nhịp sóng rồi quay về là không ai thấy
    water.position = Vec3(std::fmod(world * 0.45f, 22.0f) - 11, 0.02f * std::sin(world), std::fmod(world * 0.3f, 22.0f) - 11);
    flash = (std::max)(0.0f, flash - real * 1.1f);
    shake = (std::max)(0.0f, shake - real * 0.45f);
  }

  const Shot &shot() const { // cảnh đang quay
    const auto &shots = film();
    size_t i = 0;
    while (i + 1 < shots.size() && shots[i].keys.back().time <= time)
      i++;
    return shots[i];
  }

  void follow() { // đưa camera tới chỗ của nó trong phim
    engine->render.setMist(shot().mist);
    const View key = shot().at(time);
    // tay cầm máy hơi rung cho thật, lúc nổ thì rung mạnh
    const float sway = 0.02f + shake * shake * 0.35f, fast = 1 + shake * 9;
    const Vec3 jitter(std::sin(time * 1.3f * fast) * sway, std::sin(time * 1.7f * fast + 2) * sway, std::sin(time * 1.1f * fast + 4) * sway * 0.5f);
    camera.pos = key.place + jitter;
    const Vec3 way = (key.look + jitter * 0.5f - camera.pos).normalize();
    camera.yaw = std::atan2(-way.x, -way.z);
    camera.pitch = std::asin(std::clamp(way.y, -1.0f, 1.0f));
    camera.fovY = key.lens;
    camera.roll = std::sin(time * 0.35f) * 0.012f + shake * shake * 0.05f * std::sin(time * 23);
  }

  void fly(float real) {
    const Input &input = engine->input;
    const auto axis = [&](Key positive, Key negative) { return static_cast<float>(input.isDown(positive) - input.isDown(negative)); };
    camera.yaw -= input.getMouseX() * 0.003f;
    camera.pitch = std::clamp(camera.pitch - input.getMouseY() * 0.003f, -1.5f, 1.5f);
    camera.roll = 0;
    const Vec3 way = camera.getForward() * axis(Key::W, Key::S) + camera.getRight() * axis(Key::D, Key::A) +
                     Vec3(0, 1, 0) * axis(Key::Space, Key::Shift);
    camera.pos = camera.pos + way * ((input.isDown(Key::Ctrl) ? 26.0f : 8.0f) * real);
  }

  // ---------------------------- cầm hiệp sĩ ----------------------------

  bool wantsKnight() const {
    const Input &input = engine->input;
    for (const Key key : {Key::W, Key::A, Key::S, Key::D, Key::Space})
      if (input.wasPressed(key))
        return true;
    return false;
  }

  void playTrack(const std::shared_ptr<const Sound> &track, float volume) {
    engine->audio.stop(music, 1.5f);
    music = track ? engine->audio.play(track, {.volume = volume, .loop = true, .priority = 1, .group = "nhạc"}) : NO_VOICE;
  }

  void takeKnight() {
    playing = true;
    free = false;
    awake = time > WAITING + 0.2f;
    skyTime = time;
    player = std::make_unique<Character>(*physics, knight->position + Vec3(0, 0.05f, 0));
    walk = Vec3();
    facing = airTime = sink = 0;
    rig = CameraRig();
    rig.pitch = -0.14f;
    camera.roll = 0;
    playTrack(tracks[blasted ? 1 : 0], 0.5f);
  }

  void leaveKnight() { // phim chạy tiếp từ giây đang đứng
    playing = false;
    player.reset();
    swung = swung || blasted;
  }

  void goHome() {
    player->teleport(Vec3(0, FLOOR + 0.1f, 22));
    walk = Vec3();
    facing = rig.yaw = 0;
    rig.pitch = -0.14f;
    rig.cut();
  }

  bool nearHeart() const {
    const Vec3 d = player->getPosition() - HEART;
    return d.x * d.x + d.z * d.z < 36 && d.y < 1;
  }

  void swing() {
    const Input &input = engine->input;
    if ((input.wasPressed(Key::MouseLeft) || input.wasPressed(Key::F)) && !knight->isPlayingOver()) {
      const Vec3 aim = camera.getForward();
      facing = std::atan2(-aim.x, -aim.z);
      knight->playOver("1H_Melee_Attack_Slice_Diagonal", "spine", 1.4f);
      swordLanded = false;
      engine->audio.play(whoosh, {0.45f, 1.5f});
    }
    if (swordLanded || !knight->passedMark("kiếm trúng"))
      return;
    swordLanded = true;
    const Vec3 forward(-std::sin(facing), 0, -std::cos(facing)), chest = player->getPosition() + Vec3(0, 0.9f, 0);
    bool hit = false;
    for (const Block &block : blocks) {
      const Vec3 way = physics->getPosition(block.body) - chest;
      const float distance = lengthOf(way);
      if (!blasted || distance > 2.3f || Vec3::multi(way, forward) < distance * 0.3f)
        continue;
      physics->setVelocity(block.body, forward * 8 + Vec3(0, 3, 0));
      hit = true;
    }
    if (nearHeart() && !awake) { // đánh thức cả ngôi đền
      awake = hit = true;
      time = 39.55f;
      flash = 0.35f;
      rig.shake(0.5f);
      playTrack(nullptr, 0);
      engine->audio.play(tracks[2], {.volume = 0.9f, .priority = 2});
    }
    if (hit) {
      sparks.position = knight->getBonePosition("handslot.r") + forward * 0.7f;
      sparks.direction = forward * -1 + Vec3(0, 0.8f, 0);
      sparks.burst(40);
      engine->audio.play(clank, {0.6f});
    }
  }

  void control(float real) {
    const Input &input = engine->input;
    const float step = engine->step;
    const auto axis = [&](Key positive, Key negative) { return static_cast<float>(input.isDown(positive) - input.isDown(negative)); };
    rig.turn(-axis(Key::Right, Key::Left) * 0.035f - input.getMouseX() * 0.003f, axis(Key::Up, Key::Down) * 0.025f - input.getMouseY() * 0.003f);
    const Vec3 forward(-std::sin(rig.yaw), 0, -std::cos(rig.yaw)), right(std::cos(rig.yaw), 0, -std::sin(rig.yaw));
    const Vec3 wanted = (forward * axis(Key::W, Key::S) + right * axis(Key::D, Key::A)).normalize() * (input.isDown(Key::Ctrl) ? 7.5f : 4.5f);
    walk = walk + (wanted - walk) * (player->isOnGround() ? 0.25f : 0.05f);
    player->move(walk, input.isDown(Key::Space) ? 5.2f : 0, step);

    const Vec3 speed = player->getVelocity() - player->getGroundVelocity();
    const float pace = std::sqrt(speed.x * speed.x + speed.z * speed.z);
    if (lengthOf(walk) > 1)
      facing += std::remainder(std::atan2(-walk.x, -walk.z) - facing, 2 * PI) * (std::min)(1.0f, step * 12);
    airTime = player->isOnGround() ? 0 : airTime + step;
    if (airTime > 0.15f)
      knight->play("Jump_Idle", 0.12f);
    else
      knight->playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, pace, 0.15f);
    knight->position = player->getPosition();
    knight->orientation = Quat::around(Vec3(0, 1, 0), facing + PI);
    knight->setVisible(rig.getShownDistance() > 0.9f);
    knight->update(step);
    if (knight->passedMark("chân") && player->isOnGround() && pace > 0.5f)
      engine->audio.playAt(stone, knight->position, {0.3f, 0.8f});
    swing();

    // rơi xuống biển thì tóe nước, rồi về lại thềm đền
    if (sink == 0 && player->getPosition().y < -0.7f) {
      sink = 0.001f;
      spray.position = Vec3(player->getPosition().x, 0.1f, player->getPosition().z);
      spray.burst(60);
      engine->audio.play(splash, {0.8f});
    }
    if (sink > 0) {
      sink += real * 1.6f;
      if (sink >= 1) {
        sink = 0;
        goHome();
      }
    }

    viewDistance = std::clamp(viewDistance - input.getWheel() * 0.6f, 1.8f, 14.0f);
    rig.distance = viewDistance;
    rig.shoulder = Vec3(0.4f, 0.25f, 0);
    const BodyId self = player->getBody();
    rig.update(camera, player->getPosition() + Vec3(0, 1.55f, 0), real, [&](const Vec3 &from, const Vec3 &direction, float distance) {
      const auto wall = physics->castSphere(from, direction, 0.2f, distance, self, true);
      return wall ? wall->distance : distance;
    });
    // nhìn từ sau lưng thì ít tia nắng hơn phim, đỡ nặng máy
    engine->render.setMist(skyTime < 24 ? 0.08f : 0);
  }

public:
  void start(Engine &engine) override {
    this->engine = &engine;
    scene = &engine.render.getScene();
    engine.shortcuts = {{"W A S D", "cầm hiệp sĩ, đi lại"}, {"Dấu cách", "nhảy"}, {"Ctrl", "chạy nhanh"},
                        {"Chuột trái, F", "chém, thử chém vào khối pha lê"}, {"Enter", "trả hiệp sĩ lại, xem phim tiếp"}, {"C", "cầm camera tự bay, bấm lần nữa thì phim chạy tiếp"}, {"R", "chiếu lại từ đầu"},
                        {"H", "ẩn hiện chú thích"}, {"P", "dừng phim"}};
    composing = std::async(std::launch::async, compose);
    extras = std::async(std::launch::async, [] { return std::array{composeLoop(false), composeLoop(true), composeStrike(BLAST - 39.55f)}; });
    small = engine.assets.font("tahoma.ttf", 10);
    big = engine.assets.font("tahomabd.ttf", 26);
    stone = soundOf(Synth::HIT, 0.4f, 45, 0.3f);
    splash = soundOf(Synth::WIND, 0.7f, 80);
    clank = soundOf(Synth::BELL, 1.2f, 84);
    whoosh = soundOf(Synth::WIND, 0.9f, 62, 0.2f);

    if (!engine.option("--thuong")) // phim này để khoe, nên bật sẵn path tracing. Máy không có card thì tự về cách thường.
      engine.settings.rayTraced = true;
    engine.render.setShadows(1024, 34);
    engine.render.setBounce(1);
    engine.render.setFog(110, 330);
    camera.aspect = engine.getAspect();
    camera.zFar = 460;
    scene->set_camera(&camera);

    physics = std::make_unique<PhysicsWorld>();
    buildSea();
    buildTemple();
    buildHeart();
    buildBraziers();
    buildPeople();
    buildWall();
    buildAir();
    // tua tới giây nào đó để xem riêng một đoạn: --tu=40
    const float from = std::strtof(engine.option("--tu").value_or("0").c_str(), nullptr);
    while (time < from)
      advance(1 / 60.0f);
    setSky();
    follow();
  }

  // phim và thế giới cùng đi thêm một bước
  void advance(float real) {
    // đang cầm hiệp sĩ thì cảnh chờ người chơi ra tay, rồi nổ xong thì đứng lại ở đêm trăng
    const float limit = !playing ? ENDING + 1 : awake ? SETTLED : WAITING;
    time = (std::max)(time, (std::min)(limit, time + real));
    // quay chậm lúc tường đổ, đang chơi thì chậm vừa phải cho khỏi ì
    engine->speed = playing ? (time > BLAST + 0.12f && time < BLAST + 3.2f ? 0.45f : 1)
                    : time > BLAST + 0.12f && time < BLAST + 9
                        ? 0.24f + 0.76f * smoothStep((time - BLAST - 4.6f) / 2.5f)
                        : 1;
    engine->step = real * engine->speed;
    world += engine->step;
    if (time >= BLAST && !blasted) {
      blast();
      if (playing) {
        playTrack(tracks[1], 0.5f);
        rig.shake(0.45f);
      }
    }
    physics->step(engine->step);
    act(real);
  }

  void update(Engine &engine) override {
    const float real = 1 / 60.0f;
    if (!started) { // đợi nhạc soạn xong rồi mới chiếu, để hình và tiếng khớp nhau
      if (composing.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
      started = true;
      tracks = extras.get();
      if (time < 0.1f)
        music = engine.audio.play(composing.get(), {.volume = 0.6f, .priority = 1, .group = "nhạc"});
      engine.audio.play(soundOfSea(), {.volume = 0.22f, .loop = true, .priority = 1});
    }
    const Input &input = engine.input;
    if (input.wasPressed(Key::R) || time >= ENDING) {
      engine.change(std::make_unique<Showcase>());
      return;
    }
    if (input.wasPressed(Key::H))
      captions = !captions;
    if (input.wasPressed(Key::P)) {
      stopped = !stopped;
      engine.audio.setPaused(stopped);
    }
    if (input.wasPressed(Key::C)) {
      if (playing)
        leaveKnight();
      free = !free;
    }
    if (playing && input.wasPressed(Key::Enter))
      leaveKnight();
    else if (!playing && !free && !stopped && wantsKnight())
      takeKnight();
    // tự cầm camera thì phim đứng ở giây đó, nhưng thế giới vẫn sống
    if (free) {
      fly(real);
      if (!stopped) {
        world += engine.step;
        physics->step(engine.step);
        act(0);
      }
      return;
    }
    if (stopped)
      return;
    advance(real);
    setSky();
    if (playing)
      control(real);
    else
      follow();
    engine.stats.set("giây trong phim", time);
    engine.stats.set("vật đang chuyển động", physics->getAwakeCount());
  }

  void draw(Engine &engine, Canvas &canvas) override {
    const int width = canvas.getWidth(), height = canvas.getHeight();
    if (free)
      return;
    if (flash > 0)
      canvas.fillRect({0, 0, width, height}, {215, 244, 255}, flash * flash * 0.85f);
    // đầu cảnh sáng dần, cuối phim tối dần
    const float dark = (std::max)(1 - smoothStep((time - 0.2f) / 1.8f), smoothStep((time - ENDING + 2) / 1.7f));
    if (dark > 0)
      canvas.fillRect({0, 0, width, height}, {0, 0, 0}, dark);
    if (playing) {
      if (sink > 0)
        canvas.fillRect({0, 0, width, height}, {10, 26, 40}, smoothStep(sink));
      if (!awake && nearHeart())
        canvas.drawText(*small, "chuột trái: chém vào pha lê", width / 2, height - 24, {{190, 235, 255}, 1, true, Align::CENTER});
      return;
    }
    const int bar = height / 12;
    canvas.fillRect({0, 0, width, bar}, {0, 0, 0});
    canvas.fillRect({0, height - bar, width, bar}, {0, 0, 0});
    const float title = smoothStep((time - 60) / 1.5f) * (1 - smoothStep((time - ENDING + 2.2f) / 1));
    if (title > 0)
      canvas.drawText(*big, "EngineGame3D", width / 2, height / 12 + 8, {{255, 240, 205}, title, true, Align::CENTER});
    if (captions) {
      const Shot &now = shot();
      const float since = time - now.keys.front().time, left = now.keys.back().time - time;
      const float seen = smoothStep((since - 0.6f) / 0.8f) * smoothStep(left / 0.6f) * smoothStep(std::abs(time - 7) / 0.5f);
      // đầu phim thì mách cho người xem biết là chơi được
      canvas.drawText(*small, time < 7 ? "bấm W A S D để cầm hiệp sĩ" : now.caption, width / 2, height - bar + (bar - small->getLineHeight()) / 2,
                      {{214, 206, 190}, seen, false, Align::CENTER});
    }
    if (const auto folder = engine.option("--anh")) { // chụp mỗi nửa giây một tấm, để xem lại cả phim
      const int now = static_cast<int>(time * 2);
      if (now != lastPicture) {
        lastPicture = now;
        char name[32];
        snprintf(name, sizeof(name), "%03d.png", now);
        savePicture(std::filesystem::path(*folder) / name, engine.render.getFrameBuffer(), 1);
      }
    }
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Phô diễn";
  config.saveName = "showcase";
  return runGame(argc, argv, config, std::make_unique<Showcase>());
}

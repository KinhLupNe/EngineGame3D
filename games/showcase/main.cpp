/**
 * Sân chơi phô diễn engine: ngôi đền trên biển, chiều xuống dần thành đêm trăng. Vào là cầm hiệp sĩ luôn.
 * W A S D đi, Space nhảy và bơi, Ctrl chạy, chuột trái hay F chém, chuột phải hay E ném cầu.
 * Thùng, cầu kính, cầu kim loại, chuông, đèn treo, quả tạ, hàng đá đổ... cái gì cũng xô, chém, ném trúng được.
 * Thùng đỏ thì nổ. Chém vào khối pha lê thì tượng thức dậy và phá tung bức tường cuối đền.
 * C bay camera tự do, R làm lại từ đầu. Bật sẵn path tracing, F6 để so với cách vẽ thường.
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
#include <unordered_map>

static const float PI = 3.14159265f;
static const float FLOOR = 2.5f;                  // nền đền cao hơn mặt biển chừng này
static const Vec3 HEART(0, FLOOR + 4.6f, -16);    // tâm khối pha lê
static const float BLAST = 43.5f; // đồng hồ của ngôi đền chỉ tới đây thì tường nổ

// Nhạc nền, lặp mãi. grand: sau khi tường đã nổ.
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
  bool started = false, free = false;
  int lastPicture = -1;
  float time = 12;     // đồng hồ của ngôi đền: chiều, tối, thức dậy, nổ
  float world = 0;     // giây trong thế giới, quay chậm thì trôi chậm
  float flash = 0, shake = 0, power = 0;
  bool blasted = false, struck = false;
  std::shared_ptr<const Font> small;
  std::shared_ptr<const Sound> stone, splash, clank, whoosh, wood, glass, bell, boom;

  enum class Kind { STONE, WOOD, METAL, GLASS, LAMP, BARREL, BELL };

  // một món rời: xô, chém, ném trúng thì văng
  struct Toy {
    Model model;
    BodyId body = NO_BODY;
    Kind kind = Kind::WOOD;
    bool wall = false;            // viên đá của bức tường cuối đền, chưa nổ thì chưa đụng được
    bool wet = false, gone = false;
    PointLight *light = nullptr;  // đèn treo, cầu sáng thì mang theo ánh sáng
  };

  struct Rope { // dây treo từ một điểm cố định xuống một món
    Vec3 top;
    Toy *toy;
    Vec3 hook; // chỗ buộc dây trên món đó
    Model model;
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
  std::deque<Toy> toys;
  std::deque<Rope> ropes;
  std::deque<PointLight> toyLights;
  std::unordered_map<BodyId, Toy *> toyOf;
  std::vector<Toy *> thrown; // cầu đã ném, nhiều quá thì cất quả cũ nhất
  int throws = 0;
  std::shared_ptr<Mesh> ballMesh, boxMesh, drumMesh, barrelMesh;
  std::deque<Brazier> braziers;
  std::deque<Shard> shards;
  std::array<Model, 3> rings;
  Model water, crystal, core, beam;
  PointLight heartLight{HEART, 24, Vec3(0.45f, 0.85f, 1), 1.2f};
  Particles motes, sparks{Particles::sparks()}, dust{Particles::dust()}, spray, gather;
  std::unique_ptr<AnimatedModel> knight;

  // player phải mất trước thế giới vật lý nên khai sau nó
  static constexpr float WAITING = 36, SETTLED = 59; // đồng hồ của cảnh đứng chờ ở đây trước khi chém, và sau khi mọi thứ xong
  bool awake = false, swordLanded = true;
  std::unique_ptr<Character> player;
  CameraRig rig;
  Vec3 walk;
  bool swam = false;
  float facing = 0, airTime = 0, viewDistance = 4.6f, skyTime = 12, hint = 9;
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
      const Vec3 place(std::sin(angle) * dice.between(15.5f, 19), dice.between(-0.6f, 0.6f), std::cos(angle) * dice.between(29, 35));
      const Vec3 size(wide, dice.between(1.6f, 4), wide * dice.between(0.7f, 1.2f));
      if (place.z > 0 && std::abs(place.x) < 11.5f)
        continue; // chừa bậc thềm cho người bơi leo lên
      rocks.rock(place, size, 40 + i);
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

  // ---------------------------- đồ để nghịch ----------------------------

  Toy &addToy(Kind kind, std::shared_ptr<Mesh> mesh, const Shape &shape, const Vec3 &scale, const Color &color, const Vec3 &place, float mass,
              const Quat &turn = {}) {
    Toy &toy = toys.emplace_back();
    toy.kind = kind;
    toy.model.mesh = std::move(mesh);
    toy.model.scale = scale;
    toy.model.color = color;
    static const char *NAMES[] = {"đá", "thùng gỗ", "cầu kim loại", "cầu thủy tinh", "đèn", "thùng nổ", "chuông"};
    toy.model.name = NAMES[static_cast<int>(kind)];
    BodySettings settings;
    settings.mass = mass;
    settings.friction = kind == Kind::STONE ? 0.9f : 0.55f;
    settings.bounce = kind == Kind::GLASS ? 0.45f : kind == Kind::METAL ? 0.25f : 0.05f;
    settings.floats = kind == Kind::STONE ? 0.0f : 1.0f; // tường nhẹ cho dễ bay, nhưng rơi xuống biển thì phải chìm
    toy.body = physics->add(shape, place, turn, settings);
    physics->attach(toy.body, toy.model);
    toyOf[toy.body] = &toy;
    scene->addModel(&toy.model);
    return toy;
  }

  Toy &addBall(Kind kind, float radius, const Vec3 &place, const Color &color = {226, 232, 240}) {
    const float volume = 4.19f * radius * radius * radius;
    Toy &toy = addToy(kind, ballMesh, Shape::sphere(radius), Vec3(radius, radius, radius), color, place, volume * (kind == Kind::METAL ? 1400 : 500));
    if (kind == Kind::METAL)
      toy.model.gloss = 1;
    else if (kind == Kind::GLASS)
      toy.model.refraction = 1.5f;
    return toy;
  }

  PointLight &giveLight(Toy &toy, const Color &color, float radius, float power, bool shadows = false) {
    PointLight &light = toyLights.emplace_back(toy.model.position, radius, Vec3(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f), power);
    light.setShadows(shadows);
    scene->addLight(&light);
    toy.light = &light;
    toy.model.castsShadow = false;
    return light;
  }

  void hang(Toy &toy, const Vec3 &top, const Vec3 &hook) {
    physics->addBallJoint(NO_BODY, toy.body, top);
    Rope &rope = ropes.emplace_back();
    rope.top = top;
    rope.toy = &toy;
    rope.hook = hook;
    rope.model.mesh = drumMesh;
    rope.model.color = {70, 60, 52};
    rope.model.castsShadow = false;
    rope.model.name = "dây treo";
    scene->addModel(&rope.model);
  }

  void buildToys() {
    ballMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 20));
    boxMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    boxMesh->textures = onePicture(paintPlanks({196, 146, 92}, 4));
    drumMesh = std::make_shared<Mesh>(Mesh::createCylinder(0.5f, 1, 16));
    const Color GOLD{255, 200, 100}, CHROME{226, 232, 240}, COPPER{240, 150, 110}, CLEAR{236, 248, 255};
    const auto crate = [&](const Vec3 &place, float size) { return &addToy(Kind::WOOD, boxMesh, Shape::box(Vec3(size, size, size)), Vec3(size, size, size), {255, 255, 255}, place, 380 * size * size * size); };

    // kim tự tháp thùng gỗ, bên trái lối vào
    for (int row = 0; row < 4; row++)
      for (int i = 0; i < 4 - row; i++)
        crate(Vec3(-3.4f + (i - (3 - row) / 2.0f) * 0.78f, FLOOR + 0.38f + row * 0.76f, 17.2f), 0.75f);

    // đống cầu kim loại, thủy tinh, bên phải lối vào
    const struct {
      Kind kind;
      Color color;
    } LOOKS[] = {{Kind::METAL, CHROME}, {Kind::GLASS, CLEAR}, {Kind::METAL, GOLD}, {Kind::GLASS, {255, 206, 224}}, {Kind::METAL, COPPER}, {Kind::GLASS, {198, 255, 214}}};
    Dice dice(41);
    for (int i = 0; i < 14; i++) {
      const auto &look = LOOKS[i % 6];
      const float radius = dice.between(0.26f, 0.5f);
      addBall(look.kind, radius, Vec3(3.2f + dice.between(-1.3f, 1.3f), FLOOR + radius + (i / 5) * 1.0f, 17.4f + dice.between(-1.6f, 1.6f)), look.color);
    }

    // hàng đá đổ domino, uốn theo lòng điện, cuối hàng là quả cầu vàng
    for (int i = 0; i < 24; i++) {
      const float t = i / 23.0f, z = 11.6f - t * 13.2f, x = 2.3f * std::sin(t * PI * 1.5f + 0.4f);
      const float slope = 2.3f * std::cos(t * PI * 1.5f + 0.4f) * PI * 1.5f / 13.2f;
      const Vec3 size(0.72f, 1.25f, 0.15f);
      Toy &slab = addToy(Kind::STONE, i % 2 ? marbleMesh : darkMesh, Shape::box(size), size, {255, 255, 255}, Vec3(x, FLOOR + 0.625f, z), 26, Quat::around(Vec3(0, 1, 0), -std::atan(slope)));
      slab.model.gloss = 0.5f;
    }
    addBall(Kind::METAL, 0.62f, Vec3(-1.75f, FLOOR + 0.62f, -2.9f), GOLD);

    // tháp trống đá ở hai lối bên
    for (const auto &[x, z] : {std::pair(8.0f, 9.0f), std::pair(-8.0f, 5.0f), std::pair(8.0f, -3.0f)})
      for (int i = 0; i < 5; i++)
        addToy(Kind::STONE, drumMesh, Shape::cylinder(0.55f, 0.8f), Vec3(1.1f, 0.8f, 1.1f), i % 2 ? Color{214, 200, 176} : Color{176, 160, 140}, Vec3(x, FLOOR + 0.4f + i * 0.81f, z), 60);

    // thùng nổ
    Builder shape;
    shape.color = {206, 40, 34};
    shape.tube(Vec3(0, -0.5f, 0), 0.34f, 0.34f, 1, 14);
    shape.color = {250, 214, 70};
    shape.tube(Vec3(0, -0.12f, 0), 0.352f, 0.352f, 0.26f, 14);
    barrelMesh = shape.build();
    for (const Vec3 &place : {Vec3(-3.4f, 0, 19), Vec3(-4.6f, 0, 16.2f), Vec3(8.0f, 0, 6.6f), Vec3(-8.2f, 0, 2.8f), Vec3(-7.6f, 0, -6), Vec3(4.4f, 0, 3.4f)})
      addToy(Kind::BARREL, barrelMesh, Shape::cylinder(0.35f, 1), Vec3(1, 1, 1), {255, 255, 255}, place + Vec3(0, FLOOR + 0.5f, 0), 40).model.gloss = 0.4f;

    // đèn lồng treo dưới xà, chạm vào là đung đưa, bóng cột đung đưa theo
    Builder cage;
    cage.color = {255, 176, 84};
    cage.tube(Vec3(0, -0.26f, 0), 0.2f, 0.24f, 0.5f, 8);
    const auto lantern = cage.build();
    int number = 0;
    for (const auto &[x, z] : {std::pair(-4.0f, 10.0f), std::pair(4.0f, 10.0f), std::pair(-4.0f, 2.0f), std::pair(4.0f, 2.0f), std::pair(-4.0f, -6.0f), std::pair(4.0f, -6.0f)}) {
      const Vec3 top(x, FLOOR + 6.6f, z);
      Model &arm = put(boxMesh, {120, 96, 74}, Vec3(x * 1.17f, FLOOR + 6.7f, z));
      arm.scale = Vec3(1.7f, 0.16f, 0.16f);
      Toy &lamp = addToy(Kind::LAMP, lantern, Shape::cylinder(0.26f, 0.56f), Vec3(1, 1, 1), {255, 255, 255}, top - Vec3(0, 3.5f, 0), 9);
      lamp.model.glow = 1;
      giveLight(lamp, {255, 150, 70}, 9, 0, number++ % 3 == 0);
      hang(lamp, top, Vec3(0, 0.26f, 0));
    }

    // chuông vàng và quả tạ bạc, treo từ đỉnh vòm
    Builder bellShape;
    bellShape.tube(Vec3(0, -0.8f, 0), 0.95f, 0.62f, 0.7f, 20);
    bellShape.tube(Vec3(0, -0.1f, 0), 0.62f, 0.42f, 0.7f, 20);
    bellShape.tube(Vec3(0, 0.6f, 0), 0.42f, 0.12f, 0.25f, 20);
    Toy &gong = addToy(Kind::BELL, bellShape.build(nullptr, false), Shape::cylinder(0.8f, 1.6f), Vec3(1, 1, 1), GOLD, Vec3(0, FLOOR + 5.2f, 8), 160);
    gong.model.gloss = 0.95f;
    hang(gong, Vec3(0, FLOOR + 14.2f, 8), Vec3(0, 0.85f, 0));
    Toy &wrecker = addBall(Kind::METAL, 0.85f, Vec3(0, FLOOR + 1.15f, -8), CHROME);
    hang(wrecker, Vec3(0, FLOOR + 14.2f, -8), Vec3(0, 0.85f, 0));

    // bè gỗ, thùng, phao cầu trôi ngoài biển trước thềm
    for (int i = 0; i < 9; i++)
      crate(Vec3(dice.between(-9, 9), 0.8f, dice.between(34, 44)), dice.between(0.6f, 1.1f));
    for (int i = 0; i < 3; i++) {
      const Vec3 size(3.2f, 0.4f, 2.4f);
      addToy(Kind::WOOD, boxMesh, Shape::box(size), size, {230, 210, 190}, Vec3(-7.0f + i * 7, 0.4f, 38.5f + i % 2 * 4), 900);
    }
    static const Color GLOWS[] = {{255, 60, 130}, {60, 255, 150}, {70, 150, 255}, {255, 180, 60}};
    for (int i = 0; i < 4; i++) {
      Toy &buoy = addBall(Kind::GLASS, 0.5f, Vec3(-10.5f + i * 7, 0.8f, 36 + (i % 2) * 6.0f), GLOWS[i]);
      buoy.model.refraction = 0;
      buoy.model.glow = 1;
      giveLight(buoy, GLOWS[i], 9, 1);
    }
  }
  std::shared_ptr<Mesh> marbleMesh, darkMesh;

  // bức tường cuối đền: từng viên là một vật thật, lúc nổ thì bay
  void buildWall() {
    const Vec3 size(1.6f, 0.8f, 0.9f);
    auto mesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    mesh->textures = onePicture(paintGround({222, 206, 180}, 9));
    Dice dice(31);
    for (int row = 0; row < 13; row++) {
      const float shift = row % 2 ? 0.8f : 0;
      for (int i = 0; i < 12; i++) {
        const float x = -9.2f + i * 1.61f + shift;
        if (std::abs(x) > 9.4f)
          continue;
        if (row > 9 && dice.next() < (row - 9) * 0.22f)
          continue; // mép trên sứt mẻ
        Toy &block = addToy(Kind::STONE, mesh, Shape::box(size), size * 0.985f, shade({255, 255, 255}, dice.between(0.82f, 1)), Vec3(x, FLOOR + 0.4f + row * 0.8f, -25.4f), 60);
        block.wall = true;
      }
    }
  }

  // ném một quả cầu về phía đang nhìn, mỗi lần một chất
  void throwBall() {
    const Vec3 aim = camera.getForward();
    const auto hit = physics->castRay(camera.pos + aim * rig.getShownDistance(), aim, 80, player->getBody());
    const Vec3 chest = player->getPosition() + Vec3(0, 1.35f, 0), goal = hit ? hit->point : camera.pos + aim * 80;
    const Vec3 way = (goal - chest).normalize();
    static const Color GLOWS[] = {{255, 60, 130}, {60, 255, 150}, {70, 150, 255}, {255, 180, 60}};
    const int kind = throws++ % 4;
    const Color color = kind == 0 ? Color{226, 232, 240} : kind == 1 ? Color{236, 248, 255} : kind == 2 ? Color{255, 200, 100} : GLOWS[throws / 4 % 4];
    Toy &ball = addBall(kind == 1 || kind == 3 ? Kind::GLASS : Kind::METAL, 0.27f, chest + way * 0.8f, color);
    if (kind == 3) { // cầu sáng: vừa bay vừa soi đường
      ball.model.refraction = 0;
      ball.model.glow = 1;
      giveLight(ball, color, 8, 1.1f);
    }
    physics->setVelocity(ball.body, way * 17 + Vec3(0, 2, 0));
    facing = std::atan2(-aim.x, -aim.z);
    knight->playOver("Throw", "spine", 1.8f);
    engine->audio.play(whoosh, {0.4f, 1.8f});
    thrown.push_back(&ball);
    if (thrown.size() > 24) {
      retire(*thrown.front());
      thrown.erase(thrown.begin());
    }
  }

  void retire(Toy &toy) {
    if (toy.gone)
      return;
    toy.gone = true;
    toyOf.erase(toy.body);
    physics->remove(toy.body);
    scene->removeModel(&toy.model);
    if (toy.light)
      toy.light->setIntensity(0);
  }

  // đẩy mọi thứ quanh điểm này ra
  void burstAt(const Vec3 &place, float reach, float power) {
    std::vector<Toy *> next;
    for (Toy &toy : toys) {
      if (toy.gone || (toy.wall && !blasted))
        continue;
      const Vec3 way = toy.model.position - place;
      const float away = lengthOf(way);
      if (away > reach)
        continue;
      if (toy.kind == Kind::BARREL && away > 0.1f)
        next.push_back(&toy); // nổ dây chuyền
      physics->setVelocity(toy.body, physics->getVelocity(toy.body) + way.normalize() * (power * (1 - away / reach)) + Vec3(0, power * 0.35f * (1 - away / reach), 0));
    }
    for (Toy *toy : next)
      engine->timers.after(0.12f + 0.05f * lengthOf(toy->model.position - place), [this, toy] { explode(*toy); });
  }

  void explode(Toy &barrel) {
    if (barrel.gone)
      return;
    const Vec3 place = barrel.model.position;
    retire(barrel);
    burstAt(place, 6.5f, 15);
    const Vec3 way = player->getPosition() + Vec3(0, 0.9f, 0) - place;
    if (const float away = lengthOf(way); away < 5) { // đứng gần thì văng
      walk = walk + way.normalize() * (14 * (1 - away / 5));
      player->launch(6 * (1 - away / 5) + 2);
      rig.shake(0.8f * (1 - away / 5));
    }
    fireball.position = smokeball.position = place;
    fireball.burst(70);
    smokeball.burst(34);
    sparks.position = place;
    sparks.direction = Vec3(0, 1, 0);
    sparks.burst(60);
    flashLight.setPosition(place + Vec3(0, 0.6f, 0));
    flashPower = 1;
    engine->audio.playAt(boom, place, {1, 1, false, 8, 90});
  }
  Particles fireball, smokeball{Particles::smoke()};
  PointLight flashLight{Vec3(), 17, Vec3(1, 0.6f, 0.25f), 0};
  float flashPower = 0;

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

    fireball.settings.life = {0.3f, 0.75f};
    fireball.settings.speed = {2, 8};
    fireball.settings.spread = 3.15f;
    fireball.settings.drag = 3;
    fireball.settings.sizeStart = 0.4f;
    fireball.settings.sizeEnd = 0.9f;
    fireball.settings.colorStart = {255, 210, 110};
    fireball.settings.colorEnd = {255, 70, 20};
    fireball.settings.alphaStart = 0.75f;
    fireball.settings.glow = 1.5f;
    fireball.settings.additive = true;
    smokeball.settings.rate = 0;
    smokeball.settings.area = 0.7f;
    smokeball.settings.sizeEnd *= 2;
    scene->addLight(&flashLight);

    dust.settings.sizeEnd *= 3;
    dust.settings.life = {1.2f, 3};
    dust.settings.limit = 500;
    sparks.settings.limit = 700;
    for (Particles *cloud : {&motes, &sparks, &dust, &spray, &gather, &fireball, &smokeball})
      scene->addParticles(cloud);
  }

  // ---------------------------- diễn ----------------------------

  void setSky() {
    // chém sớm thì đồng hồ của cảnh nhảy vọt tới đêm, trời đuổi theo dần cho êm
    skyTime = (std::min)(time, skyTime + 0.12f);
    const float time = skyTime;
    const float hour = time < 24    ? 16.9f + (time - 11.6f) * 0.03f
                       : time < 35.6f ? 17.3f + smoothStep((time - 24) / 9.5f) * 3.36f
                                      : 20.66f + (time - 35.6f) * 0.03f;
    setTimeOfDay(engine->render, hour);
    const bool day = hour < 18.5f;
    // Nắng chiều xiên từ trái, trăng thì mọc ngay sau bức tường sắp đổ
    const Vec3 way = day ? Vec3(-0.86f, 0.44f, -0.36f) : Vec3(0.10f, 0.30f, -0.95f);
    Sky sky = engine->render.getSky();
    sky.toSun = way.normalize() * (day ? 1.0f : -1.0f);
    engine->render.setSky(sky);
    DistantLight &light = engine->render.getShader().getDistantLight();
    light.setDir(way.normalize());
    light.setIntensity(day ? 2.6f : 3.6f);
  }

  void blast() {
    blasted = true;
    flash = 1;
    shake = 1;
    const Vec3 middle(0, FLOOR + 4, -21);
    Dice dice(77);
    burstAt(HEART - Vec3(0, 2, 0), 16, 8);
    for (Toy &block : toys) {
      if (!block.wall || block.gone)
        continue;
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

  // tiếng, bụi, tia lửa của mọi cú chạm; dây treo, đèn mang theo; đồ rơi xuống biển
  void actToys(float step) {
    int heard = 0;
    std::vector<Toy *> hot;
    for (const PhysicsWorld::Contact &contact : physics->getContacts()) {
      const auto a = toyOf.find(contact.a), b = toyOf.find(contact.b);
      Toy *const one = a != toyOf.end() ? a->second : nullptr, *const two = b != toyOf.end() ? b->second : nullptr;
      if (!one && !two)
        continue;
      for (Toy *toy : {one, two})
        if (toy && toy->kind == Kind::BARREL && contact.speed > 6.5f)
          hot.push_back(toy);
      if (contact.speed < 1.1f || heard >= 5)
        continue;
      heard++;
      const Kind kind = one && (!two || one->kind > two->kind) ? one->kind : two->kind; // chất nào kêu vang hơn thì nghe chất đó
      const float loud = std::clamp(contact.speed / 12, 0.06f, 0.9f), pitch = 0.9f + 0.05f * (heard + static_cast<int>(contact.speed) % 4);
      const PlaySettings far{loud, pitch, false, 6, 55};
      engine->audio.playAt(kind == Kind::BELL ? bell : kind == Kind::GLASS ? glass : kind == Kind::METAL || kind == Kind::LAMP || kind == Kind::BARREL ? clank : kind == Kind::WOOD ? wood : stone,
                           contact.point, kind == Kind::BELL ? PlaySettings{(std::min)(1.0f, loud * 2), 1, false, 14, 90} : far);
      if (contact.speed > 5) {
        dust.position = contact.point;
        dust.burst(4);
      }
      if (kind == Kind::METAL && contact.speed > 7) {
        sparks.position = contact.point;
        sparks.direction = contact.normal;
        sparks.burst(12);
      }
    }
    for (Toy *toy : hot)
      explode(*toy);

    for (Toy &toy : toys) {
      if (toy.gone)
        continue;
      if (toy.light)
        toy.light->setPosition(toy.model.position);
      const bool wet = toy.model.position.y < 0.15f && physics->getWaterDepth(toy.model.position) > 0 && (std::abs(toy.model.position.x) > 12 || toy.model.position.z < -27 || toy.model.position.z > 31);
      if (wet && !toy.wet && lengthOf(physics->getVelocity(toy.body)) > 2.5f) {
        spray.position = Vec3(toy.model.position.x, 0.1f, toy.model.position.z);
        spray.burst(12);
        engine->audio.playAt(splash, spray.position, {0.5f, 0.8f + (&toy - &toys[0]) % 5 * 0.1f, false, 8, 70});
      }
      toy.wet = wet;
    }
    for (Rope &rope : ropes) {
      rope.model.visible = !rope.toy->gone;
      const Vec3 low = rope.toy->model.position + rope.toy->model.orientation.rotate(rope.hook), way = rope.top - low;
      const float length = lengthOf(way);
      const Vec3 up = way.normalize(), side = (up * Vec3(0, 0, 1)).normalize();
      rope.model.position = (rope.top + low) * 0.5f;
      rope.model.orientation = Quat::fromAxes(side, up, side * up);
      rope.model.scale = Vec3(0.05f, length, 0.05f);
    }
    // đèn lồng sáng dần khi trời tối
    const float evening = smoothStep((skyTime - 20) / 8);
    for (const Rope &rope : ropes)
      if (rope.toy->light)
        rope.toy->light->setIntensity(0.25f + evening * 0.85f + 0.05f * std::sin(world * 9 + rope.top.z));
    flashPower = (std::max)(0.0f, flashPower - step * 3);
    flashLight.setIntensity(flashPower * flashPower * 5);
  }

  void act(float real) {
    const float step = engine->step;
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

    actToys(step);
    for (Particles *cloud : {&motes, &sparks, &dust, &spray, &gather, &fireball, &smokeball})
      cloud->update(step);
    // nước trôi: dời đúng một nhịp sóng rồi quay về là không ai thấy
    water.position = Vec3(std::fmod(world * 0.45f, 22.0f) - 11, 0.02f * std::sin(world), std::fmod(world * 0.3f, 22.0f) - 11);
    flash = (std::max)(0.0f, flash - real * 1.1f);
    shake = (std::max)(0.0f, shake - real * 0.45f);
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

  void playTrack(const std::shared_ptr<const Sound> &track, float volume) {
    engine->audio.stop(music, 1.5f);
    music = track ? engine->audio.play(track, {.volume = volume, .loop = true, .priority = 1, .group = "nhạc"}) : NO_VOICE;
  }

  // Nhạc soạn ở luồng riêng, thường xong từ mấy giây đầu. Cần tới mà chưa xong thì đứng chờ nốt.
  void startMusic() {
    if (started)
      return;
    started = true;
    tracks = extras.get();
    playTrack(tracks[0], 0.5f);
    engine->audio.play(soundOfSea(), {.volume = 0.22f, .loop = true, .priority = 1});
  }

  void goHome() {
    player->teleport(Vec3(0, FLOOR + 0.1f, 22.5f));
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
    std::vector<Toy *> struckBarrels;
    for (Toy &toy : toys) {
      if (toy.gone || (toy.wall && !blasted))
        continue;
      const Vec3 way = toy.model.position - chest;
      const float distance = lengthOf(way), reach = 1.9f + toy.model.scale.x * 0.3f;
      if (distance > reach || Vec3::multi(way, forward) < distance * 0.25f)
        continue;
      const float heavy = toy.kind == Kind::BELL || toy.model.scale.x > 0.8f ? 3.5f : 8;
      physics->setVelocity(toy.body, forward * heavy + Vec3(0, heavy * 0.35f, 0));
      if (toy.kind == Kind::BARREL)
        struckBarrels.push_back(&toy);
      if (toy.kind == Kind::BELL)
        engine->audio.playAt(bell, toy.model.position, {1, 1, false, 14, 90});
      hit = true;
    }
    for (Toy *toy : struckBarrels)
      engine->timers.after(0.45f, [this, toy] { explode(*toy); });
    if (nearHeart() && !awake) { // đánh thức cả ngôi đền
      awake = hit = true;
      startMusic();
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
    player->move(walk, input.isDown(Key::Space) ? 5.4f : 0, step);
    const bool swimming = player->isSwimming();
    if (swimming != swam) { // vừa rơi xuống nước hay vừa leo lên
      swam = swimming;
      spray.position = Vec3(player->getPosition().x, 0.1f, player->getPosition().z);
      spray.burst(swimming ? 50 : 14);
      engine->audio.play(splash, {swimming ? 0.8f : 0.35f});
    }
    if (std::abs(player->getPosition().x) + std::abs(player->getPosition().z) > 130)
      goHome(); // bơi xa quá thì về lại thềm đền

    const Vec3 speed = player->getVelocity() - player->getGroundVelocity();
    const float pace = std::sqrt(speed.x * speed.x + speed.z * speed.z);
    if (lengthOf(walk) > 1)
      facing += std::remainder(std::atan2(-walk.x, -walk.z) - facing, 2 * PI) * (std::min)(1.0f, step * 12);
    airTime = player->isOnGround() ? 0 : airTime + step;
    if (swimming)
      knight->play("Walking_B", 0.3f, true, 0.7f);
    else if (airTime > 0.15f)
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
    if ((input.wasPressed(Key::MouseRight) || input.wasPressed(Key::E)) && !knight->isPlayingOver())
      throwBall();

    viewDistance = std::clamp(viewDistance - input.getWheel() * 0.6f, 1.8f, 14.0f);
    rig.distance = viewDistance;
    rig.shoulder = Vec3(0.4f, 0.25f, 0);
    const BodyId self = player->getBody();
    rig.update(camera, player->getPosition() + Vec3(0, 1.55f, 0), real, [&](const Vec3 &from, const Vec3 &direction, float distance) {
      const auto wall = physics->castSphere(from, direction, 0.2f, distance, self, true);
      return wall ? wall->distance : distance;
    });
    // chiều thì có tia nắng, đêm thì trời trong, đỡ nặng máy
    engine->render.setMist(skyTime < 24 ? 0.08f : 0);
  }

public:
  void start(Engine &engine) override {
    this->engine = &engine;
    scene = &engine.render.getScene();
    engine.shortcuts = {{"W A S D", "đi lại"}, {"Dấu cách", "nhảy, ngoi lên khi bơi"}, {"Ctrl", "chạy nhanh"}, {"Chuột trái, F", "chém"},
                        {"Chuột phải, E", "ném cầu"}, {"C", "bay camera tự do"}, {"R", "làm lại từ đầu"}};
    extras = std::async(std::launch::async, [] { return std::array{composeLoop(false), composeLoop(true), composeStrike(BLAST - 39.55f)}; });
    small = engine.assets.font("tahoma.ttf", 10);
    stone = soundOf(Synth::HIT, 0.4f, 45, 0.3f);
    splash = soundOf(Synth::WIND, 0.7f, 80);
    clank = soundOf(Synth::BELL, 1.2f, 84);
    whoosh = soundOf(Synth::WIND, 0.9f, 62, 0.2f);
    wood = soundOf(Synth::HIT, 0.25f, 57);
    glass = soundOf(Synth::BELL, 1.1f, 96);
    bell = soundOf(Synth::BELL, 5, 50, 0.4f);
    boom = soundOf(Synth::BOOM, 2.2f, 30, 0.3f);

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
    marbleMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    marbleMesh->textures = onePicture(paintGround({228, 220, 206}, 14));
    darkMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    darkMesh->textures = onePicture(paintGround({70, 74, 92}, 15));
    buildToys();
    buildWall();
    buildAir();
    physics->addWater(Vec3(0, -3, 0), Vec3(320, 6, 320));
    player = std::make_unique<Character>(*physics, Vec3(0, FLOOR + 0.1f, 22.5f));
    goHome();
    skyTime = time;
    // --tu=36: vào thẳng lúc này của ngôi đền, để thử
    if (const auto from = engine.option("--tu"))
      skyTime = time = (std::max)(12.0f, std::strtof(from->c_str(), nullptr));
    setSky();
  }

  void advance(float real) {
    // chưa ai chém pha lê thì trời tối dần rồi đứng lại chờ; chém rồi thì chạy tới lúc nổ, xong đứng ở đêm trăng
    const float limit = awake ? SETTLED : WAITING;
    time = (std::max)(time, (std::min)(limit, time + real * (awake ? 1.0f : 0.3f)));
    engine->speed = time > BLAST + 0.12f && time < BLAST + 3.2f ? 0.45f : 1; // quay chậm lúc tường đổ
    engine->step = real * engine->speed;
    world += engine->step;
    if (time >= BLAST && !blasted) {
      blast();
      playTrack(tracks[1], 0.5f);
      rig.shake(0.45f);
    }
    physics->step(engine->step);
    act(real);
  }

  void update(Engine &engine) override {
    const float real = 1 / 60.0f;
    if (!started && extras.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
      startMusic();
    const Input &input = engine.input;
    if (input.wasPressed(Key::R)) {
      engine.change(std::make_unique<Showcase>());
      return;
    }
    if (input.wasPressed(Key::C))
      free = !free;
    hint -= real;
    advance(real);
    setSky();
    if (free)
      fly(real);
    else
      control(real);
    engine.stats.set("đồng hồ của đền", time);
    engine.stats.set("vật đang chuyển động", physics->getAwakeCount());
  }

  void draw(Engine &engine, Canvas &canvas) override {
    const int width = canvas.getWidth(), height = canvas.getHeight();
    if (flash > 0)
      canvas.fillRect({0, 0, width, height}, {215, 244, 255}, flash * flash * 0.85f);
    const auto line = [&](const std::string &text, float seen) {
      canvas.drawText(*small, text, width / 2, height - 22, {{214, 238, 255}, seen, true, Align::CENTER});
    };
    if (!awake && nearHeart())
      line("chuột trái: chém vào pha lê", 1);
    else if (hint > 0)
      line("chuột trái chém, chuột phải ném cầu", smoothStep(hint / 0.6f) * smoothStep((8.6f - hint) / 0.6f));
    if (const auto folder = engine.option("--anh")) { // chụp mỗi nửa giây một tấm, để xem lại
      const int now = static_cast<int>(world * 2);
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

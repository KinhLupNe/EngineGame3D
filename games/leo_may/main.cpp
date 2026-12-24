/**
 * Leo Mây: hiệp sĩ chạy nhảy qua các đảo bay, ba chặng từ sáng tới đêm, tới cổng vàng thì thắng.
 * W A S D chạy, Space nhảy (bấm nữa giữa không trung thì nhảy lần hai), chuột hay mũi tên để nhìn quanh.
 * Rơi thì về cờ gần nhất. P tạm dừng, R chơi lại từ đầu. Chui qua vòng sáng thì được nhảy thêm một lần giữa trời.
 * Bấm F6 bật path tracing thì cầu thủy tinh và cầu kim loại đẹp hết cỡ.
 * --may: máy tự chơi, để thử xem đường có đi được tới đích không.
 */
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/platform/ImageFile.h"
#include "engine/platform/Log.h"
#include "engine/render/DayCycle.h"
#include "engine/scene/CameraRig.h"
#include "engine/scene/Particles.h"
#include "games/leo_may/Gadgets.h"
#include "modules/craft/Synth.h"
#include <array>
#include <deque>
#include <future>
#include <unordered_map>

static const float RUN = 6.4f, JUMP = 8.4f, SECOND_JUMP = 7.6f, GRAVITY = 20;

// màu cầu vồng, turn từ 0 tới 1 là hết một vòng
static Color rainbow(float turn, float pale = 0.15f) {
  const auto part = [&](float shift) {
    const float t = std::abs(std::fmod(turn + shift + 1, 1.0f) * 6 - 3) - 1;
    return static_cast<uint8_t>(255 * (pale + (1 - pale) * std::clamp(t, 0.0f, 1.0f)));
  };
  return {part(0), part(2 / 3.0f), part(1 / 3.0f)};
}

// màu thủy tinh, đậm để nhìn là biết
static const Color RUBY{255, 96, 104}, AMBERGLASS{255, 176, 72}, LEAF{104, 236, 140}, SKY{92, 196, 255}, PLUM{186, 124, 255}, ROSE{255, 128, 204};

static Vec3 lightOf(const Color &color) { return Vec3(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f); }

static std::string clockText(float seconds) {
  char text[32];
  snprintf(text, sizeof(text), "%d:%04.1f", static_cast<int>(seconds) / 60, std::fmod(seconds, 60.0f));
  for (char &c : text)
    if (c == '.')
      c = ',';
  return text;
}

// bài nhạc nền vui, dài 32 giây, lặp lại được
static std::shared_ptr<const Sound> composeSong() {
  static const int CHORDS[8][4] = {{48, 64, 67, 72}, {43, 62, 67, 71}, {45, 64, 69, 72}, {41, 65, 69, 72},
                                   {48, 64, 67, 76}, {43, 62, 67, 74}, {41, 60, 65, 69}, {43, 59, 62, 67}};
  static const int TUNE[64] = {76, 0, 79, 0, 84, 0, 83, 79, 74, 0, 79, 0, 83, 0, 79, 0, 72, 0, 76, 0, 81, 0, 79, 76, 77, 0, 76, 0, 72, 0, 69, 0,
                               76, 0, 79, 84, 88, 0, 86, 84, 83, 0, 79, 0, 86, 0, 83, 0, 81, 0, 77, 0, 84, 0, 81, 77, 79, 0, 83, 0, 86, 0, 0, 0};
  const float beat = 0.5f, bar = 4;
  Synth song(32);
  for (int i = 0; i < 8; i++) {
    const float at = i * bar;
    for (int k = 0; k < 4; k++)
      song.add(Synth::BASS, at + k, 0.9f, static_cast<float>(CHORDS[i][0] - 12 + (k == 3 ? 7 : 0)), 0.42f);
    for (int k = 1; k < 4; k++)
      song.add(Synth::PAD, at, (std::min)(bar + 0.3f, 32 - at), static_cast<float>(CHORDS[i][k]), 0.1f, (k - 2) * 0.6f);
    for (int k = 0; k < 16; k++)
      song.add(Synth::PLUCK, at + k * 0.25f, 0.6f, static_cast<float>(CHORDS[i][1 + (k * 2 + k / 4) % 3] + (k % 8 == 6 ? 12 : 0)), k % 4 ? 0.07f : 0.11f,
               k % 2 ? 0.6f : -0.6f);
    for (int k = 0; k < 8; k++)
      song.add(Synth::HIT, at + k * beat, 0.12f, k % 2 ? 72.0f : 40.0f, k % 2 ? 0.1f : 0.24f);
  }
  for (int i = 0; i < 64; i++)
    if (TUNE[i])
      song.add(Synth::BELL, i * beat, 1.4f, static_cast<float>(TUNE[i]), 0.17f, 0.15f);
  song.echo(0.16f, 1.2f);
  song.press(1.6f);
  return song.finish(0.8f);
}

class LeoMay : public Game {
private:
  enum class State { TITLE, PLAY, DONE };
  enum class Stuff { GLASS, CHROME, GOLD, COPPER, WOOD, STONE };

  struct Coin {
    Model model;
    bool taken = false;
  };

  struct Flag {
    Vec3 place;
    Model gem;
    PointLight light{Vec3(), 9, Vec3(0.4f, 1, 0.6f), 0};
    size_t step = 0; // chặng đường của máy tự chơi tiếp từ đây
    float hour = 8;  // tới đây thì trời là mấy giờ
    float drop = 9;  // rơi xuống dưới cờ chừng này mét thì coi như ngã
  };

  // một điểm trên đường đi, cho máy tự chơi
  struct Step {
    std::function<Vec3()> place;
    std::function<bool()> ready; // trống là đi được ngay
  };

  Engine *engine = nullptr;
  Scene *scene = nullptr;
  Camera camera;
  CameraRig rig;
  State state = State::TITLE;
  float clock = 0;    // giây của thế giới
  float raceTime = 0; // giây tính cho người chơi
  float hour = 8;
  int falls = 0, coinsTaken = 0;
  size_t flagNow = 0;
  float black = 1; // màn đen lúc rơi, từ 0 tới 1
  bool returning = false;
  float bestTime = 0;
  int bestCoins = 0;
  bool newBest = false;
  std::string notice;
  float noticeLeft = 0;

  std::shared_ptr<const Font> small, middle, large, big;
  std::shared_ptr<const Sound> jumpSound, flipSound, landSound, coinSound, flagSound, hitSound, fallSound, winSound, springSound, glassSound, metalSound, woodSound, splashSound;
  std::future<std::shared_ptr<const Sound>> song;

  std::unique_ptr<PhysicsWorld> physics;
  std::unique_ptr<Character> player;
  std::unique_ptr<AnimatedModel> knight;
  std::vector<std::unique_ptr<Gadget>> gadgets;
  std::deque<Model> fixed;
  std::deque<Coin> coins;
  std::deque<Flag> flags;
  std::deque<PointLight> lamps;
  struct Spring {
    Vec3 top;
    Model *model;
    float radius, power;
    bool ball;      // quả cầu thủy tinh: phồng xẹp cả ba chiều
    float kick = 0; // vừa có người nhún, giảm dần về 0
  };
  std::vector<Spring> springs;

  struct Halo { // vòng sáng treo giữa đường nhảy
    Model ring;
    float hue = 0, rest = 0; // rest: vừa chui qua thì mờ đi một lúc
  };
  std::deque<Halo> halos;

  // đồ rời nằm ngay trên đường chạy: cầu, gạch, bè. Rơi mất thì mọc lại chỗ cũ.
  struct Loose {
    Model model;
    BodyId body = NO_BODY;
    Vec3 home;
    Quat turn;
    Stuff stuff = Stuff::WOOD;
    bool wet = false;
    bool resting = false; // ở xa nên đang cho ngủ
  };
  std::deque<Loose> loose;
  std::unordered_map<BodyId, Loose *> looseOf;

  struct Shard { // mảnh vỡ, sống vài giây
    Model model;
    BodyId body = NO_BODY;
    float left = 0;
  };
  std::deque<Shard> shards;

  std::vector<Model *> waters;
  bool swam = false;
  float untilClink = 0; // bao lâu nữa mới được kêu tiếng va chạm kế tiếp
  int clinks = 0;
  BodyId pillar = NO_BODY; // trụ đá đẩy đổ thành cầu
  Vec3 pillarHome;
  Vec3 slideTop, slideBottom;
  float slide = 0; // đang trượt nhanh cỡ nào
  Particles splash;

  struct Firework {
    Particles sparks;
    PointLight light{Vec3(), 26, Vec3(1, 1, 1), 0};
    float flash = 0;
  };
  std::array<Firework, 6> fireworks;
  size_t nextFirework = 0;
  float untilFirework = 1;

  struct Torch {
    Particles fire{Particles::fire()};
    size_t lamp;
  };
  std::deque<Torch> torches;
  std::vector<std::tuple<Model *, Vec3, float>> floaters; // cầu và vòng lơ lửng: vật, chỗ đứng, nhịp
  std::deque<Model> lanterns;
  std::array<SpotLight, 4> beams{SpotLight{Vec3(), Vec3(0, -1, 0), 0.3f, 20, Vec3(1, 0.25f, 0.5f), 0, 0.5f}, SpotLight{Vec3(), Vec3(0, -1, 0), 0.3f, 20, Vec3(0.25f, 0.7f, 1), 0, 0.5f},
                                 SpotLight{Vec3(), Vec3(0, -1, 0), 0.3f, 20, Vec3(0.35f, 1, 0.5f), 0, 0.5f}, SpotLight{Vec3(), Vec3(0, -1, 0), 0.3f, 20, Vec3(1, 0.7f, 0.25f), 0, 0.5f}};
  Vec3 dance; // quả cầu gương treo ở đây
  Model *mirrorBall = nullptr;
  std::array<Model, 4> shafts; // tia sáng nhìn thấy được của từng đèn quét
  std::array<Particles, 5> aurora;
  Particles trail, motes;
  std::shared_ptr<Mesh> ballMesh;
  Vec3 finish;
  Model finishGem;
  std::array<Model, 2> finishRings;
  std::vector<Step> route;

  Pictures ground, stoneSet, planks, stripes;
  Builder grass, stone, dark; // gom hình của cả đường vào ba lưới
  std::shared_ptr<Mesh> coinMesh, gemMesh;
  Particles dust{Particles::dust()}, sparkle{Particles::sparks()}, confetti;
  Decal blob;

  // chuyển động
  Vec3 walk, shove;
  float facing = PI, airTime = 0, sinceJumpKey = 9, flip = 0, stun = 0, landed = 0;
  bool usedSecond = false, holding = false;
  float quietMouse = 0;

  // máy tự chơi
  bool robot = false;
  size_t robotStep = 0;
  bool robotLeaving = false; // đã quyết đi rồi thì không đứng chờ nữa

  // ---------------------------- dựng đường ----------------------------

  void solid(const Vec3 &center, const Vec3 &size, const Quat &turn = {}) {
    BodySettings settings;
    settings.motion = Motion::FIXED;
    settings.friction = 0.8f;
    physics->add(Shape::box(size), center, turn, settings);
  }

  void step(const Vec3 &place, std::function<bool()> ready = nullptr) { route.push_back({[place] { return place; }, std::move(ready)}); }

  void coin(const Vec3 &place) {
    Coin &one = coins.emplace_back();
    one.model.mesh = coinMesh;
    one.model.position = place + Vec3(0, 0.95f, 0);
    one.model.color = {255, 200, 60};
    one.model.gloss = 0.85f;
    one.model.glow = 0.25f;
    one.model.name = "xu";
    one.model.castsShadow = false;
    scene->addModel(&one.model);
  }

  // xu xếp thành vòng cung từ a sang b, hợp với đường nhảy
  void coinArc(const Vec3 &a, const Vec3 &b, int count, float high) {
    for (int i = 0; i < count; i++) {
      const float t = count > 1 ? static_cast<float>(i) / (count - 1) : 0.5f;
      coin(blend(a, b, t) + Vec3(0, high * 4 * t * (1 - t), 0));
    }
  }

  // Đốm sáng nhỏ bay vòng quanh khối thủy tinh, để thấy ánh sáng đi xuyên qua nó thế nào
  struct Orbiter {
    Model orb;
    size_t lamp;
    Vec3 center;
    float reach, phase;
  };
  std::deque<Orbiter> orbiters;

  // đèn treo cành cây, gió thổi đung đưa
  struct Bulb {
    Model bulb;
    size_t lamp;
    Vec3 anchor;
    float drop, phase;
  };
  std::deque<Bulb> bulbs;

  // Đảo bay: mặt cỏ, dưới là đá nhọn. top là giữa mặt trên.
  void isle(const Vec3 &top, float width, float deep, uint32_t seed, bool rocky = false) {
    Builder &skin = rocky ? stone : grass;
    skin.box(top - Vec3(0, 0.35f, 0), Vec3(width, 0.7f, deep));
    solid(top - Vec3(0, 0.5f, 0), Vec3(width, 1, deep));
    Dice dice(seed);
    dark.color = rocky ? Color{146, 138, 150} : Color{150, 122, 96};
    dark.tube(top - Vec3(0, 0.7f + 0.4f, 0), (std::min)(width, deep) * 0.62f, (std::min)(width, deep) * 0.66f, 0.45f, 9);
    const float tall = (std::min)(width, deep) * dice.between(0.6f, 0.95f);
    dark.tube(top - Vec3(0, 1 + tall, 0), 0.3f, (std::min)(width, deep) * 0.6f, tall, 9);
    for (int i = 0; i < 4; i++) {
      const float wide = (std::min)(width, deep) * dice.between(0.3f, 0.5f);
      dark.rock(top + Vec3(dice.between(-0.34f, 0.34f) * width, -1.0f - wide * 0.95f, dice.between(-0.34f, 0.34f) * deep), Vec3(wide, wide * 1.5f, wide), seed * 7 + i, 7);
    }
  }

  // Cây tán tròn. Tán là nhiều tấm lá đục lỗ, nắng lọt qua kẽ lá xuống đất. bulbCount: treo mấy ngọn đèn màu.
  void tree(const Vec3 &foot, float size, uint32_t seed, int bulbCount = 0) {
    Dice dice(seed);
    dark.color = {116, 82, 56};
    dark.tube(foot, 0.2f * size, 0.13f * size, 1.5f * size, 7);
    const Vec3 fork = foot + Vec3(0, 1.35f * size, 0);
    const float turn = dice.between(0, 2 * PI);
    for (int i = 0; i < 3; i++) {
      const float angle = turn + i * 2 * PI / 3;
      dark.tube(fork, 0.1f * size, 0.05f * size, 0.95f * size, 5, Quat::around(Vec3(std::cos(angle), 0, -std::sin(angle)), 0.75f));
      leafCluster(fork + Vec3(std::sin(angle) * 0.72f, 0.72f, std::cos(angle) * 0.72f) * size, 0.78f * size, bulbCount > 0 ? 11 : 6, dice);
    }
    leafCluster(fork + Vec3(0, 1.25f, 0) * size, 0.95f * size, bulbCount > 0 ? 13 : 7, dice);
    BodySettings settings;
    settings.motion = Motion::FIXED;
    physics->add(Shape::cylinder(0.22f * size, 2 * size), foot + Vec3(0, size, 0), {}, settings);

    static const Color GLOWS[] = {{255, 176, 70}, {80, 220, 255}, {255, 90, 170}, {130, 255, 140}, {190, 120, 255}};
    for (int i = 0; i < bulbCount; i++) {
      const float angle = turn + 0.5f + i * 2 * PI / bulbCount;
      const Color color = GLOWS[(seed + i) % 5];
      Bulb &one = bulbs.emplace_back();
      one.anchor = fork + Vec3(std::sin(angle) * 1.15f, 0.75f, std::cos(angle) * 1.15f) * size;
      one.drop = dice.between(0.6f, 0.95f) * size;
      one.phase = angle * 3;
      one.bulb.mesh = smallBall;
      one.bulb.position = one.anchor - Vec3(0, one.drop, 0);
      one.bulb.scale = Vec3(0.17f, 0.21f, 0.17f);
      one.bulb.color = color;
      one.bulb.glow = 1.6f;
      one.bulb.castsShadow = false;
      one.bulb.name = "đèn treo cây";
      scene->addModel(&one.bulb);
      dark.color = {70, 60, 52};
      dark.box(one.anchor - Vec3(0, one.drop / 2, 0), Vec3(0.025f, one.drop, 0.025f));
      one.lamp = lamps.size();
      lamp(one.anchor, lightOf(color) * 1.15f, 6.5f, 1);
    }
  }

  // Chùm lá quanh center: các tấm xoay đủ hướng, tấm nào cũng có hai mặt. Một mặt hướng lên trời nên ăn nắng,
  // mặt kia hướng ra ngoài và chúc xuống nên ăn ánh đèn treo.
  void leafCluster(const Vec3 &center, float radius, int count, Dice &dice) {
    const Color tone = shade({255, 255, 255}, dice.between(0.82f, 1));
    for (int i = 0; i < count; i++) {
      const Quat turn = Quat::around(Vec3(0, 1, 0), dice.between(0, 2 * PI)) * Quat::around(Vec3(1, 0, 0), dice.between(-1.1f, 1.1f));
      const Vec3 middle = center + Vec3(dice.between(-0.4f, 0.4f), dice.between(-0.35f, 0.4f), dice.between(-0.4f, 0.4f)) * radius;
      const float half = radius * dice.between(0.75f, 1.0f);
      static const Vec2 UV[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      for (const bool back : {false, true}) {
        const uint32_t first = static_cast<uint32_t>(foliage.vertices.size());
        for (const Vec2 &uv : UV) {
          const Vec3 place = middle + turn.rotate(Vec3(uv.x * 2 - 1, uv.y * 2 - 1, 0)) * half;
          const Vec3 out = (place - center).normalize();
          foliage.vertices.emplace_back(place, (out * 0.6f + Vec3(0, back ? -0.35f : 1, 0)).normalize());
        }
        for (const int k : {0, 1, 2, 0, 2, 3}) {
          const int corner = back ? (4 - k) % 4 : k;
          foliage.indices.push_back(first + corner);
          foliage.cornerUVs.push_back(UV[corner]);
        }
        foliage.triangleColors.insert(foliage.triangleColors.end(), 2, tone);
      }
    }
  }
  Mesh foliage;

  static Texture paintLeaves() {
    const int size = 64;
    std::vector<Texel> texels(static_cast<size_t>(size) * size, Texel{{70, 120, 46}, 0});
    Dice dice(77);
    for (int i = 0; i < 62; i++) {
      const float angle = dice.between(0, 2 * PI), away = std::sqrt(dice.next()) * 0.86f, lean = dice.between(0, PI);
      const float cx = (std::cos(angle) * away + 1) * size / 2, cy = (std::sin(angle) * away + 1) * size / 2;
      const float length = dice.between(4.5f, 7), width = length * 0.45f;
      const Color leaf = shade(dice.next() < 0.2f ? Color{224, 232, 96} : Color{126, 206, 84}, dice.between(0.78f, 1.12f));
      for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
          const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
          const float u = (dx * std::cos(lean) + dy * std::sin(lean)) / length, v = (dy * std::cos(lean) - dx * std::sin(lean)) / width;
          if (u * u + v * v < 1)
            texels[static_cast<size_t>(y) * size + x] = {shade(leaf, std::abs(v) < 0.14f ? 1.18f : 1 - 0.18f * std::abs(v)), 255};
        }
    }
    return Texture(size, std::move(texels));
  }

  // day: ban ngày sáng mấy phần, 0 là chỉ bật khi trời tối
  void lamp(const Vec3 &place, const Vec3 &color, float radius = 11, float day = 0) {
    lampDay.push_back(day);
    lamps.emplace_back(place, radius, color, 0.0f);
    lamps.back().name = "đèn pha lê";
    scene->addLight(&lamps.back());
  }

  void crystal(const Vec3 &foot, float size, const Color &color, const Vec3 &light) {
    Model &gem = fixed.emplace_back(foot + Vec3(0, size * 1.1f, 0), gemMesh);
    gem.scale = Vec3(size, size, size);
    gem.color = color;
    gem.glow = 0.7f;
    gem.castsShadow = false;
    gem.orientation = Quat::around(Vec3(0.3f, 0, 0.2f), 0.2f);
    scene->addModel(&gem);
    lamp(foot + Vec3(0, size * 1.6f, 0), light);
  }

  // place: chỗ sống lại. Cột cờ đứng lệch sang bên cho khỏi che nhân vật.
  void flag(const Vec3 &place, float hour, const Vec3 &side = Vec3(-2, 0, 0)) {
    const Vec3 foot = place + side;
    Flag &one = flags.emplace_back();
    one.place = place;
    one.step = route.size();
    one.hour = hour;
    stone.tube(foot, 0.75f, 0.6f, 0.18f, 12);
    dark.color = {120, 112, 104};
    dark.tube(foot, 0.1f, 0.08f, 2.2f, 8);
    one.gem.mesh = gemMesh;
    one.gem.scale = Vec3(0.6f, 0.6f, 0.6f);
    one.gem.position = foot + Vec3(0, 2.8f, 0);
    one.gem.color = {120, 126, 134};
    one.gem.castsShadow = false;
    one.gem.name = "cờ";
    one.light.setPosition(foot + Vec3(0, 2.6f, 0.6f));
    scene->addModel(&one.gem);
    scene->addLight(&one.light);
    step(place);
  }

  void spring(const Vec3 &place) {
    Model &pad = fixed.emplace_back(place + Vec3(0, 0.12f, 0), nullptr);
    Builder shape;
    shape.color = {232, 70, 92};
    shape.tube(Vec3(0, -0.12f, 0), 0.95f, 0.85f, 0.24f, 16);
    shape.color = {255, 226, 110};
    shape.tube(Vec3(0, 0.12f, 0), 0.55f, 0.5f, 0.05f, 16);
    pad.mesh = shape.build();
    pad.name = "bệ nhún";
    scene->addModel(&pad);
    springs.push_back({place, &pad, 0.95f, 16.2f, false});
  }

  // ---------------------------- đồ trưng: thủy tinh, kim loại, ánh sáng ----------------------------

  Model &ball(const Vec3 &center, float radius, Stuff stuff, const Color &tint = {235, 248, 255}, bool solid = true) {
    Model &one = fixed.emplace_back(center, ballMesh);
    one.scale = Vec3(radius, radius, radius);
    dress(one, stuff, tint);
    scene->addModel(&one);
    if (solid) {
      BodySettings settings;
      settings.motion = Motion::FIXED;
      physics->add(Shape::sphere(radius), center, {}, settings);
    }
    return one;
  }

  Loose &addLoose(Stuff stuff, std::shared_ptr<Mesh> mesh, const Shape &shape, const Vec3 &scale, const Vec3 &place, float mass, const Quat &turn = {}) {
    Loose &one = loose.emplace_back();
    one.model.mesh = std::move(mesh);
    one.model.scale = scale;
    one.home = place;
    one.turn = turn;
    one.stuff = stuff;
    BodySettings settings;
    settings.mass = mass;
    settings.friction = stuff == Stuff::WOOD || stuff == Stuff::STONE ? 0.7f : 0.35f;
    settings.bounce = stuff == Stuff::GLASS ? 0.45f : 0.2f;
    one.body = physics->add(shape, place, turn, settings);
    physics->attach(one.body, one.model);
    looseOf[one.body] = &one;
    scene->addModel(&one.model);
    return one;
  }

  // cầu lăn được, nằm ngay trên lối chạy
  Loose &roller(const Vec3 &center, float radius, Stuff stuff, const Color &tint = {235, 248, 255}) {
    Loose &one = addLoose(stuff, smallBall, Shape::sphere(radius), Vec3(radius, radius, radius), center, 60 * radius * radius * (stuff == Stuff::GLASS ? 0.7f : 1.3f));
    dress(one.model, stuff, tint);
    return one;
  }

  // rải cầu kính, bạc, vàng, đồng quanh một sân
  void scatter(const Vec3 &middle, float wide, float deep, int count, uint32_t seed) {
    static const struct {
      Stuff stuff;
      Color tint;
    } LOOKS[] = {{Stuff::CHROME, {}}, {Stuff::GLASS, RUBY}, {Stuff::GOLD, {}}, {Stuff::GLASS, SKY}, {Stuff::GLASS, LEAF}, {Stuff::GLASS, PLUM}};
    Dice dice(seed);
    for (int i = 0; i < count; i++) {
      const float radius = dice.between(0.3f, 0.52f);
      roller(middle + Vec3(dice.between(-0.5f, 0.5f) * wide, radius + 0.05f + (i % 3) * 0.3f, dice.between(-0.5f, 0.5f) * deep), radius, LOOKS[i % 6].stuff, LOOKS[i % 6].tint);
    }
  }

  // mặt nước gợn sóng, và khối nước thật bên dưới để đồ nổi, người bơi
  void pool(const Vec3 &surface, float wide, float deep, float depth) {
    physics->addWater(surface - Vec3(0, depth / 2, 0), Vec3(wide, depth, deep));
    Model &water = fixed.emplace_back(surface, waterMesh);
    water.scale = Vec3(wide / 10, 1, deep / 10);
    water.color = {150, 222, 240};
    water.refraction = 1.33f;
    water.matter = Matter::WATER;
    water.castsShadow = false;
    water.name = "mặt nước";
    scene->addModel(&water);
    waters.push_back(&water);
    waterLevel.push_back(surface.y);
  }
  std::shared_ptr<Mesh> waterMesh, crateMesh, brickMesh;

  // Hồ nước trên đảo: bờ cỏ, đáy đá, bè gỗ và cầu nổi để nhảy qua, lỡ rơi thì bơi
  void buildLake() {
    const float wide = 13, deep = 13.4f, z = -14.7f, rim = 1.1f, level = -0.02f;
    for (const float side : {-1.0f, 1.0f}) {
      const Vec3 long_(side * (wide - rim) / 2, -1.1f, z), across(0, -1.1f, z + side * (deep - rim) / 2);
      grass.box(long_, Vec3(rim, 2.8f, deep));
      solid(long_, Vec3(rim, 2.8f, deep));
      grass.box(across, Vec3(wide - rim * 2, 2.8f, rim));
      solid(across, Vec3(wide - rim * 2, 2.8f, rim));
    }
    stone.box(Vec3(0, -2.4f, z), Vec3(wide - rim, 0.6f, deep - rim));
    solid(Vec3(0, -2.4f, z), Vec3(wide - rim, 0.6f, deep - rim));
    dark.color = {150, 122, 96};
    dark.tube(Vec3(0, -9, z), 0.4f, 5.6f, 6.4f, 10);
    pool(Vec3(0, level, z), wide - rim * 2, deep - rim * 2, 2.1f);
    const Vec3 size(2.2f, 0.36f, 2.0f);
    for (const Vec3 &place : {Vec3(-0.4f, 0.1f, -10.6f), Vec3(1.2f, 0.1f, -13.4f), Vec3(-0.8f, 0.1f, -16.2f), Vec3(0.6f, 0.1f, -18.8f)}) {
      addLoose(Stuff::WOOD, crateMesh, Shape::box(size), size, place, 420);
      coin(place + Vec3(0, 0.3f, 0));
    }
    roller(Vec3(3.4f, 0.4f, -12), 0.55f, Stuff::GLASS, ROSE);
    roller(Vec3(-3.6f, 0.4f, -14), 0.6f, Stuff::GLASS, LEAF);
    roller(Vec3(3.6f, 0.4f, -17.4f), 0.5f, Stuff::GLASS, AMBERGLASS);
    coin(Vec3(-3.4f, -1.9f, -17));
    coin(Vec3(3.6f, -1.9f, -14.6f));
    step(Vec3(0, 0.3f, -8.5f));
    step(Vec3(-0.4f, 0.3f, -20.8f));
  }

  // Cầu treo: từng tấm ván là một vật, nối nhau bằng khớp, đi lên thì võng và đung đưa
  void hangingBridge(const Vec3 &from, const Vec3 &to, int count, float sag) {
    const auto at = [&](int i) {
      const float t = static_cast<float>(i) / count;
      return blend(from, to, t) - Vec3(0, sag * 4 * t * (1 - t), 0);
    };
    BodyId before = NO_BODY;
    for (int i = 0; i < count; i++) {
      const Vec3 a = at(i), b = at(i + 1), way = (b - a).normalize(), side = (way * Vec3(0, 1, 0)).normalize();
      const Vec3 size(1.9f, 0.14f, lengthOf(b - a) - 0.08f);
      Loose &plank = addLoose(Stuff::WOOD, crateMesh, Shape::box(size), size, (a + b) * 0.5f, 45, Quat::fromAxes(side, side * way, way * -1));
      for (const float edge : {-0.85f, 0.85f}) {
        physics->addBallJoint(before, plank.body, a + side * edge);
        if (i == count - 1)
          physics->addBallJoint(NO_BODY, plank.body, b + side * edge);
      }
      before = plank.body;
      if (i % 3 == 1)
        coin((a + b) * 0.5f + Vec3(0, 0.15f, 0));
    }
    dark.color = {112, 80, 54};
    for (const Vec3 &end : {from, to})
      for (const float edge : {-1.1f, 1.1f})
        dark.tube(end + Vec3(edge, -0.4f, 0), 0.12f, 0.1f, 1.7f, 7);
  }

  // tường gạch xếp rời, cứ chạy thẳng vào mà húc
  void brickWall(const Vec3 &foot, int across, int rows) {
    const Vec3 size(1.0f, 0.52f, 0.42f);
    for (int row = 0; row < rows; row++)
      for (int i = 0; i < across - row % 2; i++) {
        Loose &brick = addLoose(Stuff::STONE, brickMesh, Shape::box(size), size * 0.98f,
                                foot + Vec3((i - (across - 1 - row % 2) / 2.0f) * 1.01f, 0.26f + row * 0.525f, 0), 5);
        brick.model.color = (row + i) % 3 ? Color{255, 176, 130} : Color{255, 214, 170};
      }
  }

  // rắc mảnh vỡ của một tấm vừa sập
  void shatter(const Crumble &tile) {
    const bool glass = tile.model.refraction > 0;
    Dice dice(static_cast<uint32_t>(clock * 60) + 1);
    const Vec3 size = tile.getSize();
    for (int i = 0; i < (glass ? 9 : 5); i++) {
      Shard &shard = shards.emplace_back();
      const Vec3 piece = glass ? Vec3(dice.between(0.3f, 0.75f), 0.1f, dice.between(0.3f, 0.75f)) : Vec3(dice.between(0.4f, 0.8f), 0.35f, dice.between(0.4f, 0.8f));
      shard.model.mesh = glass ? plainMesh : brickMesh;
      shard.model.scale = piece;
      shard.model.color = tile.model.color;
      shard.model.refraction = tile.model.refraction;
      shard.model.name = "mảnh vỡ";
      BodySettings settings;
      settings.mass = 3;
      settings.group = "mảnh vỡ";
      shard.body = physics->add(Shape::box(piece), tile.getHome() + Vec3(dice.between(-0.4f, 0.4f) * size.x, 0, dice.between(-0.4f, 0.4f) * size.z),
                                Quat::around(Vec3(0, 1, 0), dice.between(0, 3)), settings);
      physics->setVelocity(shard.body, Vec3(dice.between(-2, 2), dice.between(0, 2.5f), dice.between(-2, 2)));
      physics->attach(shard.body, shard.model);
      shard.left = 2.6f;
      scene->addModel(&shard.model);
    }
    engine->audio.playAt(glass ? glassSound : woodSound, tile.getHome(), {0.8f, glass ? 0.8f : 0.6f});
    sparkle.position = tile.getHome();
    if (glass)
      sparkle.burst(20);
  }
  std::shared_ptr<Mesh> plainMesh, smallBall;

  static void dress(Model &one, Stuff stuff, const Color &tint = {235, 248, 255}) {
    if (stuff == Stuff::GLASS) {
      one.refraction = 1.5f;
      one.color = tint;
      one.name = "cầu thủy tinh";
      return;
    }
    one.gloss = 1;
    one.color = stuff == Stuff::GOLD ? Color{255, 200, 100} : stuff == Stuff::COPPER ? Color{240, 150, 110} : Color{226, 232, 240};
    one.name = "cầu kim loại";
  }

  // cầu lớn lơ lửng bên đường, có vòng vàng quay quanh
  void planet(const Vec3 &center, float radius, Stuff stuff, const Color &tint = {235, 248, 255}) {
    Model &globe = ball(center, radius, stuff, tint, false);
    floaters.emplace_back(&globe, center, radius);
    Model &ring = fixed.emplace_back(center, makeRing(radius * 1.55f, radius * 0.06f, 32, 5));
    dress(ring, stuff == Stuff::GOLD ? Stuff::CHROME : Stuff::GOLD);
    ring.name = "vòng quanh cầu";
    scene->addModel(&ring);
    floaters.emplace_back(&ring, center, -radius); // số âm: cái này là vòng, phải quay
  }

  // viền sáng quanh mép trên của một tấm gạch, để gạch kính hay gạch đang tắt vẫn thấy được
  void rim(Model &tile, const Vec3 &size, const Color &color, float glow) {
    Builder bars;
    const float thick = 0.09f, y = size.y / 2;
    for (const float side : {-1.0f, 1.0f}) {
      bars.box(Vec3(0, y, side * size.z / 2), Vec3(size.x + thick, thick, thick));
      bars.box(Vec3(side * size.x / 2, y, 0), Vec3(thick, thick, size.z));
    }
    Model &frame = fixed.emplace_back(Vec3(), bars.build());
    frame.color = color;
    frame.glow = glow;
    frame.castsShadow = false;
    frame.name = "viền sáng";
    frame.attachTo(tile);
    scene->addModel(&frame);
  }

  // Khối thủy tinh màu đặt trên bệ vàng, ngang tầm mắt, có đốm sáng bay quanh
  void showpiece(const Vec3 &foot, float radius, const Color &tint, bool cut = false, float stand = 0.95f) {
    if (stand > 0) {
      Model &base = fixed.emplace_back(foot, pedestalMesh);
      base.scale = Vec3(radius, stand, radius);
      dress(base, Stuff::GOLD);
      base.gloss = 0.92f;
      base.name = "bệ vàng";
      scene->addModel(&base);
      BodySettings settings;
      settings.motion = Motion::FIXED;
      physics->add(Shape::cylinder(0.55f * radius, stand), foot + Vec3(0, stand / 2, 0), {}, settings);
    }
    const Vec3 center = foot + Vec3(0, stand + radius * (cut ? 1.15f : 0.97f), 0);
    if (cut) { // tinh thể mài cạnh
      Model &gem = fixed.emplace_back(center, gemMesh);
      gem.scale = Vec3(radius * 1.7f, radius * 1.25f, radius * 1.7f);
      dress(gem, Stuff::GLASS, tint);
      gem.name = "tinh thể màu";
      scene->addModel(&gem);
      floaters.emplace_back(&gem, center, 0.0f); // 0: đứng tại chỗ mà xoay
    } else {
      ball(center, radius, Stuff::GLASS, tint);
    }
    Orbiter &one = orbiters.emplace_back();
    one.orb.mesh = smallBall;
    one.orb.position = center;
    one.orb.scale = Vec3(0.11f, 0.11f, 0.11f);
    one.orb.color = paler(tint);
    one.orb.glow = 2;
    one.orb.castsShadow = false;
    one.orb.name = "đốm sáng";
    scene->addModel(&one.orb);
    one.center = center;
    one.reach = radius * 1.55f + 0.1f;
    one.phase = orbiters.size() * 1.7f;
    one.lamp = lamps.size();
    lamp(center, lightOf(tint) * 1.2f, 6, 1);
  }

  static Color paler(const Color &tint) { return mixColor(tint, {255, 255, 255}, 0.45f); }

  // khối thủy tinh màu lơ lửng bên lối đi
  void floatingGlass(const Vec3 &center, float radius, const Color &tint, bool cut) { showpiece(center - Vec3(0, radius, 0), radius, tint, cut, 0); }

  Model &gilded(const Vec3 &place, std::shared_ptr<Mesh> mesh, const Quat &turn) {
    Model &one = fixed.emplace_back(place, std::move(mesh));
    one.orientation = turn;
    dress(one, Stuff::GOLD);
    one.gloss = 0.9f;
    one.name = "khung gương";
    scene->addModel(&one);
    return one;
  }

  void glaze(Model &one) {
    dress(one, Stuff::CHROME);
    one.color = {238, 244, 250};
    one.mirror = true;
    one.name = "gương";
    scene->addModel(&one);
  }

  // Gương phẳng đứng, khung vàng, quay mặt về hướng yaw: 0 là nhìn về +z, tức nhìn vào người đang chạy tới
  void flatMirror(const Vec3 &foot, float width, float height, float yaw) {
    const Quat turn = Quat::around(Vec3(0, 1, 0), yaw);
    const Vec3 middle = foot + Vec3(0, height / 2 + 0.12f, 0);
    Builder frame;
    const float thick = 0.14f;
    for (const float side : {-1.0f, 1.0f}) {
      frame.box(Vec3(side * (width + thick) / 2, 0, 0), Vec3(thick, height + thick * 2, 0.2f));
      frame.box(Vec3(0, side * (height + thick) / 2, 0), Vec3(width, thick, 0.2f));
    }
    frame.box(Vec3(0, 0, -0.07f), Vec3(width, height, 0.05f));
    gilded(middle, frame.build(), turn);
    Model &glass = fixed.emplace_back(middle, std::make_shared<Mesh>(Mesh::createQuad(width, height)));
    glass.orientation = turn;
    glaze(glass);
    solid(middle, Vec3(width + thick * 2, height + thick * 2, 0.22f), turn);
  }

  // Gương cong tròn. bulge lớn hơn 0 là lồi: thấy rộng mà người nhỏ xíu. Nhỏ hơn 0 là lõm: lại gần thì người to ra,
  // đứng xa thì lộn ngược.
  void dishMirror(const Vec3 &foot, float radius, float bulge, float yaw) {
    const Quat turn = Quat::around(Vec3(0, 1, 0), yaw);
    const Vec3 middle = foot + Vec3(0, radius + 0.55f, 0);
    gilded(middle, makeRing(radius + 0.05f, 0.1f, 32, 6), turn);
    Builder back;
    back.tube(Vec3(0, 0, -std::abs(bulge) - 0.12f), radius, radius, 0.06f, 24, Quat::around(Vec3(1, 0, 0), PI / 2));
    back.box(Vec3(0, -radius - 0.3f, 0), Vec3(0.2f, 0.6f, 0.2f));
    back.box(Vec3(0, -radius - 0.5f, 0), Vec3(1.1f, 0.12f, 0.7f));
    gilded(middle, back.build(), turn);
    Model &glass = fixed.emplace_back(middle, makeDish(radius, bulge));
    glass.orientation = turn;
    glaze(glass);
    solid(middle - Vec3(0, 0.27f, 0), Vec3(radius * 1.7f, radius * 2 + 0.5f, 0.4f), turn);
  }

  void halo(const Vec3 &center, float yaw = 0) {
    Halo &one = halos.emplace_back();
    one.ring.mesh = haloMesh;
    one.ring.position = center;
    one.ring.orientation = Quat::around(Vec3(0, 1, 0), yaw);
    one.ring.glow = 1;
    one.ring.castsShadow = false;
    one.ring.name = "vòng sáng";
    one.hue = halos.size() * 0.13f;
    scene->addModel(&one.ring);
  }
  std::shared_ptr<Mesh> haloMesh, pedestalMesh;
  std::vector<float> lampDay;

  // Cầu thủy tinh có lõi sáng, đạp lên thì nhún bật lên
  void bouncer(const Vec3 &top, float radius, const Color &color) {
    Model &globe = ball(top - Vec3(0, radius, 0), radius, Stuff::GLASS, shade(color, 1));
    globe.color = mixColor(color, {255, 255, 255}, 0.35f);
    Model &core = fixed.emplace_back(Vec3(), ballMesh);
    core.scale = Vec3(0.34f, 0.34f, 0.34f);
    core.color = color;
    core.glow = 1.6f;
    core.castsShadow = false;
    core.attachTo(globe);
    scene->addModel(&core);
    lamp(top + Vec3(0, 0.9f, 0), lightOf(color), 9);
    springs.push_back({top, &globe, 1.25f, 10.8f, true});
  }

  void torch(const Vec3 &foot, const Vec3 &inward) {
    dark.color = {110, 92, 78};
    dark.tube(foot, 0.09f, 0.09f, 1.5f, 7);
    dark.tube(foot + Vec3(0, 1.45f, 0), 0.1f, 0.24f, 0.22f, 8);
    lamp(foot + Vec3(0, 2.1f, 0) + inward * 0.4f, Vec3(1, 0.6f, 0.28f), 10);
    Torch &one = torches.emplace_back();
    one.lamp = lamps.size() - 1;
    one.fire.position = foot + Vec3(0, 1.7f, 0);
    scene->addParticles(&one.fire);
  }

  void firework(const Vec3 &place, const Color &color, float power = 1) {
    Firework &one = fireworks[nextFirework++ % fireworks.size()];
    one.sparks.settings.colorStart = color;
    one.sparks.settings.colorEnd = shade(color, 0.5f);
    one.sparks.settings.speed = {5 * power, 9 * power};
    one.sparks.position = place;
    one.sparks.burst(130);
    one.light.setPosition(place);
    one.light.setColor(lightOf(color));
    one.flash = 1;
  }

  Mover &mover(const Vec3 &size, std::function<Vec3(float)> path, bool glass = false) {
    Builder shape;
    shape.tile = 2;
    shape.box(Vec3(), size);
    auto mesh = shape.build(glass ? nullptr : planks);
    auto one = std::make_unique<Mover>(*scene, *physics, mesh, size, std::move(path));
    Mover &result = *one;
    if (glass) { // nhìn xuyên xuống biển mây
      result.model.refraction = 1.08f;
      result.model.color = {214, 236, 255};
    }
    gadgets.push_back(std::move(one));
    return result;
  }

  // máy chỉ bước lên bệ khi nó đang ở gần, và rời bệ khi đích đã trong tầm nhảy
  void ride(Mover &platform, float high) {
    route.push_back({[&platform, high] { return platform.model.position + Vec3(0, high, 0); }, [this, &platform, high] {
                       const Vec3 d = platform.model.position + Vec3(0, high, 0) - player->getPosition();
                       return std::sqrt(d.x * d.x + d.z * d.z) < 4.6f && d.y < 1.9f && d.y > -3;
                     }});
  }

  std::function<bool()> within(const Vec3 &target, float reach, float up = 2) {
    return [this, target, reach, up] {
      const Vec3 d = target - player->getPosition();
      return std::sqrt(d.x * d.x + d.z * d.z) < reach && d.y < up;
    };
  }

  void buildMorning() {
    isle(Vec3(0, 0, 0), 13, 12, 1);
    tree(Vec3(-4.7f, 0, -0.6f), 1.25f, 1, 3);
    tree(Vec3(4.9f, 0, 0.2f), 1.1f, 2, 3);
    tree(Vec3(4.4f, 0, 4.4f), 1.4f, 3);
    flag(Vec3(0, 0, 2.4f), 7.2f);
    showpiece(Vec3(-2.9f, 0, -4.5f), 0.85f, RUBY);
    showpiece(Vec3(2.9f, 0, -4.5f), 0.85f, SKY);
    flatMirror(Vec3(-5.1f, 0, -4.9f), 1.7f, 2.6f, 0.45f);
    dishMirror(Vec3(5.2f, 0, -4.9f), 1.05f, 0.4f, -0.5f);
    roller(Vec3(-1.7f, 0.85f, -2.4f), 0.7f, Stuff::GLASS, LEAF);
    roller(Vec3(1.6f, 0.65f, -3.4f), 0.6f, Stuff::GOLD);
    roller(Vec3(-0.2f, 0.45f, -4.4f), 0.4f, Stuff::CHROME);
    planet(Vec3(-10, 4.5f, -17), 1.9f, Stuff::CHROME);
    planet(Vec3(8.5f, 7, -37), 2.2f, Stuff::GLASS, SKY);
    planet(Vec3(-9.5f, 11, -62), 2.0f, Stuff::GOLD);

    // hồ nước: nhảy bè, hoặc bơi
    buildLake();
    showpiece(Vec3(-5.9f, 0.3f, -8.6f), 0.62f, AMBERGLASS, true, 0.7f);
    showpiece(Vec3(5.9f, 0.3f, -8.6f), 0.62f, PLUM, true, 0.7f);
    showpiece(Vec3(-5.9f, 0.3f, -20.8f), 0.7f, LEAF, false, 0.7f);
    showpiece(Vec3(5.9f, 0.3f, -20.8f), 0.7f, ROSE, false, 0.7f);
    isle(Vec3(-1, 1.6f, -24.5f), 4.4f, 4.4f, 4);
    // hai hàng thủy tinh màu lơ lửng dọc cầu treo
    static const Color ROW[] = {RUBY, AMBERGLASS, LEAF, SKY, PLUM, ROSE};
    for (int i = 0; i < 6; i++)
      floatingGlass(Vec3(-1 + (i % 2 ? 2.7f : -2.7f), 2.5f + 0.25f * (i % 3), -28.6f - i * 1.9f), 0.62f, ROW[i], i % 3 == 1);
    coin(Vec3(-1, 1.6f, -24.5f));
    halo(Vec3(-0.6f, 2.7f, -21.6f));
    step(Vec3(-1, 1.6f, -24.5f));

    hangingBridge(Vec3(-1, 1.55f, -26.8f), Vec3(-1, 1.55f, -39.9f), 11, 1.0f);

    // bệ nhún lên đảo cao
    isle(Vec3(-1, 1.6f, -43.5f), 6.4f, 7, 5);
    tree(Vec3(-3.5f, 1.6f, -45.8f), 1.1f, 6, 3);
    showpiece(Vec3(1.5f, 1.6f, -41.4f), 0.75f, RUBY, true);
    spring(Vec3(-1, 1.6f, -45));
    step(Vec3(-1, 1.6f, -42));
    coinArc(Vec3(-1, 5, -47), Vec3(-1, 7.4f, -51), 4, 1.2f);
    halo(Vec3(-1, 7.6f, -46.8f));
    isle(Vec3(-1, 6.6f, -53.5f), 7.5f, 7, 7);
    tree(Vec3(2.2f, 6.6f, -56), 1.1f, 8, 3);
    showpiece(Vec3(-3.8f, 6.6f, -51.4f), 0.8f, PLUM);
    roller(Vec3(-2.4f, 7.5f, -54.6f), 0.75f, Stuff::GLASS, ROSE);
    roller(Vec3(0.6f, 7.3f, -55.6f), 0.6f, Stuff::CHROME);
    step(Vec3(-1, 6.6f, -53.5f));

    // bệ di động đầu tiên
    const Vec3 size(3, 0.4f, 3);
    Mover &boat = mover(size, [](float t) { return Vec3(-1, 6.4f, -63.6f + 4.2f * std::sin(t * 1.05f)); });
    step(Vec3(-1, 6.6f, -56.2f));
    ride(boat, 0.2f);
    coin(Vec3(-1, 6.6f, -63.6f));
    halo(Vec3(-1, 8, -69));
    isle(Vec3(-1, 6.6f, -74), 8, 8, 9);
    roller(Vec3(1.0f, 7.4f, -73.6f), 0.7f, Stuff::COPPER);
    roller(Vec3(-2.6f, 7.2f, -72.6f), 0.5f, Stuff::GLASS, LEAF);
    tree(Vec3(-4.2f, 6.6f, -76.8f), 1.3f, 10, 3);
    showpiece(Vec3(2.2f, 6.6f, -76.9f), 0.8f, SKY);
    showpiece(Vec3(-4.2f, 6.6f, -71), 0.7f, AMBERGLASS, true);
    step(Vec3(-1, 6.6f, -72), within(Vec3(-1, 6.6f, -70.5f), 5.2f));
  }

  void column(const Vec3 &foot, float tall) {
    stone.box(foot + Vec3(0, 0.2f, 0), Vec3(1.3f, 0.4f, 1.3f));
    stone.tube(foot + Vec3(0, 0.4f, 0), 0.45f, 0.38f, tall, 12);
    stone.box(foot + Vec3(0, tall + 0.5f, 0), Vec3(1.3f, 0.3f, 1.3f));
    BodySettings settings;
    settings.motion = Motion::FIXED;
    physics->add(Shape::cylinder(0.5f, tall), foot + Vec3(0, tall / 2, 0), {}, settings);
  }

  std::shared_ptr<Mesh> barMesh(float length) {
    Builder shape;
    shape.tile = 0.9f;
    shape.box(Vec3(), Vec3(length, 0.34f, 0.34f));
    return shape.build(stripes);
  }

  void buildEvening() {
    flag(Vec3(-1, 6.6f, -75.5f), 15.6f);

    // sân tròn có thanh quay
    isle(Vec3(-1, 6.6f, -87), 12, 12, 11, true);
    for (const float x : {-5.0f, 5.0f})
      for (const float z : {-5.0f, 5.0f})
      {
        const float tall = x * z > 0 ? 3.4f : 2.0f;
        const Vec3 foot(-1 + x, 6.6f, -87 + z);
        column(foot, tall);
        showpiece(foot + Vec3(0, tall + 0.62f, 0), 0.75f, x > 0 ? (z > 0 ? RUBY : SKY) : z > 0 ? LEAF : AMBERGLASS, x * z > 0, 0);
      }
    stone.tube(Vec3(-1, 6.6f, -87), 0.6f, 0.5f, 1.5f, 12);
    solid(Vec3(-1, 7.4f, -87), Vec3(0.9f, 1.6f, 0.9f));
    gadgets.push_back(std::make_unique<Spinner>(*scene, *physics, barMesh(9.6f), Vec3(-1, 7.1f, -87), 9.6f, 1.5f));
    for (int i = 0; i < 6; i++) {
      const float angle = i * PI / 3;
      coin(Vec3(-1 + std::sin(angle) * 3.4f, 6.6f, -87 + std::cos(angle) * 3.4f));
    }
    flatMirror(Vec3(-6.7f, 6.6f, -87), 5, 3, PI / 2); // cả sân cầu hiện ra lần nữa trong gương
    dishMirror(Vec3(4.7f, 6.6f, -87), 1.3f, 0.5f, -PI / 2);
    step(Vec3(1.4f, 6.6f, -82.4f));
    step(Vec3(2.2f, 6.6f, -87));
    step(Vec3(-0.6f, 6.6f, -92));

    planet(Vec3(9.5f, 11, -98), 2.1f, Stuff::COPPER);
    planet(Vec3(-10.5f, 13, -118), 2.4f, Stuff::GLASS, AMBERGLASS);
    scatter(Vec3(-1, 6.7f, -84.4f), 8, 3, 9, 51); // thanh quay hất cầu bay tứ tung
    scatter(Vec3(-1, 6.7f, -89.6f), 8, 3, 9, 52);
    halo(Vec3(-0.6f, 9.3f, -102.9f), 0.7f);
    halo(Vec3(1, 10.2f, -112.9f));

    // gạch sụp, đừng đứng lại
    Builder shape;
    shape.tile = 2;
    const Vec3 size(2.2f, 0.45f, 2.2f);
    shape.box(Vec3(), size);
    const auto brick = shape.build(stoneSet);
    const Vec3 PLACES[] = {Vec3(-0.6f, 6.7f, -95.6f), Vec3(1.8f, 7.1f, -98.4f), Vec3(0, 7.5f, -101.6f),
                           Vec3(-2.6f, 7.9f, -104.2f), Vec3(-1, 8.3f, -107.6f), Vec3(1.4f, 8.6f, -110.6f)};
    for (const Vec3 &place : PLACES) {
      auto one = std::make_unique<Crumble>(*scene, *physics, brick, place - Vec3(0, size.y / 2, 0), size);
      one->model.color = {255, 206, 160};
      Crumble *tile = one.get();
      gadgets.push_back(std::move(one));
      step(place, [tile] { return tile->isWhole(); });
      coin(place);
    }

    // cầu hẹp có ba cái búa
    isle(Vec3(0, 8.6f, -115.5f), 5, 4.4f, 12, true);
    step(Vec3(0, 8.6f, -115.5f));
    showpiece(Vec3(-1.9f, 8.6f, -116.8f), 0.5f, ROSE, false, 0.8f);
    showpiece(Vec3(1.9f, 8.6f, -116.8f), 0.5f, SKY, false, 0.8f);
    for (int i = 0; i < 3; i++) // đèn thủy tinh treo dưới xà của ba cái búa
      floatingGlass(Vec3(i % 2 ? -3.6f : 3.6f, 14.6f, -122 - i * 5.4f), 0.75f, i == 0 ? PLUM : i == 1 ? AMBERGLASS : LEAF, true);
    stone.box(Vec3(0, 8.3f, -127.6f), Vec3(2.6f, 0.6f, 19.8f));
    solid(Vec3(0, 8.3f, -127.6f), Vec3(2.6f, 0.6f, 19.8f));
    for (int i = 0; i < 3; i++) {
      const float z = -122 - i * 5.4f;
      for (const float x : {-5.2f, 5.2f}) {
        stone.box(Vec3(x, 10.6f, z), Vec3(0.8f, 13, 0.8f));
        dark.color = {146, 138, 150};
        dark.rock(Vec3(x, 3.6f, z), Vec3(2.4f, 3.6f, 2.4f), 60 + i, 7);
      }
      stone.box(Vec3(0, 17.3f, z), Vec3(11.6f, 0.7f, 0.9f));
      Builder hammer;
      hammer.color = {92, 84, 80};
      hammer.box(Vec3(0, -3.4f, 0), Vec3(0.16f, 6.8f, 0.16f));
      hammer.color = {196, 76, 62};
      hammer.tube(Vec3(0, -7.2f, -0.95f), 1.0f, 1.0f, 1.9f, 14, Quat::around(Vec3(1, 0, 0), PI / 2));
      hammer.color = {238, 200, 110};
      hammer.tube(Vec3(0, -7.2f, -0.35f), 1.05f, 1.05f, 0.7f, 14, Quat::around(Vec3(1, 0, 0), PI / 2));
      auto one = std::make_unique<Hammer>(*scene, hammer.build(), Vec3(0, 16.9f, z), 7.2f, 0.95f, 1.7f, i * 1.4f);
      one->model.gloss = 0.72f; // đầu búa sơn bóng, soi được trời chiều
      Hammer *swinging = one.get();
      gadgets.push_back(std::move(one));
      // đợi búa sang hẳn một bên rồi mới băng qua
      step(Vec3(0, 8.6f, z + 2.4f));
      step(Vec3(0, 8.6f, z - 2.2f), [this, swinging] {
        for (float ahead = 0.1f; ahead < 0.85f; ahead += 0.1f)
          if (std::abs(swinging->ball(clock + ahead).x) < 1.75f)
            return false;
        return true;
      });
      coin(Vec3(0, 8.6f, z));
    }
    isle(Vec3(0, 8.6f, -141.5f), 8, 8, 13, true);
    column(Vec3(3.3f, 8.6f, -144.6f), 2.6f);
    showpiece(Vec3(3.3f, 11.82f, -144.6f), 0.75f, RUBY, false, 0);
    showpiece(Vec3(-3.2f, 13.42f, -144.6f), 0.75f, SKY, true, 0);
    column(Vec3(-3.2f, 8.6f, -144.6f), 4.2f);
    brickWall(Vec3(0, 8.6f, -138.9f), 7, 5);
    step(Vec3(0, 8.6f, -141));
  }

  void buildDusk() {
    flag(Vec3(0, 8.6f, -142.6f), 17.5f, Vec3(0, 0, -2));
    // thang máy
    Mover &lift = mover(Vec3(3.2f, 0.4f, 3.2f), [](float t) { return Vec3(6.6f, 12.6f - 4.2f * std::cos(t * 0.8f), -141.5f); });
    step(Vec3(3.2f, 8.6f, -141.5f));
    ride(lift, 0.2f);
    for (int i = 0; i < 3; i++)
      coin(Vec3(6.6f, 9.8f + i * 2.2f, -141.5f));
    isle(Vec3(13, 16.6f, -141.5f), 6.4f, 7, 14, true);
    step(Vec3(11.4f, 16.6f, -141.5f), within(Vec3(11.4f, 16.6f, -141.5f), 5.6f, 0.9f));

    // dốc đá lăn
    const Vec3 low(16, 16.6f, -141.5f), high(40, 23.4f, -141.5f);
    const Vec3 way = (high - low).normalize();
    const Quat tilt = Quat::around(Vec3(0, 0, 1), std::asin(way.y));
    const Vec3 up = tilt.rotate(Vec3(0, 1, 0)), centre = (low + high) * 0.5f - up * 0.4f;
    stone.box(centre, Vec3(lengthOf(high - low) + 0.6f, 0.8f, 6.4f), tilt);
    solid(centre, Vec3(lengthOf(high - low) + 0.6f, 0.8f, 6.4f), tilt);
    // cầu lăn hết dốc thì chạy tiếp qua cả sàn dưới chân dốc, tới mép mới rơi
    const float big = 0.64f, bend = big * std::tan(std::asin(way.y) / 2);
    const Vec3 above = up * big;
    for (int i = 0; i < 6; i++) {
      const Vec3 lane(0, 0, (i * 2 % 3 - 1) * 2.0f);
      auto one = std::make_unique<Boulder>(*scene, ballMesh, high + above + way * 0.3f + lane, low + above + way * bend + lane, Vec3(9.7f, low.y + big, low.z) + lane, big, 5.2f, i * 7.0f, 42.0f);
      static const Stuff METALS[] = {Stuff::CHROME, Stuff::GOLD, Stuff::COPPER};
      dress(one->model, METALS[i % 3]);
      gadgets.push_back(std::move(one));
    }
    for (int i = 0; i < 5; i++) {
      const Vec3 place = blend(low, high, 0.12f + i * 0.19f) + Vec3(0, 0, i % 2 ? 1.7f : -1.7f);
      coin(place);
      step(blend(low, high, 0.12f + i * 0.19f));
    }
    for (int i = 0; i < 4; i++) { // đuốc hai bên dốc, để thấy đá lăn tới
      const float side = i % 2 ? 3.0f : -3.0f;
      const Vec3 foot = blend(low, high, 0.14f + i * 0.24f) + Vec3(0, 0, side);
      torch(foot, Vec3(0, 0, -side / 3));
    }
    isle(Vec3(45.4f, 23.4f, -141.5f), 10, 9, 15, true);
    column(Vec3(49, 23.4f, -138.6f), 3.6f);
    planet(Vec3(28, 28, -151), 2.6f, Stuff::CHROME);
    // tháp khối vàng bạc chắn ngay đầu dốc
    for (int row = 0; row < 3; row++)
      for (int i = 0; i < 3 - row; i++) {
        const Vec3 size(1.2f, 1.2f, 1.2f);
        Loose &cube = addLoose(row % 2 ? Stuff::CHROME : Stuff::GOLD, plainMesh, Shape::box(size), size, Vec3(42.6f, 24.02f + row * 1.21f, -141.5f + (i - (2 - row) / 2.0f) * 1.25f), 16);
        dress(cube.model, row % 2 ? Stuff::CHROME : Stuff::GOLD);
        cube.model.mirror = true; // chạy tới là thấy mình trong đó
      }
    showpiece(Vec3(46.4f, 23.4f, -138.4f), 1.1f, RUBY);
    dishMirror(Vec3(49.7f, 23.4f, -141.6f), 1.4f, -0.45f, -PI / 2); // chạy lên dốc là thấy mình lộn ngược trong đó
    showpiece(Vec3(42, 23.4f, -138), 0.7f, AMBERGLASS, true);
    step(Vec3(43.5f, 23.4f, -141.5f));
  }

  void buildNight() {
    flag(Vec3(46, 23.4f, -142), 20.4f);
    const Color CYAN{60, 190, 255}, PINK{255, 60, 150}, GREEN{60, 255, 150}, VIOLET{140, 80, 255}, AMBER{255, 160, 50};
    const Vec3 CYAN_LIGHT(0.3f, 0.75f, 1), PINK_LIGHT(1, 0.3f, 0.6f), GREEN_LIGHT(0.3f, 1, 0.55f), VIOLET_LIGHT(0.6f, 0.4f, 1), AMBER_LIGHT(1, 0.65f, 0.3f);
    crystal(Vec3(42, 23.4f, -145), 1.1f, CYAN, CYAN_LIGHT);
    crystal(Vec3(49.4f, 23.4f, -144.8f), 0.8f, PINK, PINK_LIGHT);

    // gạch chớp tắt
    Builder shape;
    const Vec3 size(2.5f, 0.4f, 2.5f);
    shape.box(Vec3(), size);
    const auto tile = shape.build();
    for (int i = 0; i < 7; i++) {
      const Vec3 place(46 + (i % 2 ? 1.2f : -1.2f) * (i > 0), 23.6f + i * 0.45f, -149 - i * 3.9f);
      auto one = std::make_unique<Blink>(*scene, *physics, tile, place - Vec3(0, size.y / 2, 0), size, i % 2 ? 0 : Blink::PERIOD / 2, i % 2 ? PINK : CYAN);
      Blink *blink = one.get();
      rim(one->model, size, i % 2 ? PINK : CYAN, 0.5f);
      gadgets.push_back(std::move(one));
      step(place, [this, blink] { return blink->lasts(clock, 1.35f); });
      if (i % 2)
        coin(place);
      if (i % 3 == 1)
        lamp(place + Vec3(0, 1.6f, 0), i % 2 ? PINK_LIGHT : CYAN_LIGHT, 9);
    }

    // sân đêm: hai thanh quay ngược chiều
    isle(Vec3(46, 26.8f, -182), 11.5f, 11.5f, 16, true);
    crystal(Vec3(41.4f, 26.8f, -177.6f), 1.2f, VIOLET, VIOLET_LIGHT);
    crystal(Vec3(50.6f, 26.8f, -186.4f), 1.3f, GREEN, GREEN_LIGHT);
    dishMirror(Vec3(40.8f, 26.8f, -182), 1.3f, 0.5f, PI / 2);
    flatMirror(Vec3(51.2f, 26.8f, -182), 4.4f, 3, -PI / 2);
    showpiece(Vec3(50.7f, 26.8f, -177.3f), 0.9f, SKY);
    showpiece(Vec3(41.3f, 26.8f, -186.7f), 0.9f, ROSE);
    stone.tube(Vec3(46, 26.8f, -182), 0.6f, 0.5f, 1.4f, 12);
    solid(Vec3(46, 27.6f, -182), Vec3(0.9f, 1.6f, 0.9f));
    gadgets.push_back(std::make_unique<Spinner>(*scene, *physics, barMesh(9.4f), Vec3(46, 27.3f, -182), 9.4f, -1.25f));
    scatter(Vec3(46, 26.9f, -179.4f), 8, 3, 8, 53);
    scatter(Vec3(46, 26.9f, -184.6f), 8, 3, 7, 54);
    for (int i = 0; i < 5; i++)
      coin(Vec3(46 + std::sin(i * 1.2566f) * 3.6f, 26.8f, -182 + std::cos(i * 1.2566f) * 3.6f));
    step(Vec3(47.6f, 26.8f, -178));
    step(Vec3(49, 26.8f, -182));
    step(Vec3(46.4f, 26.8f, -186.8f));

    // quả cầu gương treo giữa sân, bốn chùm đèn màu quét quanh
    dance = Vec3(46, 33.2f, -182);
    Model &mirror = ball(dance, 1.15f, Stuff::CHROME, {}, false);
    mirrorBall = &mirror;
    floaters.emplace_back(&mirror, dance, 0.4f);
    for (SpotLight &beam : beams) {
      beam.setPosition(dance - Vec3(0, 1.3f, 0));
      beam.name = "đèn quét";
      scene->addLight(&beam);
    }
    std::vector<Texel> veil(16 * 16, Texel{{255, 255, 255}, 46});
    const Pictures veils = onePicture(Texture(16, std::move(veil)));
    for (size_t i = 0; i < shafts.size(); i++) {
      Builder cone; // đỉnh ở gốc, tỏa xuống theo -y
      cone.tube(Vec3(0, -9, 0), 1.7f, 0.05f, 9, 12);
      shafts[i].mesh = cone.build(veils);
      const Vec3 tint = beams[i].getColor();
      shafts[i].color = {static_cast<uint8_t>(tint.x * 255), static_cast<uint8_t>(tint.y * 255), static_cast<uint8_t>(tint.z * 255)};
      shafts[i].castsShadow = shafts[i].visible = false;
      shafts[i].takesDecals = false;
      shafts[i].name = "tia đèn quét";
      scene->addModel(&shafts[i]);
    }
    planet(Vec3(34, 33, -172), 2.3f, Stuff::GLASS, {190, 200, 255});
    planet(Vec3(58, 36, -196), 2.6f, Stuff::GOLD);
    halo(Vec3(46, 27.6f, -168.6f));

    // bánh xe quay: bốn bệ, lên rồi sang bên kia
    const Vec3 hub(46, 29.6f, -197);
    for (int i = 0; i < 4; i++) {
      Mover &seat = mover(Vec3(2.8f, 0.4f, 2.8f), [hub, i](float t) {
        const float angle = t * 0.62f + i * PI / 2;
        return hub + Vec3(0, std::sin(angle) * 5.2f, std::cos(angle) * 5.2f);
      }, true);
      rim(seat.model, Vec3(2.8f, 0.4f, 2.8f), rainbow(i / 4.0f), 0.9f);
      if (i == 0)
        route.push_back({[this] { return wheelSeat->model.position + Vec3(0, 0.2f, 0); }, [this, hub] {
                           // chọn bệ nào đang đi lên ở phía gần
                           for (Mover *seat : seats) {
                             const Vec3 d = seat->model.position - hub;
                             if (d.z > 3.2f && d.y > -4.1f && d.y < -0.9f) {
                               wheelSeat = seat;
                               return true;
                             }
                           }
                           return false;
                         }});
      seats.push_back(&seat);
    }
    wheelSeat = seats[0];
    dark.color = {120, 110, 140};
    dark.tube(hub - Vec3(0.5f, 0, 0) + Vec3(-1.6f, 0, 0), 0.5f, 0.5f, 0.6f, 10, Quat::around(Vec3(0, 0, 1), -PI / 2));
    lamp(hub, AMBER_LIGHT, 13);
    Model &heart = fixed.emplace_back(hub, gemMesh);
    heart.color = AMBER;
    heart.glow = 0.8f;
    heart.castsShadow = false;
    scene->addModel(&heart);
    coin(hub + Vec3(0, 6, 0));
    isle(Vec3(46, 31, -208.5f), 7, 6, 17, true);
    crystal(Vec3(43.2f, 31, -210.4f), 0.9f, AMBER, AMBER_LIGHT);
    showpiece(Vec3(48.8f, 31, -206.6f), 0.7f, PLUM, true);
    step(Vec3(46, 31, -207), within(Vec3(46, 31, -206), 5.6f, 0.6f));
    flag(Vec3(46, 31, -208.5f), 21.2f, Vec3(2, 0, 0));

    // ba quả cầu thủy tinh, nhún từ quả này sang quả kia
    static const Vec3 TOPS[] = {Vec3(46, 31.4f, -216.2f), Vec3(47.4f, 32.3f, -222), Vec3(45, 33.2f, -227.8f)};
    for (int i = 0; i < 3; i++) {
      bouncer(TOPS[i], 1.5f, i == 0 ? PINK : i == 1 ? CYAN : GREEN);
      step(TOPS[i]);
      coin(TOPS[i] + Vec3(0, 2.2f, 0));
    }
    halo(Vec3(46.8f, 35.2f, -219), 0.25f);
    halo(Vec3(46.1f, 36.2f, -224.8f), -0.35f);
    planet(Vec3(56, 38, -222), 2.2f, Stuff::GLASS, ROSE);
    planet(Vec3(35, 37, -232), 2.4f, Stuff::COPPER);

    // bậc thang kính: giẫm lên là nứt, rồi vỡ thành mảnh
    Builder tileShape;
    const Vec3 slab(2.4f, 0.3f, 2.2f);
    tileShape.box(Vec3(), slab);
    const auto slabMesh = tileShape.build();
    for (int i = 0; i < 6; i++) {
      const Vec3 place(46 + std::sin(i * 1.3f) * 1.8f, 34.0f + i * 0.95f, -233.4f - i * 3.0f);
      auto one = std::make_unique<Crumble>(*scene, *physics, slabMesh, place - Vec3(0, slab.y / 2, 0), slab);
      one->model.color = {206, 236, 255};
      one->model.refraction = 1.12f;
      rim(one->model, slab, rainbow(i / 6.0f), 0.9f);
      Crumble *raw = one.get();
      gadgets.push_back(std::move(one));
      step(place, [raw] { return raw->isWhole(); });
      coin(place);
      if (i % 2)
        lamp(place + Vec3(0, 2, 0), i % 4 == 1 ? GREEN_LIGHT : VIOLET_LIGHT, 9);
    }

    // đảo có trụ đá: đẩy cho đổ thành cầu bắc sang hồ gương
    const float high = 39.4f;
    isle(Vec3(46, high, -255.6f), 9, 9, 18, true);
    crystal(Vec3(42.4f, high, -258.6f), 1.0f, PINK, PINK_LIGHT);
    crystal(Vec3(49.6f, high, -258.6f), 1.0f, CYAN, CYAN_LIGHT);
    flag(Vec3(46, high, -253.4f), 21.8f);
    // hai tấm gương soi vào nhau, thấy mình lặp đi lặp lại
    flatMirror(Vec3(41.8f, high, -255.8f), 3, 2.8f, PI / 2);
    flatMirror(Vec3(50.2f, high, -255.8f), 3, 2.8f, -PI / 2);
    showpiece(Vec3(42.5f, high, -252.6f), 0.7f, LEAF);
    showpiece(Vec3(49.5f, high, -252.6f), 0.7f, RUBY, true);
    flags.back().drop = 26; // cầu trượt phía sau xuống rất thấp
    const Vec3 tall(2.2f, 7.4f, 0.6f);
    pillarHome = Vec3(46, high + tall.y / 2 + 0.03f, -259.0f);
    Loose &post = addLoose(Stuff::STONE, brickMesh, Shape::box(tall), tall, pillarHome, 24);
    post.model.color = {196, 200, 255};
    pillar = post.body;
    physics->addHinge(NO_BODY, pillar, Vec3(46, high + 0.05f, -259.3f), Vec3(1, 0, 0));
    for (const float x : {-1.0f, 1.0f}) { // hai cọc chặn phía sau, để trụ chỉ đổ về trước
      stone.box(Vec3(46 + x, high + 0.8f, -258.52f), Vec3(0.3f, 1.6f, 0.3f));
      solid(Vec3(46 + x, high + 0.8f, -258.52f), Vec3(0.3f, 1.6f, 0.3f));
    }
    step(Vec3(46, high, -257));

    // hồ gương: nước xâm xấp mắt cá, soi cả cực quang
    isle(Vec3(46, high - 0.42f, -271), 11, 11, 19, true);
    for (const float side : {-1.0f, 1.0f}) {
      stone.box(Vec3(46 + side * 5.2f, high - 0.3f, -271), Vec3(0.7f, 0.7f, 11));
      solid(Vec3(46 + side * 5.2f, high - 0.3f, -271), Vec3(0.7f, 0.7f, 11));
    }
    stone.box(Vec3(46, high - 0.32f, -265.85f), Vec3(10, 0.6f, 0.7f));
    solid(Vec3(46, high - 0.32f, -265.85f), Vec3(10, 0.6f, 0.7f));
    pool(Vec3(46, high - 0.12f, -271), 9.8f, 9.8f, 0.4f);
    static const Color LOTUS[] = {PINK, CYAN, GREEN, VIOLET, AMBER};
    for (int i = 0; i < 5; i++) { // hoa đăng thả trên mặt nước
      const Vec3 place(46 + std::sin(i * 1.2566f) * 3.4f, high - 0.05f, -271 + std::cos(i * 1.2566f) * 3.4f);
      Loose &lotus = addLoose(Stuff::GLASS, gemMesh, Shape::sphere(0.3f), Vec3(0.5f, 0.35f, 0.5f), place, 8);
      lotus.model.color = LOTUS[i];
      lotus.model.glow = 1;
      lotus.model.castsShadow = false;
      lamp(place + Vec3(0, 0.8f, 0), lightOf(LOTUS[i]), 7);
      coin(place + Vec3(0, 0.1f, 0));
    }
    step(Vec3(46, high - 0.42f, -270), [this] { return true; });
    planet(Vec3(56.5f, 45, -268), 2.4f, Stuff::CHROME);
    planet(Vec3(35, 44, -276), 2.2f, Stuff::GLASS, AMBERGLASS);

    // cầu trượt vàng: trơn tuột, lao thẳng xuống đích
    slideTop = Vec3(46, high, -276.2f);
    slideBottom = Vec3(46, high - 12, -308);
    const Vec3 way = (slideBottom - slideTop).normalize();
    const Quat tilt = Quat::around(Vec3(1, 0, 0), std::asin(way.y));
    const float length = lengthOf(slideBottom - slideTop);
    const Vec3 up = tilt.rotate(Vec3(0, 1, 0)), centre = (slideTop + slideBottom) * 0.5f - up * 0.2f;
    Builder chute;
    chute.box(Vec3(), Vec3(5, 0.4f, length));
    for (const float side : {-1.0f, 1.0f})
      chute.box(Vec3(side * 2.6f, 0.3f, 0), Vec3(0.3f, 1.0f, length));
    Model &gold = fixed.emplace_back(centre, chute.build());
    dress(gold, Stuff::GOLD);
    gold.gloss = 0.94f;
    gold.orientation = tilt;
    gold.name = "cầu trượt vàng";
    scene->addModel(&gold);
    solid(centre, Vec3(5, 0.4f, length), tilt);
    for (const float side : {-1.0f, 1.0f})
      solid(centre + tilt.rotate(Vec3(side * 2.6f, 0.3f, 0)), Vec3(0.3f, 1.0f, length), tilt);
    for (int i = 0; i < 7; i++) {
      const float t = 0.12f + i * 0.13f;
      coin(blend(slideTop, slideBottom, t) + Vec3(std::sin(i * 1.7f) * 1.5f, 0, 0));
      if (i % 2)
        lamp(blend(slideTop, slideBottom, t) + Vec3(i % 4 == 1 ? -2.2f : 2.2f, 1.6f, 0), lightOf(rainbow(i / 7.0f)), 8);
    }
    halo(blend(slideTop, slideBottom, 0.3f) + Vec3(0, 1.2f, 0));
    halo(blend(slideTop, slideBottom, 0.75f) + Vec3(0, 1.2f, 0));
    step(Vec3(46, high, -276.4f));
    step(slideBottom);

    // đích
    finish = Vec3(46, high - 13, -318);
    isle(finish, 14, 14, 20, true);
    crystal(finish + Vec3(-5.4f, 0, 4.6f), 1.3f, CYAN, CYAN_LIGHT);
    crystal(finish + Vec3(5.4f, 0, 4.6f), 1.3f, PINK, PINK_LIGHT);
    crystal(finish + Vec3(-5.4f, 0, -4.6f), 1.5f, GREEN, GREEN_LIGHT);
    crystal(finish + Vec3(5.4f, 0, -4.6f), 1.5f, VIOLET, VIOLET_LIGHT);
    for (const float x : {-3.6f, 3.6f})
      column(finish + Vec3(x, 0, 0), 5);
    stone.arch(finish + Vec3(-3.6f, 5.6f, 0), finish + Vec3(3.6f, 5.6f, 0), 0.7f, 1.1f, 14);
    stone.tube(finish, 2.2f, 2.0f, 0.25f, 20);
    solid(finish + Vec3(0, 0.12f, 0), Vec3(2.8f, 0.25f, 2.8f));
    finishGem.mesh = gemMesh;
    finishGem.color = {255, 214, 110};
    finishGem.glow = 1.2f;
    finishGem.scale = Vec3(1.2f, 1.2f, 1.2f);
    finishGem.castsShadow = false;
    scene->addModel(&finishGem);
    for (int i = 0; i < 2; i++) {
      finishRings[i].mesh = makeRing(1.5f + i * 0.45f, 0.09f, 36, 6);
      finishRings[i].color = {255, 196, 92};
      finishRings[i].gloss = 0.93f;
      scene->addModel(&finishRings[i]);
    }
    // bộ ba gương ở đích: lồi, phẳng, lõm
    dishMirror(finish + Vec3(-3.1f, 0, -6.2f), 1.25f, 0.5f, 0.25f);
    flatMirror(finish + Vec3(0, 0, -6.5f), 2.2f, 3.2f, 0);
    dishMirror(finish + Vec3(3.1f, 0, -6.2f), 1.25f, -0.4f, -0.25f);
    showpiece(finish + Vec3(-5.8f, 0, 0), 1.0f, SKY);
    showpiece(finish + Vec3(5.8f, 0, 0), 1.0f, ROSE);
    lamp(finish + Vec3(0, 3.4f, 1.6f), Vec3(1, 0.8f, 0.45f), 15);
    scatter(finish + Vec3(0, 0.1f, 4.4f), 8, 2.4f, 10, 55); // lao xuống húc tung đống cầu
    step(finish + Vec3(0, 0, 4));
    step(finish + Vec3(0, 0.25f, 0));
  }

  std::vector<Mover *> seats;
  Mover *wheelSeat = nullptr;

  // biển mây phía dưới và những đảo xa chỉ để ngắm
  void buildScenery() {
    Builder clouds;
    Dice dice(3);
    for (int i = 0; i < 180; i++) {
      const float t = dice.next();
      const Vec3 near = blend(Vec3(0, 0, 10), Vec3(46, 26, -325), t);
      const float wide = dice.between(9, 26);
      clouds.color = shade({255, 255, 255}, dice.between(0.93f, 1));
      clouds.rock(Vec3(near.x + dice.between(-90, 90), near.y - 17 + dice.between(-3, 2), near.z + dice.between(-30, 30)), Vec3(wide, wide * 0.32f, wide * 0.75f), 900 + i, 9);
    }
    Model &sea = fixed.emplace_back(Vec3(), clouds.build(nullptr, true));
    sea.glow = 0.05f;
    sea.castsShadow = false;
    sea.matter = Matter::CLOUD;
    sea.name = "biển mây";
    scene->addModel(&sea);
    for (int i = 0; i < 16; i++) {
      const float t = i / 16.0f, side = i % 2 ? 1.0f : -1.0f;
      const Vec3 near = blend(Vec3(0, 0, 0), Vec3(46, 36, -325), t);
      const Vec3 top = near + Vec3(side * dice.between(24, 52), dice.between(-6, 14), dice.between(-12, 12));
      const float wide = dice.between(5, 13);
      Builder &skin = i > 8 ? stone : grass;
      skin.box(top - Vec3(0, 0.4f, 0), Vec3(wide, 0.8f, wide * 0.8f));
      dark.color = i > 8 ? Color{146, 138, 150} : Color{150, 122, 96};
      dark.tube(top - Vec3(0, 0.8f + wide * 0.9f, 0), 0.4f, wide * 0.44f, wide * 0.9f, 8);
      if (i <= 8)
        for (int k = 0; k < 3; k++)
          tree(top + Vec3(dice.between(-0.3f, 0.3f) * wide, 0, dice.between(-0.25f, 0.25f) * wide), dice.between(1, 1.8f), 70 + i * 3 + k);
      else
        column(top, dice.between(2, 5));
    }
  }

  void buildLights() {
    // đèn lồng giấy trôi lên trời từ lúc chiều xuống
    Builder paper;
    paper.color = {255, 150, 60};
    paper.box(Vec3(), Vec3(0.6f, 0.75f, 0.6f));
    paper.color = {120, 50, 30};
    paper.box(Vec3(0, 0.4f, 0), Vec3(0.68f, 0.07f, 0.68f));
    paper.box(Vec3(0, -0.4f, 0), Vec3(0.68f, 0.07f, 0.68f));
    const auto lantern = paper.build();
    for (int i = 0; i < 44; i++) {
      Model &one = lanterns.emplace_back(Vec3(), lantern);
      one.glow = 0.9f;
      one.castsShadow = one.visible = false;
      one.name = "đèn lồng";
      scene->addModel(&one);
    }
    for (Firework &one : fireworks) {
      Particles::Settings &look = one.sparks.settings;
      look.life = {0.9f, 1.9f};
      look.spread = 3.15f;
      look.gravity = Vec3(0, -3.2f, 0);
      look.drag = 1.1f;
      look.sizeStart = 0.12f;
      look.sizeEnd = 0.04f;
      look.glow = 1.4f;
      look.additive = true;
      look.limit = 200;
      scene->addParticles(&one.sparks);
      scene->addLight(&one.light);
    }
    // cực quang: mấy đám hạt thật to, thật mờ, cộng ánh sáng lên trời
    for (size_t i = 0; i < aurora.size(); i++) {
      aurora[i] = Particles({}, static_cast<uint32_t>(i) + 40);
      Particles::Settings &look = aurora[i].settings;
      look.life = {5, 8};
      look.speed = {0.6f, 2.2f};
      look.spread = 0.2f;
      look.area = 7;
      look.sizeStart = 7;
      look.sizeEnd = 13;
      look.alphaStart = 0.3f;
      look.fadeIn = 0.45f;
      look.glow = 1;
      look.additive = true;
      look.limit = 40;
      scene->addParticles(&aurora[i]);
    }
    trail.settings.life = {0.35f, 0.7f};
    trail.settings.speed = {0, 0.4f};
    trail.settings.spread = 3.15f;
    trail.settings.area = 0.22f;
    trail.settings.sizeStart = 0.15f;
    trail.settings.sizeEnd = 0.02f;
    trail.settings.alphaStart = 0.75f;
    trail.settings.glow = 1.2f;
    trail.settings.additive = true;
    motes.settings.life = {3, 6};
    motes.settings.speed = {0.1f, 0.6f};
    motes.settings.spread = 3.15f;
    motes.settings.area = 9;
    motes.settings.sizeStart = motes.settings.sizeEnd = 0.05f;
    motes.settings.fadeIn = 0.3f;
    motes.settings.glow = 1;
    motes.settings.additive = true;
    motes.settings.limit = 200;
    scene->addParticles(&trail);
    scene->addParticles(&motes);
  }

  void buildCourse() {
    ground = std::make_shared<const std::vector<Texture>>(1, paintGround({140, 204, 96}, 4));
    stoneSet = std::make_shared<const std::vector<Texture>>(1, paintBricks({218, 204, 182}, 6));
    planks = std::make_shared<const std::vector<Texture>>(1, paintPlanks({206, 158, 104}, 3));
    stripes = std::make_shared<const std::vector<Texture>>(1, paintStripes({232, 66, 58}, {250, 244, 232}));
    grass.tile = 3;
    stone.tile = 3;
    Builder shape;
    shape.tube(Vec3(), 0.34f, 0.34f, 0.09f, 14, Quat::around(Vec3(1, 0, 0), PI / 2));
    coinMesh = shape.build();
    gemMesh = makeCrystal(0.42f, 1.9f);
    ballMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 22));
    smallBall = std::make_shared<Mesh>(Mesh::createSphere(1, 14)); // cầu nhỏ thì ít mặt cho nhẹ
    plainMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    crateMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    crateMesh->textures = planks;
    brickMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    brickMesh->textures = onePicture(paintGround({226, 210, 190}, 12));
    waterMesh = makeWater(10, 26, 5, 0.035f);
    haloMesh = makeRing(1.35f, 0.075f, 28, 5);
    Builder base;
    base.tube(Vec3(), 0.75f, 0.68f, 0.14f, 14);
    base.tube(Vec3(0, 0.14f, 0), 0.4f, 0.34f, 0.66f, 14);
    base.tube(Vec3(0, 0.8f, 0), 0.42f, 0.62f, 0.2f, 14);
    pedestalMesh = base.build();
    buildMorning();
    buildEvening();
    buildDusk();
    buildNight();
    buildScenery();
    buildLights();
    foliage.smooth = true;
    foliage.textures = onePicture(paintLeaves());
    Model &leaves = fixed.emplace_back(Vec3(), std::make_shared<Mesh>(std::move(foliage)));
    leaves.matter = Matter::PLANT;
    leaves.glow = 0.1f; // lá mỏng, nắng phía sau vẫn làm nó sáng lên
    leaves.name = "tán lá";
    scene->addModel(&leaves);
    for (const auto &[builder, pictures, name] : {std::tuple(&grass, ground, "cỏ"), std::tuple(&stone, stoneSet, "đá"), std::tuple(&dark, Pictures(), "đất đá")}) {
      Model &model = fixed.emplace_back(Vec3(), builder->build(pictures));
      model.name = name;
      scene->addModel(&model);
    }
  }

  // ---------------------------- chơi ----------------------------

  void say(const std::string &text, float seconds = 2.4f) {
    notice = text;
    noticeLeft = seconds;
  }

  void sendHome() {
    const Flag &home = flags[flagNow];
    walk = shove = Vec3();
    stun = slide = 0;
    usedSecond = false;
    const Vec3 next = route[(std::min)(home.step + 1, route.size() - 1)].place() - home.place;
    player->teleport(home.place + Vec3(next.x, 0, next.z).normalize() * 1.3f + Vec3(0, 0.1f, 0)); // đứng trước cột cờ
    rig.yaw = std::atan2(-next.x, -next.z);
    rig.pitch = -0.2f;
    rig.cut();
    facing = rig.yaw;
    robotStep = home.step;
  }

  void beginRace() {
    state = State::PLAY;
    raceTime = 0;
    falls = coinsTaken = 0;
    flagNow = 0;
    newBest = false;
    for (Coin &one : coins) {
      one.taken = false;
      one.model.visible = true;
    }
    for (Flag &one : flags) {
      one.gem.color = {120, 126, 134};
      one.gem.glow = 0;
      one.light.setIntensity(0);
    }
    light(flags[0]);
    for (Loose &one : loose) { // dựng lại tường gạch, trụ đá, xếp cầu về chỗ cũ
      physics->setPosition(one.body, one.home, one.turn);
      physics->setVelocity(one.body, Vec3());
    }
    slide = 0;
    sendHome();
    say("Chặng 1: Đồi Sáng");
  }

  void light(Flag &one) {
    one.gem.color = {90, 255, 150};
    one.gem.glow = 0.9f;
    one.light.setIntensity(0.9f);
  }

  void updateFlags() {
    for (size_t i = flagNow + 1; i < flags.size(); i++) {
      const Vec3 d = player->getPosition() - flags[i].place;
      if (d.x * d.x + d.z * d.z > 7.5f || std::abs(d.y) > 2)
        continue;
      flagNow = i;
      light(flags[i]);
      engine->audio.play(flagSound, {.volume = 0.7f});
      sparkle.position = flags[i].gem.position;
      sparkle.burst(40);
      for (int k = 0; k < 3; k++)
        firework(flags[i].gem.position + Vec3((k - 1) * 3.0f, 2.5f + k % 2 * 1.5f, 0), rainbow(k / 3.0f + i * 0.2f));
      static const char *NAMES[] = {"", "Chặng 2: Tàn Tích Chiều", "Dốc đá lăn", "Chặng 3: Đêm Pha Lê", "Cầu kính", "Đẩy trụ đá làm cầu"};
      say(NAMES[(std::min)(i, size_t{5})]);
    }
  }

  void updateCoins() {
    for (size_t i = 0; i < coins.size(); i++) {
      Coin &one = coins[i];
      if (one.taken || !isNear(one.model.position, 45))
        continue;
      one.model.orientation = Quat::around(Vec3(0, 1, 0), clock * 3 + i * 0.4f);
      const Vec3 d = player->getPosition() + Vec3(0, 0.95f, 0) - one.model.position;
      if (state != State::PLAY || lengthOf(Vec3(d.x, d.y * 0.7f, d.z)) > 0.95f)
        continue;
      one.taken = true;
      one.model.visible = false;
      coinsTaken++;
      engine->audio.play(coinSound, {.volume = 0.5f, .pitch = 1 + (coinsTaken % 5) * 0.06f});
      sparkle.position = one.model.position;
      sparkle.burst(10);
    }
  }

  // máy tự chơi: đi tới điểm kế, thấy mép thì nhảy, chưa với tới thì nhảy lần hai
  void drive(Vec3 &wanted, bool &jump) {
    const Vec3 feet = player->getPosition();
    const Step &next = route[robotStep];
    const Vec3 target = next.place(), way = target - feet;
    const float far = std::sqrt(way.x * way.x + way.z * way.z);
    const bool grounded = player->isOnGround();
    if (grounded && far < 0.75f && std::abs(way.y) < 0.8f) {
      if (robotStep + 1 < route.size())
        robotStep++;
      return;
    }
    const Vec3 forward = Vec3(way.x, 0, way.z).normalize();
    if (grounded && robotStep > 0 && next.ready && !next.ready() && !robotLeaving) {
      // đứng chờ: nếu đang trên bệ thì giữ giữa bệ
      const Vec3 hold = route[robotStep - 1].place() - feet;
      if (hold.x * hold.x + hold.z * hold.z > 0.09f && std::abs(hold.y) < 1.5f)
        wanted = Vec3(hold.x, 0, hold.z) * 2.5f;
      return;
    }
    robotLeaving = true;
    wanted = forward * (std::min)(RUN, far * 7);
    const Vec3 ahead = feet + forward * 0.55f + Vec3(0, 0.4f, 0);
    const auto under = physics->castRay(ahead, Vec3(0, -1, 0), 1.3f, player->getBody());
    if (grounded) {
      bool dodge = false;
      for (const auto &gadget : gadgets)
        if (gadget->canJumpOver())
          for (float soon = 0.16f; soon < 0.3f; soon += 0.03f)
            dodge = dodge || gadget->touch(clock + soon, feet + wanted * soon);
      jump = dodge || (!under && far > 0.9f) || (way.y > 0.55f && far < 2.4f);
    } else if (player->isSwimming()) {
      jump = far < 2.0f || std::abs(player->getVelocity().z) + std::abs(player->getVelocity().x) < 0.6f; // tới bờ thì bật lên
    } else if (!usedSecond && airTime > 0.2f) {
      const float rise = player->getVelocity().y;
      // còn rơi được bao lâu nữa thì ngang tầm đích, và trong lúc đó bay được bao xa
      const float drop = feet.y - target.y, left = rise * rise + 2 * GRAVITY * drop;
      const float air = left > 0 ? (rise + std::sqrt(left)) / GRAVITY : 0;
      jump = rise < 1.5f && far > 1.0f && air * RUN < far + 0.3f;
    }
    if (grounded && jump)
      robotLeaving = false;
  }

  void movePlayer(float seconds) {
    const Input &input = engine->input;
    const Actions &actions = engine->actions;
    const bool control = state == State::PLAY && stun <= 0 && !returning;
    const auto axis = [&](Key positive, Key negative) { return static_cast<float>(input.isDown(positive) - input.isDown(negative)); };
    const float mouse = std::abs(static_cast<float>(input.getMouseX())) + std::abs(axis(Key::Right, Key::Left));
    quietMouse = mouse > 0 ? 0 : quietMouse + seconds;
    rig.turn(-axis(Key::Right, Key::Left) * 0.035f - input.getMouseX() * 0.003f, axis(Key::Up, Key::Down) * 0.025f - input.getMouseY() * 0.003f);
    rig.pitch = std::clamp(rig.pitch, -1.1f, 0.35f);

    const Vec3 forward(-std::sin(rig.yaw), 0, -std::cos(rig.yaw)), right(std::cos(rig.yaw), 0, -std::sin(rig.yaw));
    Vec3 wanted;
    bool jumpPressed = false, jumpHeld = false;
    if (control && robot) {
      drive(wanted, jumpPressed);
      jumpHeld = true;
    } else if (control) {
      wanted = (forward * actions.axis("tới trước", "lùi lại") + right * actions.axis("sang phải", "sang trái")).normalize() * RUN;
      jumpPressed = actions.wasPressed("nhảy");
      jumpHeld = actions.isDown("nhảy");
      // không đụng tới chuột thì camera tự xoay dần theo hướng chạy
      if (quietMouse > 1.2f && lengthOf(wanted) > 1) {
        const float turn = std::remainder(std::atan2(-wanted.x, -wanted.z) - rig.yaw, 2 * PI);
        if (std::abs(turn) < 2.2f)
          rig.turn(turn * seconds * 1.1f, 0);
      }
    }
    if (robot && lengthOf(wanted) > 1)
      rig.turn(std::remainder(std::atan2(-wanted.x, -wanted.z) - rig.yaw, 2 * PI) * seconds * 2, 0);

    const bool grounded = player->isOnGround();
    walk = walk + (wanted - walk) * (std::min)(1.0f, seconds * (grounded ? 14 : 7));
    shove = shove * (std::max)(0.0f, 1 - seconds * (grounded ? 5 : 1.6f));
    stun = (std::max)(0.0f, stun - seconds);

    // bấm sớm một chút hay vừa hụt khỏi mép vẫn tính là nhảy
    sinceJumpKey = jumpPressed ? 0 : sinceJumpKey + seconds;
    float jump = 0;
    if (sinceJumpKey < 0.12f && control) {
      if (airTime < 0.1f && !holding) {
        jump = JUMP;
        player->launch(JUMP);
        holding = true;
        airTime = 0.1f;
        engine->audio.play(jumpSound, {.volume = 0.35f});
      } else if (!usedSecond && airTime >= 0.1f && jumpPressed) {
        usedSecond = true;
        holding = true;
        flip = 1;
        player->launch(SECOND_JUMP);
        dust.position = player->getPosition();
        dust.burst(12);
        engine->audio.play(flipSound, {.volume = 0.4f});
      }
      if (jump > 0 || flip == 1)
        sinceJumpKey = 9;
    }
    const float rise = player->getVelocity().y - player->getGroundVelocity().y;
    if (holding && !jumpHeld && rise > 3 && !grounded) { // nhả sớm thì nhảy thấp
      player->launch(rise * 0.5f);
      holding = false;
    }
    const bool swimming = player->isSwimming();
    if (swimming) { // dưới nước thì nhảy lúc nào cũng được
      airTime = 0;
      usedSecond = holding = false;
    }
    player->move(walk + shove + (slide > 0 ? (slideBottom - slideTop).normalize() * slide : Vec3()), swimming && jumpHeld && !robot ? 1.0f : 0.0f, seconds);

    const bool now = player->isOnGround();
    if (now && airTime > 0.25f) {
      dust.position = player->getPosition() + Vec3(0, 0.1f, 0);
      dust.burst(8);
      engine->audio.play(landSound, {.volume = (std::min)(0.4f, airTime * 0.35f)});
      landed = 1;
    }
    if (now) {
      airTime = 0;
      usedSecond = holding = false;
      robotLeaving = robotLeaving && lengthOf(wanted) > 0.1f;
    } else {
      airTime += seconds;
    }
  }

  void meetGadgets(float seconds) {
    const Vec3 feet = player->getPosition();
    if (stun <= 0 && state == State::PLAY && !returning)
      for (const auto &gadget : gadgets)
        if (const Knock knock = gadget->touch(clock, feet)) {
          shove = Vec3(knock->x, 0, knock->z);
          player->launch(knock->y);
          stun = 0.55f;
          usedSecond = false;
          airTime = 0.2f;
          rig.shake(0.5f);
          engine->audio.play(hitSound, {.volume = 0.8f});
          sparkle.position = feet + Vec3(0, 1, 0);
          sparkle.burst(24);
          break;
        }
    for (Spring &spring : springs) {
      const Vec3 d = feet - spring.top;
      spring.kick = (std::max)(0.0f, spring.kick - seconds * 3);
      const float low = spring.ball ? -0.75f : -0.2f;
      if (state != State::TITLE && d.x * d.x + d.z * d.z < spring.radius * spring.radius && d.y > low && d.y < 0.5f && player->getVelocity().y < 1) {
        player->launch(spring.power);
        spring.kick = 1;
        usedSecond = false;
        airTime = 0.2f;
        holding = false;
        engine->audio.play(springSound, {.volume = 0.7f, .pitch = spring.ball ? 1.5f : 1.0f});
        dust.position = spring.top;
        dust.burst(14);
        if (spring.ball)
          firework(spring.top + Vec3(0, 0.3f, 0), rainbow(clock * 0.3f), 0.5f);
        if (robot) { // tới nơi rồi, bay tiếp sang điểm kế
          const Vec3 goal = route[robotStep].place() - spring.top;
          if (lengthOf(goal) < 1 && robotStep + 1 < route.size())
            robotStep++;
          robotLeaving = true;
        }
      }
      const float wobble = 1 + (spring.ball ? 0.16f : 1.4f) * spring.kick * std::sin(spring.kick * 9);
      if (spring.ball)
        spring.model->scale = Vec3(1.5f, 1.5f, 1.5f) * wobble;
      else
        spring.model->scale = Vec3(1, (std::max)(0.4f, wobble), 1);
    }
    for (Halo &one : halos) {
      one.rest = (std::max)(0.0f, one.rest - seconds * 0.5f);
      const Vec3 d = feet + Vec3(0, 0.9f, 0) - one.ring.position;
      if (state != State::PLAY || one.rest > 0 || lengthOf(d) > 1.5f)
        continue;
      one.rest = 1;
      usedSecond = false; // được nhảy thêm một lần nữa
      firework(one.ring.position, rainbow(one.hue + clock * 0.1f), 0.8f);
      engine->audio.play(flagSound, {.volume = 0.45f, .pitch = 1.5f});
    }
  }

  // đồ rời và mảnh vỡ: tiếng va, nước bắn, rơi mất thì trả về chỗ cũ
  void updateLoose(float seconds) {
    // Cả sân cầu va nhau liên tục, để kêu hết thì át mất nhạc. Nên chỉ kêu cú mạnh nhất, rồi nghỉ một lúc.
    untilClink -= seconds;
    for (const PhysicsWorld::Contact &contact : physics->getContacts()) {
      if (contact.speed < 2.5f || untilClink > 0)
        break; // xếp sẵn từ mạnh tới nhẹ
      const auto a = looseOf.find(contact.a), b = looseOf.find(contact.b);
      if (a == looseOf.end() && b == looseOf.end())
        continue;
      const Stuff stuff = a != looseOf.end() ? a->second->stuff : b->second->stuff;
      const auto &sound = stuff == Stuff::GLASS ? glassSound : stuff == Stuff::WOOD || stuff == Stuff::STONE ? woodSound : metalSound;
      clinks++;
      const bool ringing = sound == metalSound || sound == glassSound; // hai tiếng này ngân, tai nghe to hơn
      untilClink = ringing ? 0.3f : 0.12f;
      engine->audio.playAt(sound, contact.point, {std::clamp(contact.speed / 14, 0.1f, 0.6f) * (ringing ? 0.3f : 0.7f), 0.85f + 0.06f * (clinks % 5), false, 4, 22});
      if (contact.speed > 5 && sound == metalSound) {
        sparkle.position = contact.point;
        sparkle.burst(6);
      }
    }
    for (Loose &one : loose) {
      const Vec3 &place = one.model.position;
      if (const bool far = !isNear(one.home, 60) && !isNear(place, 60); far || one.resting) {
        if (one.resting != far || (far && physics->isAwake(one.body)))
          physics->setAwake(one.body, !far);
        one.resting = far;
        if (far)
          continue;
      }
      if (place.y < one.home.y - 14) {
        physics->setPosition(one.body, one.home + Vec3(0, 0.4f, 0), one.turn);
        physics->setVelocity(one.body, Vec3());
      }
      const bool wet = physics->getWaterDepth(place) > 0;
      if (wet && !one.wet && lengthOf(physics->getVelocity(one.body)) > 2.5f) {
        splash.position = place;
        splash.burst(10);
      }
      one.wet = wet;
    }
    for (const auto &gadget : gadgets)
      if (const auto *tile = dynamic_cast<const Crumble *>(gadget.get()); tile && tile->justFell)
        shatter(*tile);
    for (Shard &shard : shards)
      shard.left -= seconds;
    while (!shards.empty() && shards.front().left <= 0) {
      scene->removeModel(&shards.front().model);
      physics->remove(shards.front().body);
      shards.pop_front();
    }
    // nước trôi nhẹ. Lưới lặp sau mỗi 5 mét nên chỉ cần lắc quanh chỗ cũ
    for (size_t i = 0; i < waters.size(); i++)
      if (isNear(waters[i]->position, 40))
        waters[i]->position.y = waterLevel[i] + 0.02f * std::sin(clock * 1.7f + i);

    const bool swimming = player->isSwimming();
    if (swimming != swam) {
      swam = swimming;
      splash.position = player->getPosition() + Vec3(0, 1.4f, 0);
      splash.burst(swimming ? 40 : 16);
      engine->audio.play(splashSound, {.volume = swimming ? 0.6f : 0.3f});
    }
    splash.update(seconds);
  }
  std::vector<float> waterLevel;

  // đang trên cầu trượt vàng thì tuột xuống càng lúc càng nhanh
  void updateSlide(float seconds) {
    const Vec3 feet = player->getPosition();
    const bool on = feet.z < slideTop.z - 0.4f && feet.z > slideBottom.z - 1 && std::abs(feet.x - slideTop.x) < 2.6f && feet.y < slideTop.y + 0.6f;
    if (on && player->isOnGround())
      slide = (std::min)(15.0f, slide + seconds * 11);
    else if (!on)
      slide = (std::max)(0.0f, slide - seconds * 14);
    if (slide > 5 && on) {
      sparkle.position = feet + Vec3(0, 0.1f, 0);
      sparkle.direction = Vec3(0, 0.6f, 1);
      sparkle.burst(1);
    }
  }

  void updateFall(float seconds) {
    if (!returning && state == State::PLAY && player->getPosition().y < flags[flagNow].place.y - flags[flagNow].drop) {
      returning = true;
      falls++;
      if (robot)
        Log::info("Máy rơi lúc đi tới chặng " + std::to_string(robotStep) + ", giây " + std::to_string(static_cast<int>(raceTime)));
      engine->audio.play(fallSound, {.volume = 0.6f});
    }
    if (returning) {
      black = (std::min)(1.0f, black + seconds * 3.2f);
      if (black >= 1) {
        returning = false;
        sendHome();
      }
    } else {
      black = (std::max)(0.0f, black - seconds * 2.2f);
    }
  }

  void win() {
    state = State::DONE;
    knight->play("Cheer", 0.3f);
    engine->audio.play(winSound, {.volume = 0.9f, .priority = 1});
    newBest = !robot && (bestTime <= 0 || raceTime < bestTime);
    if (newBest)
      bestTime = raceTime;
    if (!robot) {
      bestCoins = (std::max)(bestCoins, coinsTaken);
      Data save;
      save["thời gian"] = bestTime;
      save["xu"] = bestCoins;
      try {
        saveData(savePath("ky-luc.json"), save);
      } catch (const std::exception &error) {
        Log::warn(std::string("Không lưu được kỷ lục: ") + error.what());
      }
    }
    Log::info("Tới đích: " + clockText(raceTime) + ", " + std::to_string(coinsTaken) + "/" + std::to_string(coins.size()) + " xu, rơi " + std::to_string(falls) + " lần");
  }

  void dressKnight(float seconds) {
    const Vec3 speed = player->getVelocity() - player->getGroundVelocity();
    const float pace = std::sqrt(speed.x * speed.x + speed.z * speed.z);
    if (lengthOf(walk) > 1 && stun <= 0) {
      const float turn = std::remainder(std::atan2(-walk.x, -walk.z) - facing, 2 * PI);
      facing += turn * (std::min)(1.0f, seconds * 13);
    }
    if (state == State::DONE)
      knight->play("Cheer", 0.3f);
    else if (stun > 0)
      knight->play("Hit_A", 0.08f, false);
    else if (slide > 4)
      knight->play("Sit_Floor_Idle", 0.15f);
    else if (player->isSwimming())
      knight->play("Walking_B", 0.25f, true, 0.8f);
    else if (airTime > 0.1f)
      knight->play("Jump_Idle", 0.12f);
    else
      knight->playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, pace, 0.12f);
    flip = (std::max)(0.0f, flip - seconds * 2.4f);
    landed = (std::max)(0.0f, landed - seconds * 6);
    const Quat yaw = Quat::around(Vec3(0, 1, 0), facing + PI);
    const Quat roll = yaw * Quat::around(Vec3(1, 0, 0), (1 - smoothStep(1 - flip)) * -2 * PI); // lộn một vòng quanh bụng
    const Vec3 belly(0, 0.85f, 0);
    knight->orientation = roll;
    knight->position = player->getPosition() + belly - roll.rotate(belly);
    knight->setVisible(rig.getShownDistance() > 0.9f);
    knight->update(seconds);
    if (knight->passedMark("chân") && player->isOnGround() && pace > 1)
      engine->audio.play(landSound, {.volume = 0.12f, .pitch = 1.5f});
    // bóng tròn ngay dưới chân, để biết mình sắp đáp xuống đâu
    const auto below = physics->castRay(player->getPosition() + Vec3(0, 0.3f, 0), Vec3(0, -1, 0), 14, player->getBody());
    blob.alpha = below ? std::clamp(0.85f - below->distance * 0.03f, 0.3f, 0.85f) * (airTime > 0.05f) : 0;
    if (below)
      blob.put(below->point, Vec3(0, 1, 0), 1.0f, 0, 0.8f);
  }

  // Đường dài hơn ba trăm mét. Thứ ở xa thì để yên, vì vật nào nhúc nhích là phải gửi lại cho card.
  bool isNear(const Vec3 &place, float reach = 62) const {
    const Vec3 d = place - camera.pos;
    return d.x * d.x + d.z * d.z < reach * reach;
  }

  // những thứ chỉ để ngắm: cầu lơ lửng, vòng sáng, đèn lồng, đèn quét, pháo hoa, cực quang
  void updateShow(float seconds) {
    const float night = smoothStep((hour - 18.4f) / 1.6f), dusk = smoothStep((hour - 16) / 1.2f);
    for (size_t i = 0; i < floaters.size(); i++) {
      auto &[model, home, pace] = floaters[i];
      if (!isNear(home))
        continue;
      model->position = home + Vec3(0, (pace == 0 ? 0.08f : 0.45f) * std::sin(clock * 0.8f + home.z), 0);
      if (pace == 0)
        model->orientation = Quat::around(Vec3(0, 1, 0), clock * 0.7f + home.z);
      if (pace < 0)
        model->orientation = Quat::around(Vec3(0, 1, 0), clock * 0.5f + home.z) * Quat::around(Vec3(1, 0, 0), 1.15f + 0.25f * std::sin(clock * 0.6f + home.x));
    }
    for (Orbiter &one : orbiters) {
      if (!isNear(one.center))
        continue;
      const float angle = clock * 1.3f + one.phase;
      one.orb.position = one.center + Vec3(std::sin(angle) * one.reach, std::sin(angle * 1.7f) * one.reach * 0.45f, std::cos(angle) * one.reach);
      lamps[one.lamp].setPosition(one.orb.position);
    }
    for (Bulb &one : bulbs) {
      if (!isNear(one.anchor))
        continue;
      const Quat sway = Quat::around(Vec3(1, 0, 0), 0.05f * std::sin(clock * 1.4f + one.phase)) * Quat::around(Vec3(0, 0, 1), 0.06f * std::sin(clock * 1.1f + one.phase * 2));
      one.bulb.position = one.anchor + sway.rotate(Vec3(0, -one.drop - 0.12f, 0));
      lamps[one.lamp].setPosition(one.bulb.position - Vec3(0, 0.1f, 0));
    }
    for (Halo &one : halos) {
      if (!isNear(one.ring.position))
        continue;
      one.ring.color = rainbow(one.hue + clock * 0.1f, 0.05f);
      one.ring.glow = 0.25f + 0.85f * (1 - one.rest);
      const float size = 1 + 0.05f * std::sin(clock * 3 + one.hue * 20) + one.rest * 0.4f;
      one.ring.scale = Vec3(size, size, size);
    }
    for (size_t i = 0; i < lanterns.size(); i++) {
      const float lane = i * 0.618f - std::floor(i * 0.618f), rise = std::fmod(clock * 0.028f + i * 0.271f, 1.0f);
      const Vec3 along = blend(Vec3(0, 4, -86), Vec3(46, 28, -322), static_cast<float>(i) / lanterns.size());
      lanterns[i].visible = dusk > 0.05f;
      if (!isNear(along, 75))
        continue;
      lanterns[i].glow = 0.9f * dusk;
      lanterns[i].position = along + Vec3((lane - 0.5f) * 58 + std::sin(clock * 0.3f + i) * 1.5f, -14 + rise * 44, std::sin(i * 2.4f) * 14);
      lanterns[i].orientation = Quat::around(Vec3(0, 1, 0), clock * 0.3f + i) * Quat::around(Vec3(1, 0, 0), 0.12f * std::sin(clock + i));
    }
    for (Torch &one : torches) {
      one.fire.emitting = dusk > 0.1f;
      one.fire.update(seconds);
      PointLight &light = lamps[one.lamp];
      light.setIntensity(light.getIntensity() * (0.9f + 0.12f * std::sin(clock * 17 + one.lamp) + 0.08f * std::sin(clock * 31)));
    }
    for (size_t i = 0; i < beams.size(); i++) {
      const float angle = clock * 0.9f + i * PI / 2;
      const Vec3 aim = Vec3(std::sin(angle), -1.15f - 0.3f * std::sin(clock * 0.7f + i), std::cos(angle)).normalize();
      beams[i].setAim(aim);
      beams[i].setPosition(mirrorBall->position - Vec3(0, 1.3f, 0)); // quả cầu nhấp nhô thì đèn đi theo, kẻo chui vào trong nó
      beams[i].setIntensity(night * 3.2f);
      const Vec3 up = aim * -1, side = (Vec3(0, 1, 0) * up).normalize();
      shafts[i].visible = night > 0.05f;
      shafts[i].glow = night * 1.3f;
      shafts[i].position = beams[i].getPosition();
      shafts[i].orientation = Quat::fromAxes(side, up, side * up);
    }
    // gần tới đích thì pháo hoa nổ sẵn trên trời mà đón
    untilFirework -= seconds;
    if (untilFirework < 0 && (state == State::DONE || (night > 0.5f && flagNow >= 3))) {
      untilFirework = state == State::DONE ? 0.45f : 1.3f;
      const float spin = clock * 7.3f;
      firework(finish + Vec3(std::sin(spin) * 15, 9 + 5 * std::sin(spin * 1.7f), -6 + std::cos(spin * 1.3f) * 10), rainbow(spin * 0.21f), 1.5f);
    }
    for (Firework &one : fireworks) {
      one.flash = (std::max)(0.0f, one.flash - seconds * 1.4f);
      one.light.setIntensity(one.flash * one.flash * 2.2f);
      one.sparks.update(seconds);
    }
    for (size_t i = 0; i < aurora.size(); i++) {
      static const Color CURTAIN[] = {{40, 255, 150}, {60, 220, 255}, {120, 110, 255}, {255, 80, 200}, {60, 255, 190}};
      const float t = i / 4.0f - 0.5f;
      aurora[i].settings.colorStart = CURTAIN[i];
      aurora[i].settings.colorEnd = CURTAIN[(i + 1) % 5];
      aurora[i].settings.rate = night * 3.2f;
      aurora[i].position = camera.pos + camera.getForward() * 84 + camera.getRight() * (t * 125 + 14 * std::sin(clock * 0.11f + i)) + Vec3(0, 34 + 6 * std::sin(clock * 0.17f + i * 1.7f), 0);
      aurora[i].update(seconds);
    }
    // nhân vật kéo theo một vệt màu, chạy càng nhanh càng dày
    const float pace = state == State::PLAY && !returning ? lengthOf(player->getVelocity()) : 0;
    trail.settings.colorStart = rainbow(clock * 0.35f);
    trail.settings.colorEnd = rainbow(clock * 0.35f + 0.2f);
    trail.settings.rate = pace > 2 ? 24 + pace * (airTime > 0.1f ? 7 : 3.5f) : 0;
    trail.position = player->getPosition() + Vec3(0, 0.55f, 0);
    trail.update(seconds);
    motes.settings.colorStart = night > 0.5f ? rainbow(0.5f + 0.25f * std::sin(clock * 0.4f)) : dusk > 0.5f ? Color{255, 150, 60} : Color{255, 244, 190};
    motes.settings.colorEnd = motes.settings.colorStart;
    motes.settings.rate = 16 + dusk * 14;
    motes.position = player->getPosition() + Vec3(0, 2, 0);
    motes.update(seconds);
  }

  void setTime(float seconds) {
    // trời đi dần theo quãng đường: từ cờ này sang cờ kế
    float goal = flags[flagNow].hour;
    if (state != State::TITLE && flagNow + 1 < flags.size()) {
      const Vec3 a = flags[flagNow].place, b = flags[flagNow + 1].place, way = b - a;
      const float along = std::clamp(Vec3::multi(player->getPosition() - a, way) / Vec3::multi(way, way), 0.0f, 1.0f);
      goal += (flags[flagNow + 1].hour - goal) * along;
    }
    hour = goal > hour ? (std::min)(goal, hour + seconds * 1.2f) : (std::max)(goal, hour - seconds * 6);
    setTimeOfDay(engine->render, hour);
    // đêm thật thì chẳng thấy đường mà nhảy, nên cho trăng và trời sáng thêm
    const float night = smoothStep((hour - 17.0f) / 1.4f);
    FragmentShader &shader = engine->render.getShader();
    shader.getDistantLight().setIntensity(1 + night * 2.2f);
    // Mặt trời luôn ở phía trước mặt người chạy, để thấy nó, thấy nắng xuyên qua thủy tinh và tán lá. Chặng dốc đá
    // chạy sang phải thì nó cũng dời sang và lặn dần, sau đó trăng lên thế chỗ.
    const bool moonlit = hour > 18.5f;
    const float aside = moonlit ? -0.3f : 0.42f + 0.95f * smoothStep((hour - 16.2f) / 1.2f);
    const float high = moonlit ? 0.27f : 0.24f - 0.2f * smoothStep((hour - 15.6f) / 2.9f);
    const auto heading = [&](float height) { return Vec3(std::sin(aside) * std::cos(height), std::sin(height), -std::cos(aside) * std::cos(height)); };
    shader.getDistantLight().setDir(heading(0.52f)); // nắng rọi từ cao hơn chỗ nhìn thấy, không thì bóng dài quá
    Sky sky = engine->render.getSky(); // trời đêm tím xanh chứ không đen, để cầu kim loại còn có cái mà soi
    sky.horizon = mixColor(sky.horizon, {78, 54, 146}, night * 0.7f);
    sky.zenith = mixColor(sky.zenith, {14, 20, 70}, night * 0.7f);
    sky.toSun = heading(high) * (moonlit ? -1.0f : 1.0f);
    sky.sunColor = mixColor({255, 240, 186}, {255, 178, 96}, smoothStep((hour - 15.6f) / 2));
    engine->render.setSky(sky);
    const float lift = 1 + night * 0.9f;
    shader.setAmbientLight(AmbientLight(shader.ambient(Vec3(0, 1, 0)) * lift, shader.ambient(Vec3(0, -1, 0)) * lift));
    for (size_t i = 0; i < lamps.size(); i++)
      lamps[i].setIntensity(isNear(lamps[i].getPosition(), 80) ? (std::max)(night, lampDay[i]) * (0.95f + 0.12f * std::sin(clock * 2 + i)) : 0); // xa quá thì tắt cho nhẹ
  }

public:
  void start(Engine &engine) override {
    this->engine = &engine;
    scene = &engine.render.getScene();
    robot = engine.option("--may").has_value();
    Actions &actions = engine.actions;
    actions.add("tới trước", {Key::W});
    actions.add("lùi lại", {Key::S});
    actions.add("sang trái", {Key::A});
    actions.add("sang phải", {Key::D});
    actions.add("nhảy", {Key::Space});
    actions.add("tạm dừng", {Key::P});
    actions.add("chơi lại từ đầu", {Key::R});
    engine.shortcuts = {{"Chuột, mũi tên", "nhìn quanh"}, {"Lăn chuột", "lùi xa, lại gần"}};
    small = engine.assets.font("tahoma.ttf", 10);
    middle = engine.assets.font("tahomabd.ttf", 12);
    large = engine.assets.font("tahomabd.ttf", 22);
    big = engine.assets.font("tahomabd.ttf", 30);
    song = std::async(std::launch::async, composeSong);
    jumpSound = soundOf(Synth::PLUCK, 0.3f, 62);
    flipSound = soundOf(Synth::WIND, 0.35f, 84);
    landSound = soundOf(Synth::HIT, 0.2f, 40);
    hitSound = soundOf(Synth::BOOM, 0.6f, 40);
    fallSound = soundOf(Synth::WIND, 1.0f, 50, 0.2f);
    springSound = soundOf(Synth::PLUCK, 0.6f, 50);
    struct Note {
      float at, pitch;
    };
    glassSound = soundOf(Synth::BELL, 0.5f, 91);
    metalSound = soundOf(Synth::BELL, 0.45f, 74);
    woodSound = soundOf(Synth::HIT, 0.25f, 55);
    splashSound = soundOf(Synth::WIND, 0.6f, 80);
    const auto tune = [](std::initializer_list<Note> notes, float seconds) {
      Synth synth(seconds);
      for (const auto &[at, pitch] : notes)
        synth.add(Synth::BELL, at, seconds - at, pitch, 0.6f);
      return synth.finish(0.7f, true);
    };
    coinSound = tune({{0, 88}, {0.07f, 93}}, 0.6f);
    flagSound = tune({{0, 72}, {0.1f, 76}, {0.2f, 79}, {0.3f, 84}}, 1.6f);
    winSound = tune({{0, 72}, {0.15f, 76}, {0.3f, 79}, {0.45f, 84}, {0.75f, 79}, {0.9f, 84}, {1.1f, 88}, {1.1f, 91}}, 3.4f);

    engine.render.setFog(55, 190);
    engine.render.setBounce(0.6f);
    engine.render.setMist(0.09f); // thấy được tia nắng và quầng sáng quanh đèn
    engine.render.setShadows(1024, 26);
    camera.aspect = engine.getAspect();
    camera.zFar = 320;
    scene->set_camera(&camera);
    physics = std::make_unique<PhysicsWorld>(Vec3(0, -GRAVITY, 0));
    buildCourse();
    physics->setCollision("thanh quay", "người", false);
    physics->setCollision("mảnh vỡ", "người", false);
    Character::Settings body;
    body.group = "người";
    body.strength = 900; // húc được tường gạch, xô đổ được trụ đá
    player = std::make_unique<Character>(*physics, flags[0].place + Vec3(0, 0.2f, 0), body);
    knight = std::make_unique<AnimatedModel>(engine.assets.model("knight.glb"));
    knight->scale = 0.78f;
    for (const char *spare : {"1H_Sword_Offhand", "2H_Sword", "Badge_Shield", "Rectangle_Shield", "Spike_Shield", "Round_Shield", "1H_Sword"})
      knight->showPart(spare, false); // chạy nhảy thì khỏi mang kiếm, khiên
    knight->addTo(*scene);

    std::vector<Texel> round;
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) {
        const float dx = (x + 0.5f) / 16 - 1, dy = (y + 0.5f) / 16 - 1;
        round.push_back({{20, 22, 34}, static_cast<uint8_t>(std::clamp((0.95f - std::sqrt(dx * dx + dy * dy)) * 3, 0.0f, 1.0f) * 200)});
      }
    blob.texture = onePicture(Texture(32, std::move(round)));
    blob.box.name = "bóng dưới chân";
    scene->addDecal(&blob);
    for (Model &part : knight->getParts())
      part.takesDecals = false;

    splash.settings = Particles::dust();
    splash.settings.colorStart = splash.settings.colorEnd = {214, 240, 255};
    splash.settings.speed = {1.5f, 4.5f};
    splash.settings.spread = 0.7f;
    splash.settings.gravity = Vec3(0, -9, 0);
    splash.settings.life = {0.4f, 0.9f};
    splash.settings.alphaStart = 0.8f;
    scene->addParticles(&splash);
    sparkle.settings.colorStart = {255, 236, 140};
    sparkle.settings.colorEnd = {255, 190, 60};
    confetti.settings.life = {1.6f, 3};
    confetti.settings.speed = {4, 8};
    confetti.settings.spread = 0.7f;
    confetti.settings.gravity = Vec3(0, -4.5f, 0);
    confetti.settings.drag = 0.8f;
    confetti.settings.sizeStart = confetti.settings.sizeEnd = 0.07f;
    confetti.settings.glow = 0.7f;
    for (Particles *cloud : {&dust, &sparkle, &confetti})
      scene->addParticles(cloud);

    if (const auto best = loadBest()) {
      bestTime = (*best)["thời gian"].number();
      bestCoins = (*best)["xu"].whole();
    }
    sendHome();
    setTime(0);
    if (robot)
      beginRace();
    // --co=3: bắt đầu từ cờ thứ mấy, để thử riêng một chặng
    if (const auto from = engine.option("--co")) {
      beginRace();
      flagNow = std::clamp<size_t>(std::strtoul(from->c_str(), nullptr, 10), 0, flags.size() - 1);
      for (size_t i = 0; i <= flagNow; i++)
        light(flags[i]);
      hour = flags[flagNow].hour;
      sendHome();
    }
  }

  static std::optional<Data> loadBest() {
    try {
      return loadData(savePath("ky-luc.json"));
    } catch (const std::exception &error) {
      Log::warn(std::string("Không đọc được kỷ lục: ") + error.what());
      return std::nullopt;
    }
  }

  // một bước của thế giới
  void advance(float seconds) {
    clock += seconds;
    if (state == State::PLAY && !returning)
      raceTime += seconds;
    const Runner runner{player->getPosition(), player->isOnGround()};
    // món máy chạy lại trước (80 mét) rồi đồ rời quanh nó mới dậy (60 mét), kẻo thanh quay nhảy cóc hất tung cả sân
    for (const auto &gadget : gadgets)
      if (const Vec3 *place = gadget->where(); !place || isNear(*place, 80))
        gadget->update(clock, seconds, runner);
    physics->step(seconds);
    movePlayer(seconds);
    meetGadgets(seconds);
    updateSlide(seconds);
    updateLoose(seconds);
    updateFlags();
    updateCoins();
    updateFall(seconds);
    if (state == State::PLAY && flagNow + 1 == flags.size() && lengthOf(player->getPosition() - finish) < 2.2f && player->isOnGround())
      win();
  }

  void update(Engine &engine) override {
    const Actions &actions = engine.actions;
    const float seconds = engine.step;
    if (song.valid() && song.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
      engine.audio.play(song.get(), {.volume = 0.3f, .loop = true, .priority = 1, .group = "nhạc"});
    if (actions.wasPressed("tạm dừng") && state == State::PLAY) {
      engine.paused = true;
      engine.audio.setPaused(true);
      return;
    }
    if (actions.wasPressed("chơi lại từ đầu") || ((state == State::DONE && titleTime > 2.5f || state == State::TITLE) && engine.input.wasPressed(Key::Enter)) ||
        (state == State::TITLE && actions.wasPressed("nhảy"))) {
      black = 1;
      beginRace();
    }
    titleTime = state == State::PLAY ? 0 : titleTime + seconds;
    const int speed = robot ? std::clamp(std::atoi(engine.option("--may")->c_str()), 1, 60) : 1; // --may=20 là tua nhanh 20 lần
    for (int i = 0; i < speed; i++)
      advance(seconds);
    dressKnight(seconds);
    setTime(seconds);
    updateShow(seconds);
    noticeLeft -= seconds;
    for (Flag &one : flags)
      if (isNear(one.place))
        one.gem.orientation = Quat::around(Vec3(0, 1, 0), clock * 1.4f);
    finishGem.position = finish + Vec3(0, 2.9f + 0.2f * std::sin(clock * 1.6f), 0);
    finishGem.orientation = Quat::around(Vec3(0, 1, 0), clock);
    for (int i = 0; i < 2; i++) {
      finishRings[i].position = finishGem.position;
      finishRings[i].orientation = Quat::around(Vec3(i == 0, 1, i), clock * (0.9f + i * 0.4f));
    }

    if (state == State::TITLE) { // bay chậm quanh đảo đầu tiên
      const float angle = titleTime * 0.12f + 0.5f;
      camera.pos = Vec3(std::sin(angle) * 11, 4.6f, 2 + std::cos(angle) * 11);
      const Vec3 way = (Vec3(0, 1.6f, -1) - camera.pos).normalize();
      camera.yaw = std::atan2(-way.x, -way.z);
      camera.pitch = std::asin(way.y);
      rig.cut();
    } else {
      if (state == State::DONE) {
        rig.turn(seconds * 0.45f, 0);
        confetti.position = finish + Vec3(0, 0.6f, 0);
        if (std::fmod(titleTime, 0.35f) < seconds && titleTime < 6) {
          static const Color PAPER[] = {{255, 90, 120}, {110, 220, 255}, {255, 220, 90}, {140, 255, 150}};
          confetti.settings.colorStart = confetti.settings.colorEnd = PAPER[static_cast<int>(titleTime / 0.35f) % 4];
          confetti.burst(26);
        }
      }
      viewDistance = std::clamp(viewDistance - engine.input.getWheel() * 0.7f, 3.0f, 12.0f);
      rig.distance = viewDistance;
      rig.shoulder = Vec3(state == State::DONE ? -1.3f : 0.0f, 0.5f, 0); // thắng thì đứng lệch sang phải, bên trái để bảng kết quả
      const BodyId self = player->getBody();
      rig.update(camera, player->getPosition() + Vec3(0, 1.45f, 0), seconds, [&](const Vec3 &from, const Vec3 &direction, float distance) {
        const auto wall = physics->castSphere(from, direction, 0.2f, distance, self, true);
        return wall ? wall->distance : distance;
      });
    }
    for (Particles *cloud : {&dust, &sparkle, &confetti})
      cloud->update(seconds);
    engine.stats.set("đứng ở", player->getPosition());
    engine.stats.set("cờ", static_cast<int>(flagNow));
    engine.stats.set("vận tốc", lengthOf(player->getVelocity()));
    if (robot) {
      if (state == State::DONE && (titleTime > 5 || !engine.option("--anh")))
        engine.running = false;
      if (raceTime > 900 || falls > 60) {
        const Vec3 at = player->getPosition();
        throw std::runtime_error("Máy không tới được đích, kẹt ở chặng " + std::to_string(robotStep) + "/" + std::to_string(route.size()) +
                                 ", chỗ " + std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z));
      }
    }
  }

  void updatePaused(Engine &engine) override {
    if (engine.actions.wasPressed("tạm dừng")) {
      engine.paused = false;
      engine.audio.setPaused(false);
    } else if (engine.actions.wasPressed("chơi lại từ đầu")) {
      engine.paused = false;
      engine.audio.setPaused(false);
      black = 1;
      beginRace();
    }
  }

  void draw(Engine &engine, Canvas &canvas) override {
    drawScreen(engine, canvas);
    if (const auto folder = engine.option("--anh")) { // chụp mỗi giây một tấm để xem lại
      const int now = static_cast<int>(clock + (state == State::TITLE ? titleTime : 0));
      if (now != lastPicture) {
        lastPicture = now;
        char name[32];
        snprintf(name, sizeof(name), "%04d.png", now);
        savePicture(std::filesystem::path(*folder) / name, engine.render.getFrameBuffer(), 1);
      }
    }
  }

private:
  void drawScreen(Engine &engine, Canvas &canvas) {
    const int width = canvas.getWidth(), height = canvas.getHeight(), half = width / 2;
    const auto centre = [&](const Font &font, const std::string &text, int y, const Color &color, float alpha = 1) {
      canvas.drawText(font, text, half, y, {color, alpha, true, Align::CENTER});
    };
    const Color WARM{255, 240, 205}, GOLD{255, 214, 96};
    if (black > 0 && state != State::TITLE)
      canvas.fillRect({0, 0, width, height}, {8, 10, 20}, smoothStep(black));
    if (state == State::TITLE) {
      canvas.fillRect({0, 0, width, height}, {8, 10, 20}, 1 - smoothStep(titleTime / 1.2f));
      centre(*big, "Leo Mây", height / 5, WARM);
      if (std::fmod(titleTime, 1.2f) < 0.8f)
        centre(*middle, "Bấm phím cách để chơi", height * 3 / 4, {255, 255, 255});
      if (bestTime > 0)
        centre(*small, "Kỷ lục " + clockText(bestTime) + ", " + std::to_string(bestCoins) + "/" + std::to_string(coins.size()) + " xu", height * 3 / 4 + 18, GOLD);
      return;
    }
    if (state == State::PLAY) {
      canvas.drawText(*middle, clockText(raceTime), width - 6, 4, {WARM, 1, true, Align::RIGHT});
      canvas.drawText(*middle, std::to_string(coinsTaken) + "/" + std::to_string(coins.size()) + " xu", width - 6, 4 + middle->getLineHeight(), {GOLD, 1, true, Align::RIGHT});
      if (noticeLeft > 0)
        centre(*middle, notice, height / 5, WARM, smoothStep(noticeLeft / 0.5f));
    } else {
      const float shown = smoothStep((titleTime - 0.8f) / 0.8f);
      const int wide = 148, left = (std::max)(4, width / 40), at = left + wide / 2;
      const auto line = [&](const Font &font, const std::string &text, int y, const Color &color) {
        canvas.drawText(font, text, at, y, {color, shown, true, Align::CENTER});
      };
      canvas.fillRect({left, height / 4, wide, 106}, {10, 12, 24}, 0.62f * shown);
      line(*large, "Tới đích!", height / 4 + 4, WARM);
      const int row = small->getLineHeight() + 3, top = height / 4 + 36;
      line(*small, "Thời gian " + clockText(raceTime) + (newBest ? ", kỷ lục mới!" : ""), top, newBest ? GOLD : WARM);
      line(*small, "Xu " + std::to_string(coinsTaken) + "/" + std::to_string(coins.size()) + ", rơi " + std::to_string(falls) + " lần", top + row, WARM);
      if (!newBest && bestTime > 0)
        line(*small, "Kỷ lục " + clockText(bestTime), top + row * 2, GOLD);
      if (titleTime > 2.5f)
        line(*small, "Enter chơi lại", top + row * 3, {255, 255, 255});
    }
    if (engine.paused) {
      canvas.fillRect({0, 0, width, height}, {8, 10, 20}, 0.55f);
      centre(*big, "Tạm dừng", height / 3, WARM);
      centre(*small, "P chơi tiếp, R chơi lại từ đầu", height / 3 + 44, {255, 255, 255});
    }
  }

  float titleTime = 0, viewDistance = 6.2f;
  int lastPicture = -1;
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Leo Mây";
  config.saveName = "leo_may";
  return runGame(argc, argv, config, std::make_unique<LeoMay>());
}

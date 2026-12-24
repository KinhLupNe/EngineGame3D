/**
 * Cảnh thử vật lý, không có khối nào của modules/voxel.
 * Chuột trái bắn bóng, chuột phải bắn thùng, R dựng lại từ đầu.
 * L bật tắt đèn pin, N đổi ngày đêm, giữ G để quay chậm, P tạm dừng.
 * K lưu chỗ đang đứng, J quay lại chỗ đã lưu.
 * M bật tắt sương để thấy luồng đèn và tia nắng. Va mạnh vào tường, sàn thì để lại vết.
 * F chém kiếm, đồ vật trước mặt văng đi.
 * V đổi góc nhìn thứ nhất và thứ ba, lăn chuột để lùi xa hay lại gần, giữ C để phóng to.
 */
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/data/Data.h"
#include "engine/physics/StageBodies.h"
#include "engine/render/DayCycle.h"
#include "engine/scene/CameraRig.h"
#include "engine/scene/Particles.h"
#include <algorithm>
#include <deque>

static float &noiseState() {
  static float state = 0.37f;
  return state;
}

// số ngẫu nhiên từ 0 tới 1
static float random01() {
  float &s = noiseState();
  s = s * 97.31f + 0.123f;
  s -= std::floor(s);
  return s;
}

static std::shared_ptr<const std::vector<Texture>> paint(int size, auto colorAt) {
  std::vector<Texel> texels;
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      texels.push_back({colorAt(x, y)});
  return std::make_shared<std::vector<Texture>>(1, Texture(size, std::move(texels)));
}

// vết tròn sẫm màu, đậm ở giữa, mép lởm chởm
static std::shared_ptr<const std::vector<Texture>> paintBlot(int size, const Color &color, float strength) {
  std::vector<Texel> texels;
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      const float dx = (x + 0.5f) / size * 2 - 1, dy = (y + 0.5f) / size * 2 - 1;
      const float edge = 0.72f + 0.16f * std::sin(std::atan2(dy, dx) * 7) + 0.12f * random01();
      const float inside = std::clamp((edge - std::sqrt(dx * dx + dy * dy)) * 3, 0.0f, 1.0f);
      texels.push_back({color, static_cast<uint8_t>(inside * strength * 255)});
    }
  return std::make_shared<std::vector<Texture>>(1, Texture(size, std::move(texels)));
}

static Color grey(float v) {
  const uint8_t c = static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f));
  return {c, c, c};
}

// Tiếng va đập tự tạo: tiếng ồn tắt dần, cộng vài âm ngân. Đỡ phải kèm file tiếng.
static std::shared_ptr<const Sound> makeSound(float seconds, float softness,
                                              std::initializer_list<float> notes, float ring) {
  auto sound = std::make_shared<Sound>();
  const int count = static_cast<int>(seconds * sound->rate);
  float noise = 0;
  for (int i = 0; i < count; i++) {
    const float t = static_cast<float>(i) / sound->rate, left = 1 - t / seconds;
    noise += (random01() * 2 - 1 - noise) * softness; // softness nhỏ thì tiếng trầm đục
    float sample = noise * std::exp(-t * 40);
    for (float note : notes)
      sample += std::sin(t * 6.2831853f * note) * std::exp(-t * ring) * 0.3f;
    sound->samples.push_back(std::clamp(sample * left * (std::min)(1.0f, t * 800), -1.0f, 1.0f));
  }
  return sound;
}

// tiếng lửa tí tách, đầu cuối khớp nhau nên lặp không bị khựng
static std::shared_ptr<const Sound> makeCrackle() {
  auto sound = std::make_shared<Sound>();
  sound->samples.resize(static_cast<size_t>(sound->rate) * 3);
  const size_t count = sound->samples.size();
  for (int pop = 0; pop < 70; pop++) {
    const size_t start = static_cast<size_t>(random01() * (count - 1));
    const float level = 0.1f + random01() * random01() * 0.6f, fall = 300 + random01() * 900;
    for (int i = 0; i < 1500; i++)
      sound->samples[(start + i) % count] +=
          (random01() * 2 - 1) * level * std::exp(-i * fall / sound->rate);
  }
  return sound;
}

class PhysicsDemo : public Game {
private:
  struct Thing {
    Model model;
    BodyId body = NO_BODY;
    bool loose = false; // chém trúng thì văng
  };

  Engine *engine = nullptr;
  Scene *scene = nullptr;
  Camera camera;
  CameraRig rig;
  float viewDistance = 4.5f; // khoảng cách khi nhìn từ sau
  bool behind = true;        // đang nhìn góc thứ ba

  std::unique_ptr<AnimatedModel> knight;
  bool swordLanded = true; // nhát chém này đã trúng đồ vật chưa, mỗi nhát chỉ tính một lần
  float facing = 0;
  float airTime = 0;

  SpotLight torch{Vec3(), Vec3(0, 0, -1), 0.42f, 22, Vec3(1, 0.96f, 0.86f), 1.6f, 0.35f};
  bool torchOn = false;
  bool night = false;
  bool restarted = false; // mở lại bằng phím R

  std::shared_ptr<const Font> small, big;
  std::string message; // dòng báo ngắn ở giữa màn hình
  TimerId messageTimer = 0;
  std::shared_ptr<const Sound> knock, clank, thud, whoosh, crackle;
  Particles fire{Particles::fire()}, smoke{Particles::smoke()}, sparks{Particles::sparks()},
      dust{Particles::dust()};
  PointLight fireLight{Vec3(), 9, Vec3(1, 0.55f, 0.2f), 1.3f};
  std::deque<Model> logs;
  std::deque<Decal> scars; // vết va chạm, cũ trước mới sau
  std::shared_ptr<const std::vector<Texture>> scarTexture, sootTexture;
  Decal soot; // đất cháy đen quanh đống lửa
  BodyId fireZone = NO_BODY;
  Vec3 firePlace;
  bool misty = false;
  std::deque<PointLight> lamps;
  std::deque<Model> lampModels;

  std::shared_ptr<Mesh> boxMesh, plainBox, ballMesh, cylinderMesh, bulbMesh;
  std::shared_ptr<const std::vector<Texture>> tiles, crate;

  // thứ tự này quan trọng: nhân vật phải mất trước thế giới vật lý
  std::unique_ptr<PhysicsWorld> physics;
  std::unique_ptr<Character> player;
  StageBodies stageBodies; // vật thêm bằng cửa sổ biên tập
  std::deque<Thing> things; // deque: thêm bớt hai đầu không đổi địa chỉ vật khác
  size_t sceneThings = 0;   // số vật có sẵn, phần sau đó là đồ người chơi bắn ra
  Vec3 walk;

  Thing &addThing(std::shared_ptr<Mesh> mesh, const Shape &shape, const Vec3 &scale,
                  const Color &color, const Vec3 &position, const Quat &orientation = {},
                  const BodySettings &settings = {}) {
    Thing &thing = things.emplace_back();
    thing.model.mesh = std::move(mesh);
    thing.model.scale = scale;
    thing.model.color = color;
    static const char *NAMES[] = {"hộp", "bóng", "trụ", "viên nhộng", "lưới"};
    thing.model.name = (settings.motion == Motion::FIXED ? std::string("khối ") : std::string()) +
                       NAMES[static_cast<int>(shape.kind)] + " " + std::to_string(things.size());
    thing.body = physics->add(shape, position, orientation, settings);
    physics->attach(thing.body, thing.model);
    thing.loose = settings.motion == Motion::FREE && settings.mass < 100;
    scene->addModel(&thing.model);
    return thing;
  }

  Thing &addBox(const Vec3 &size, const Color &color, const Vec3 &position,
                const Quat &orientation = {}, const BodySettings &settings = {}) {
    return addThing(boxMesh, Shape::box(size), size, color, position, orientation, settings);
  }

  Thing &addBall(float radius, const Color &color, const Vec3 &position,
                 const BodySettings &settings = {}) {
    Thing &ball = addThing(ballMesh, Shape::sphere(radius), Vec3(radius, radius, radius), color,
                           position, {}, settings);
    ball.model.gloss = 0.6f;
    return ball;
  }

  // sàn, dốc, bậc: ảnh trải đều theo kích thước thật
  void addSolid(const Vec3 &size, const Color &color, const Vec3 &position,
                const Quat &orientation = {}) {
    auto mesh = std::make_shared<Mesh>(Mesh::createBox(size, 2));
    mesh->textures = tiles;
    BodySettings fixed;
    fixed.motion = Motion::FIXED;
    addThing(mesh, Shape::box(size), Vec3(1, 1, 1), color, position, orientation, fixed);
  }

  void addLampPost(const Vec3 &ground, const Vec3 &color) {
    Model &pole = lampModels.emplace_back(ground + Vec3(0, 1.6f, 0), cylinderMesh);
    pole.scale = Vec3(0.12f, 3.2f, 0.12f);
    pole.color = {70, 74, 84};
    pole.name = "cột đèn";
    Model &bulb = lampModels.emplace_back(ground + Vec3(0, 3.4f, 0), bulbMesh);
    bulb.scale = Vec3(0.22f, 0.22f, 0.22f);
    bulb.color = {static_cast<uint8_t>(color.x * 255), static_cast<uint8_t>(color.y * 255),
                  static_cast<uint8_t>(color.z * 255)};
    bulb.glow = 1;
    bulb.name = "bóng đèn";
    scene->addModel(&pole);
    scene->addModel(&bulb);
    lamps.emplace_back(bulb.position, 13.0f, color, 1.5f);
    lamps.back().setShadows(true);
    lamps.back().name = "đèn đường";
  }

  void setNight(Engine &engine) {
    setTimeOfDay(engine.render, night ? 21.5f : 9.3f);
    for (PointLight &lamp : lamps)
      if (night)
        scene->addLight(&lamp);
      else
        scene->removeLight(&lamp);
  }

  void build() {
    physics = std::make_unique<PhysicsWorld>();

    addSolid(Vec3(44, 1, 44), {226, 226, 220}, Vec3(0, -0.5f, 0));

    BodySettings hollow; // thùng rỗng, nhẹ như thật
    hollow.mass = 14;
    BodySettings thin;
    thin.mass = 4;

    // kim tự tháp thùng gỗ
    const int rows = 7;
    for (int row = 0; row < rows; row++)
      for (int i = 0; i < rows - row; i++)
        addBox(Vec3(1, 1, 1), {255, 255, 255},
               Vec3((i - (rows - row - 1) / 2.0f) * 1.05f, 0.5f + row, -6), {}, hollow);

    // tháp trụ
    for (int i = 0; i < 6; i++)
      addThing(cylinderMesh, Shape::cylinder(0.5f, 1), Vec3(1, 1, 1),
               i % 2 ? Color{214, 72, 64} : Color{240, 232, 214}, Vec3(-7, 0.5f + i, -6), {}, hollow);

    // hàng domino uốn cong
    for (int i = 0; i < 26; i++) {
      const float angle = i * 0.11f;
      const Vec3 size(0.16f, 1.2f, 0.7f);
      addThing(plainBox, Shape::box(size), size, {static_cast<uint8_t>(70 + i * 7), 130, 214},
               Vec3(6 + 4 * std::sin(angle), 0.6f, 4 * std::cos(angle) - 1),
               Quat::around(Vec3(0, 1, 0), angle), thin);
    }

    // dốc cho bóng lăn, kèm mấy cái chốt chắn đường
    const Quat tilt = Quat::around(Vec3(1, 0, 0), 0.42f);
    addSolid(Vec3(5, 0.4f, 12), {196, 214, 232}, Vec3(-14, 2.4f, -4), tilt);
    for (int i = 0; i < 5; i++)
      addBall(0.35f + 0.08f * i, {static_cast<uint8_t>(230 - i * 30), 160, static_cast<uint8_t>(60 + i * 40)},
              Vec3(-15.6f + i * 0.8f, 6.2f + i * 0.2f, -8.6f));

    // ba quả bóng nảy cao thấp khác nhau
    for (int i = 0; i < 3; i++) {
      BodySettings bouncy;
      bouncy.bounce = 0.55f + 0.2f * i;
      addBall(0.4f, {80, static_cast<uint8_t>(120 + i * 60), 90}, Vec3(-4 + i * 1.5f, 6, 3), bouncy);
    }

    // quả tạ phá tường, treo bằng khớp cầu
    BodySettings heavy;
    heavy.mass = 900;
    Thing &wrecker = addBall(0.9f, {60, 62, 70}, Vec3(9, 7.5f, -12), heavy);
    physics->addBallJoint(NO_BODY, wrecker.body, Vec3(3, 8, -12));

    // cánh cửa trên bản lề
    addSolid(Vec3(0.3f, 2.6f, 0.3f), {150, 110, 80}, Vec3(-9.2f, 1.3f, 8));
    addSolid(Vec3(0.3f, 2.6f, 0.3f), {150, 110, 80}, Vec3(-6.8f, 1.3f, 8));
    BodySettings wood;
    wood.mass = 20;
    Thing &door = addBox(Vec3(1.9f, 2.4f, 0.1f), {255, 226, 190}, Vec3(-8, 1.25f, 8), {}, wood);
    physics->addHinge(NO_BODY, door.body, Vec3(-9, 1.25f, 8), Vec3(0, 1, 0));

    // bấm F4 để thấy quả vàng soi gương, quả thủy tinh bẻ cong ánh sáng
    BodySettings stout;
    stout.mass = 60;
    addBall(0.7f, {255, 210, 120}, Vec3(-2.6f, 0.7f, 10.5f), stout).model.gloss = 1;
    Thing &crystal = addBall(0.7f, {244, 251, 255}, Vec3(1.9f, 0.7f, 8.2f), stout);
    crystal.model.gloss = 0;
    crystal.model.refraction = 1.5f;

    // góc tường để thử camera né
    // hai màu khác nhau để thấy ánh sáng hắt
    addSolid(Vec3(0.4f, 4, 9), {232, 60, 48}, Vec3(5.2f, 2, 16.5f));
    addSolid(Vec3(9, 4, 0.4f), {60, 190, 90}, Vec3(0.5f, 2, 20.8f));

    // dốc và bậc thang cho người đi
    addSolid(Vec3(3, 0.4f, 7), {214, 226, 200}, Vec3(14, 1.1f, 8), Quat::around(Vec3(1, 0, 0), 0.42f));
    for (int i = 0; i < 8; i++)
      addSolid(Vec3(3, 0.3f * (i + 1), 0.6f), {232, 214, 200}, Vec3(17.5f, 0.15f * (i + 1), 11 - i * 0.6f));

    fireZone = physics->addZone(Shape::cylinder(0.7f, 1.2f), firePlace + Vec3(0, 0.6f, 0));
    player = std::make_unique<Character>(*physics, Vec3(0, 0.1f, 14));
    rig.yaw = 0;
    rig.pitch = -0.12f;
    rig.cut();
    facing = 0;
    walk = Vec3();
    sceneThings = things.size();
  }

  void say(const std::string &text) {
    message = text;
    engine->timers.cancel(messageTimer);
    messageTimer = engine->timers.after(1.8f, [this] { message.clear(); });
  }

  void addCampfire(const Vec3 &ground) {
    for (int i = 0; i < 5; i++) {
      Model &log = logs.emplace_back(Vec3(), cylinderMesh);
      const Quat around = Quat::around(Vec3(0, 1, 0), i * 1.2566f);
      log.orientation = around * Quat::around(Vec3(0, 0, 1), 1.1f);
      log.position = ground + around.rotate(Vec3(0.18f, 0.14f, 0));
      log.scale = Vec3(0.13f, 0.6f, 0.13f);
      log.color = {96, 62, 38};
      log.name = "củi";
      scene->addModel(&log);
    }
    firePlace = ground;
    soot.texture = sootTexture;
    soot.put(ground, Vec3(0, 1, 0), 2.6f);
    soot.box.name = "đất cháy";
    scene->addDecal(&soot);
    fire.position = ground + Vec3(0, 0.22f, 0);
    smoke.position = ground + Vec3(0, 0.95f, 0);
    fireLight.setPosition(ground + Vec3(0, 0.6f, 0));
    PlaySettings loop;
    loop.loop = true;
    loop.volume = 0.7f;
    loop.silentBeyond = 14;
    engine->audio.playAt(crackle, fire.position, loop);
  }

  // để lại vết trên tường hay sàn, nhiều quá thì xóa vết cũ nhất
  void addScar(const PhysicsWorld::Contact &contact) {
    const bool first = physics->getMotion(contact.a) == Motion::FIXED;
    if (!first && physics->getMotion(contact.b) != Motion::FIXED)
      return;
    Decal &scar = scars.emplace_back(scarTexture);
    scar.put(contact.point, first ? contact.normal * -1 : contact.normal, std::clamp(contact.speed / 22, 0.35f, 0.9f),
             random01() * 6.28f);
    scar.box.name = "vết va";
    scene->addDecal(&scar);
    if (scars.size() > 40)
      scars.pop_front();
  }

  // tiếng va, bụi và tia lửa từ những cú chạm vừa rồi
  void updateEffects() {
    for (const PhysicsWorld::ZoneEvent &event : physics->getZoneEvents())
      if (event.zone == fireZone && event.entered) { // có gì rơi vào lửa thì tàn bay lên
        sparks.position = fire.position;
        sparks.direction = Vec3(0, 1, 0);
        sparks.burst(24);
      }
    int heard = 0;
    for (const PhysicsWorld::Contact &contact : physics->getContacts()) {
      if (contact.speed < 1.2f || heard >= 5)
        continue; // cả chồng thùng đổ một lúc thì vài tiếng là đủ
      heard++;
      PlaySettings settings;
      settings.volume = std::clamp(contact.speed / 14, 0.05f, 0.9f);
      settings.pitch = 0.85f + random01() * 0.35f;
      engine->audio.playAt(knock, contact.point, settings);
      if (contact.speed > 5) {
        dust.position = contact.point;
        dust.burst(4);
      }
      if (contact.speed > 7)
        addScar(contact);
    }
    fireLight.setIntensity(1.15f + 0.35f * std::sin(random01() * 3.14f));
    for (Particles *cloud : {&fire, &smoke, &sparks, &dust})
      cloud->update(engine->step);
  }

  // Chém: tới lúc lưỡi kiếm quét qua thì hất văng những gì ở trước mặt
  void updateSword() {
    if (engine->actions.wasPressed("chém kiếm") && !knight->isPlayingOver()) {
      const Vec3 aim = camera.getForward();
      facing = std::atan2(-aim.x, -aim.z);
      knight->playOver("1H_Melee_Attack_Slice_Diagonal", "spine", 1.4f);
      swordLanded = false;
      engine->audio.playAt(whoosh, player->getPosition() + Vec3(0, 1.2f, 0));
    }
    if (swordLanded || !knight->passedMark("kiếm trúng"))
      return;
    swordLanded = true;
    const Vec3 forward(-std::sin(facing), 0, -std::cos(facing));
    const Vec3 chest = player->getPosition() + Vec3(0, 0.9f, 0);
    bool hit = false;
    for (Thing &thing : things) {
      if (!thing.loose || thing.body == NO_BODY)
        continue;
      const Vec3 way = physics->getPosition(thing.body) - chest;
      const float distance = std::sqrt(Vec3::multi(way, way));
      if (distance >= 2.0f || Vec3::multi(way, forward) <= distance * 0.4f)
        continue;
      physics->setVelocity(thing.body, forward * 7 + Vec3(0, 2.5f, 0));
      hit = true;
    }
    if (!hit)
      return;
    sparks.position = knight->getBone("handslot.r").getWorldPosition() + forward * 0.7f;
    sparks.direction = forward * -1 + Vec3(0, 0.8f, 0);
    sparks.burst(26);
    engine->audio.playAt(clank, sparks.position);
  }

  // Bắn từ ngực nhân vật tới đúng chỗ giữa màn hình đang chỉ vào, góc nhìn nào cũng trúng
  void shoot(bool ball) {
    const Vec3 aim = camera.getForward();
    const auto hit = physics->castRay(camera.pos + aim * rig.getShownDistance(), aim, 80,
                                      player->getBody());
    const Vec3 point = hit ? hit->point : camera.pos + aim * 80;
    const Vec3 chest = player->getPosition() + Vec3(0, 1.4f, 0);
    const Vec3 forward = (point - chest).normalize();
    const Vec3 from = chest + forward * 0.9f;
    facing = std::atan2(-forward.x, -forward.z);
    knight->playOver("1H_Ranged_Shoot", "spine", 1.6f);
    BodySettings heavy;
    heavy.mass = ball ? 12.0f : 25.0f;
    heavy.bounce = 0.3f;
    const Color color{static_cast<uint8_t>(120 + random01() * 135),
                      static_cast<uint8_t>(80 + random01() * 150),
                      static_cast<uint8_t>(80 + random01() * 150)};
    Thing &shot = ball ? addBall(0.3f, color, from, heavy)
                       : addBox(Vec3(0.7f, 0.7f, 0.7f), {255, 255, 255}, from, {}, heavy);
    physics->setVelocity(shot.body, forward * 24);
    engine->audio.playAt(thud, from);
    if (things.size() > sceneThings + 60) { // bắn nhiều quá thì dọn viên cũ nhất đã nằm xa
      Thing &old = things[sceneThings];
      scene->removeModel(&old.model);
      physics->remove(old.body);
      old.body = NO_BODY;
      old.model.mesh = nullptr;
      sceneThings++;
    }
  }

  static constexpr float MIST = 0.35f;

public:
  PhysicsDemo() = default;

  PhysicsDemo(bool night, bool restarted) : night(night), restarted(restarted) {}

  void start(Engine &engine) override {
    this->engine = &engine;
    Actions &actions = engine.actions;
    actions.add("tới trước", {Key::W});
    actions.add("lùi lại", {Key::S});
    actions.add("sang trái", {Key::A});
    actions.add("sang phải", {Key::D});
    actions.add("chạy", {Key::Ctrl});
    actions.add("nhảy", {Key::Space});
    actions.add("bắn bóng", {Key::MouseLeft, Key::Q});
    actions.add("bắn thùng", {Key::MouseRight, Key::E});
    actions.add("chém kiếm", {Key::F});
    actions.add("nhìn từ mắt hoặc từ sau lưng", {Key::V});
    actions.add("giữ để phóng to", {Key::C});
    actions.add("đèn pin", {Key::L});
    actions.add("ngày hoặc đêm", {Key::N});
    actions.add("sương, luồng sáng", {Key::M});
    actions.add("giữ để quay chậm", {Key::G});
    actions.add("tạm dừng", {Key::P});
    actions.add("lưu chỗ đứng", {Key::K});
    actions.add("về chỗ đã lưu", {Key::J});
    actions.add("làm lại từ đầu", {Key::R});
    engine.shortcuts = {{"Lăn chuột", "lùi xa, lại gần"}, {"Chuột, mũi tên", "nhìn quanh"}};
    scene = &engine.render.getScene();
    small = engine.assets.font("tahoma.ttf", 10);
    big = engine.assets.font("tahomabd.ttf", 20);
    knock = makeSound(0.16f, 0.25f, {170, 310}, 45);
    clank = makeSound(0.6f, 0.9f, {1320, 2170, 3410}, 9);
    thud = makeSound(0.25f, 0.12f, {70, 110}, 18);
    whoosh = makeSound(0.18f, 0.5f, {}, 1);
    crackle = makeCrackle();
    tiles = paint(32, [](int x, int y) {
      const bool line = x % 16 == 0 || y % 16 == 0;
      const int seed = (x * 73 + y * 151 + x * y * 7) % 17;
      return grey((line ? 168.0f : (x / 16 + y / 16) % 2 ? 214.0f : 238.0f) + seed - 8);
    });
    crate = paint(16, [](int x, int y) {
      const bool frame = x < 2 || y < 2 || x > 13 || y > 13 || std::abs(x - y) < 2;
      const int seed = (x * 31 + y * 57) % 13;
      const float v = (frame ? 0.78f : 1.0f) - seed * 0.008f - (y % 4 == 3 ? 0.10f : 0);
      return Color{static_cast<uint8_t>(206 * v), static_cast<uint8_t>(156 * v),
                   static_cast<uint8_t>(98 * v)};
    });
    scarTexture = paintBlot(32, {38, 34, 32}, 0.75f);
    sootTexture = paintBlot(64, {26, 20, 16}, 0.9f);
    boxMesh = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    boxMesh->textures = crate;
    plainBox = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
    ballMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 20));
    // hai màu để nhìn ra bóng đang lăn
    ballMesh->textures = paint(16, [](int x, int y) {
      return (x / 4 + y / 8) % 2 ? Color{255, 255, 255} : Color{196, 196, 196};
    });
    ballMesh->repeatTexture(1, 1);
    cylinderMesh = std::make_shared<Mesh>(Mesh::createCylinder(0.5f, 1, 20));

    engine.render.setFog(35, 90);
    engine.render.setBounce(1);
    night = night || (engine.option("--night").has_value() && !restarted);
    misty = misty || engine.option("--mist").has_value();
    engine.render.setMist(misty ? MIST : 0);
    torchOn = night;
    camera.aspect = engine.getAspect();
    scene->set_camera(&camera);
    bulbMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 20));
    knight = std::make_unique<AnimatedModel>(engine.assets.model("knight.glb"));
    knight->scale = 0.78f; // vừa với thân vật lý cao 1,8 mét
    for (const char *spare : {"1H_Sword_Offhand", "2H_Sword", "Badge_Shield", "Rectangle_Shield",
                              "Spike_Shield"})
      knight->showPart(spare, false);
    knight->getPart("1H_Sword").gloss = 0.7f;
    knight->getPart("Knight_Helmet").gloss = 0.5f;
    knight->addTo(*scene);
    addLampPost(Vec3(-4.5f, 0, -1), Vec3(1, 0.72f, 0.4f));
    addLampPost(Vec3(5, 0, -8.5f), Vec3(0.5f, 0.7f, 1));
    addLampPost(Vec3(-11, 0, 9), Vec3(1, 0.5f, 0.6f));
    torch.setShadows(true);
    torch.name = "đèn pin";
    fireLight.name = "ánh lửa";
    fire.name = "lửa";
    smoke.name = "khói";
    sparks.name = "tia lửa";
    dust.name = "bụi";
    addCampfire(Vec3(3.6f, 0, 9.5f));
    scene->addLight(&fireLight);
    for (Particles *cloud : {&fire, &smoke, &sparks, &dust})
      scene->addParticles(cloud);
    setNight(engine);
    if (torchOn)
      scene->addLight(&torch);
    build();
  }

  void moveAvatar(float seconds) {
    // quay mặt về hướng đang đi, theo chiều ngắn hơn
    if (walk.x * walk.x + walk.z * walk.z > 1) {
      const float turn = std::remainder(std::atan2(-walk.x, -walk.z) - facing, 6.2831853f);
      facing += turn * (std::min)(1.0f, seconds * 12);
    }
    // chọn động tác theo tốc độ thật, chạy nhanh thì chân guồng nhanh theo
    const Vec3 velocity = player->getVelocity() - player->getGroundVelocity();
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    if (player->isOnGround() && airTime > 0.3f) { // vừa đáp xuống
      dust.position = player->getPosition() + Vec3(0, 0.1f, 0);
      dust.burst(10);
      engine->audio.playAt(thud, dust.position, {0.5f, 1.3f});
    }
    airTime = player->isOnGround() ? 0 : airTime + seconds;
    if (airTime > 0.12f) // hụt chân một chút khi xuống bậc thì chưa tính là nhảy
      knight->play("Jump_Idle", 0.12f);
    else // đứng, đi, chạy trộn vào nhau theo tốc độ thật
      knight->playMix({{"Idle", 0}, {"Walking_A", 1.4f}, {"Running_A", 3.6f}}, speed, 0.15f);
    knight->position = player->getPosition();
    knight->orientation = Quat::around(Vec3(0, 1, 0), facing + 3.1415927f); // file quay mặt về +z
    knight->setVisible(rig.getShownDistance() > 0.9f); // gần quá thì chỉ thấy lưng
    knight->update(seconds);
    // mốc "chân" đặt trong knight.marks.json, đúng lúc bàn chân chạm đất
    if (knight->passedMark("chân") && player->isOnGround())
      engine->audio.playAt(thud, player->getPosition(), {std::clamp(speed / 22, 0.04f, 0.3f), 1.5f + random01() * 0.3f});
  }

  void saveGame() {
    Data save;
    save["position"] = player->getPosition();
    save["yaw"] = rig.yaw;
    save["pitch"] = rig.pitch;
    save["night"] = night;
    saveData(savePath("save.json"), save);
    say("Đã lưu");
  }

  void loadGame() {
    const auto save = loadData(savePath("save.json"));
    if (!save) {
      say("Chưa lưu lần nào, bấm K để lưu");
      return;
    }
    player->teleport((*save)["position"].vec3(Vec3(0, 0.1f, 14)));
    rig.yaw = (*save)["yaw"].number();
    rig.pitch = (*save)["pitch"].number();
    rig.cut();
    night = (*save)["night"].flag();
    setNight(*engine);
    say("Đã về chỗ lưu");
  }

  void updateLights(Engine &engine) {
    if (engine.actions.wasPressed("sương, luồng sáng")) {
      misty = !misty;
      engine.render.setMist(misty ? MIST : 0);
    }
    if (engine.actions.wasPressed("ngày hoặc đêm")) {
      night = !night;
      setNight(engine);
    }
    if (engine.actions.wasPressed("đèn pin")) {
      torchOn = !torchOn;
      if (torchOn)
        scene->addLight(&torch);
      else
        scene->removeLight(&torch);
    }
    // cầm trước ngực, chĩa về hướng nhìn
    const Vec3 forward = camera.getForward();
    torch.setPosition(player->getPosition() + Vec3(0, 1.35f, 0) + forward * 0.45f);
    torch.setAim(forward);
  }

  void moveCamera(const Input &input, float seconds) {
    if (engine->actions.wasPressed("nhìn từ mắt hoặc từ sau lưng"))
      behind = !behind;
    if (input.getWheel() != 0 && behind)
      viewDistance = std::clamp(viewDistance - input.getWheel() * 0.7f, 1.5f, 12.0f);
    rig.distance = behind ? viewDistance : 0;
    rig.shoulder = Vec3(0.55f, 0.25f, 0);
    rig.zoom = engine->actions.isDown("giữ để phóng to") ? 3.0f : 1.0f;

    // va đập mạnh ở gần thì rung, càng xa càng nhẹ
    for (const PhysicsWorld::Contact &contact : physics->getContacts()) {
      const Vec3 d = contact.point - camera.pos;
      const float near = 1 - std::sqrt(Vec3::multi(d, d)) / 16;
      if (contact.speed > 5 && near > 0)
        rig.shake((std::min)(0.45f, contact.speed / 40) * near);
    }

    const BodyId self = player->getBody();
    rig.update(camera, player->getPosition() + Vec3(0, 1.62f, 0), seconds,
               [&](const Vec3 &from, const Vec3 &direction, float distance) {
                 const auto wall = physics->castSphere(from, direction, 0.2f, distance, self, true);
                 return wall ? wall->distance : distance;
               });
  }

  void update(Engine &engine) override {
    const Input &input = engine.input;
    const Actions &actions = engine.actions;
    if (actions.wasPressed("làm lại từ đầu")) { // mở lại từ đầu như một màn mới, engine tự dọn màn này
      engine.change(std::make_unique<PhysicsDemo>(night, true));
      return;
    }
    if (actions.wasPressed("tạm dừng")) {
      engine.paused = true;
      engine.audio.setPaused(true);
      return;
    }
    engine.speed = actions.isDown("giữ để quay chậm") ? 0.25f : 1;
    if (actions.wasPressed("lưu chỗ đứng"))
      saveGame();
    if (actions.wasPressed("về chỗ đã lưu"))
      loadGame();
    const auto axis = [&](Key positive, Key negative) {
      return static_cast<float>(input.isDown(positive) - input.isDown(negative));
    };
    rig.turn(-axis(Key::Right, Key::Left) * 0.03f - input.getMouseX() * 0.003f,
             axis(Key::Up, Key::Down) * 0.03f - input.getMouseY() * 0.003f);

    const Vec3 forward(-std::sin(rig.yaw), 0, -std::cos(rig.yaw));
    const Vec3 right(std::cos(rig.yaw), 0, -std::sin(rig.yaw));
    // kéo được bằng thanh trượt trong cửa sổ Log, thẻ Chỉnh số
    const float walkSpeed = engine.tune("tốc độ đi", 4.5f, 1, 20), runSpeed = engine.tune("tốc độ chạy", 7.5f, 1, 20);
    const float jump = engine.tune("lực nhảy", 5, 0, 15);
    const Vec3 wanted = (forward * actions.axis("tới trước", "lùi lại") +
                         right * actions.axis("sang phải", "sang trái")).normalize() * (actions.isDown("chạy") ? runSpeed : walkSpeed);
    walk = walk + (wanted - walk) * (player->isOnGround() ? 0.25f : 0.05f);
    player->move(walk, actions.isDown("nhảy") ? jump : 0, engine.step);
    if (player->getPosition().y < -20)
      player->teleport(Vec3(0, 0.1f, 14));

    if (actions.wasPressed("bắn bóng"))
      shoot(true);
    if (actions.wasPressed("bắn thùng"))
      shoot(false);
    updateSword();
    stageBodies.update(*physics, engine.stage);
    physics->step(engine.step);
    moveAvatar(engine.step);
    moveCamera(input, engine.step);
    updateLights(engine);
    updateEffects();
    const Vec3 velocity = player->getVelocity();
    engine.stats.set("đứng ở", player->getPosition());
    engine.stats.set("tốc độ đi (m/s)", std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z));
    engine.stats.set("tốc độ rơi (m/s)", velocity.y);
    engine.stats.set("chạm đất", player->isOnGround());
    engine.stats.set("động tác", knight->isPlayingOver() ? "đang ra đòn" : airTime > 0.12f ? "trên không" : "đi đứng");
    engine.stats.set("vật đang chuyển động", physics->getAwakeCount());
    engine.stats.set("cú chạm mới", static_cast<int>(physics->getContacts().size()));
    engine.stats.set("đồ đã bắn ra", static_cast<int>(things.size() - sceneThings));
    engine.stats.set("camera cách người", rig.getShownDistance());
    engine.stats.set("lúc này", night ? "đêm" : "ngày");
    engine.stats.set("vật trong đống lửa", static_cast<int>(physics->getInside(fireZone).size()));
    engine.stats.set("vết va chạm", static_cast<int>(scars.size()));
    if (engine.debug)
      engine.render.setDebugLines(physics->debugLines(camera.pos, 25));
  }

  void updatePaused(Engine &engine) override {
    if (engine.actions.wasPressed("tạm dừng")) {
      engine.paused = false;
      engine.audio.setPaused(false);
    }
  }

  void draw(Engine &engine, Canvas &canvas) override {
    const int middle = canvas.getWidth() / 2, bottom = canvas.getHeight();
    if (!message.empty())
      canvas.drawText(*small, message, middle, bottom / 4, {{255, 226, 120}, 1, true, Align::CENTER});
    if (engine.paused) {
      canvas.fillRect({0, 0, canvas.getWidth(), bottom}, {0, 0, 0}, 0.55f);
      canvas.drawText(*big, "Tạm dừng", middle, bottom / 2 - big->getLineHeight(),
                      {{255, 255, 255}, 1, true, Align::CENTER});
      canvas.drawText(*small, "bấm lần nữa để chơi tiếp", middle, bottom / 2 + 4,
                      {{200, 205, 215}, 1, true, Align::CENTER});
    }
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Vật lý";
  config.saveName = "physics_demo";
  return runGame(argc, argv, config, std::make_unique<PhysicsDemo>());
}

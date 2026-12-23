/**
 * Cảnh thử vật lý, không có khối nào của modules/voxel.
 * Chuột trái bắn bóng, chuột phải bắn thùng, R dựng lại từ đầu.
 * L bật tắt đèn pin, N đổi ngày đêm.
 * F chém kiếm, đồ vật trước mặt văng đi.
 * V đổi góc nhìn thứ nhất và thứ ba, lăn chuột để lùi xa hay lại gần, giữ C để phóng to.
 */
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/physics/Physics.h"
#include "engine/platform/AssetPath.h"
#include "engine/render/DayCycle.h"
#include "engine/scene/CameraRig.h"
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

static Color grey(float v) {
  const uint8_t c = static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f));
  return {c, c, c};
}

class PhysicsDemo : public Game {
private:
  struct Thing {
    Model model;
    BodyId body = NO_BODY;
    bool loose = false; // chém trúng thì văng
  };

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
  std::deque<PointLight> lamps;
  std::deque<Model> lampModels;

  std::shared_ptr<Mesh> boxMesh, plainBox, ballMesh, cylinderMesh, bulbMesh;
  std::shared_ptr<const std::vector<Texture>> tiles, crate;

  // thứ tự này quan trọng: nhân vật phải mất trước thế giới vật lý
  std::unique_ptr<PhysicsWorld> physics;
  std::unique_ptr<Character> player;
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
    Model &bulb = lampModels.emplace_back(ground + Vec3(0, 3.4f, 0), bulbMesh);
    bulb.scale = Vec3(0.22f, 0.22f, 0.22f);
    bulb.color = {static_cast<uint8_t>(color.x * 255), static_cast<uint8_t>(color.y * 255),
                  static_cast<uint8_t>(color.z * 255)};
    bulb.glow = 1;
    scene->addModel(&pole);
    scene->addModel(&bulb);
    lamps.emplace_back(bulb.position, 13.0f, color, 1.5f);
    lamps.back().setShadows(true);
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
    for (Thing &thing : things)
      scene->removeModel(&thing.model);
    player.reset();
    things.clear();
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

    // góc tường để thử camera né
    // hai màu khác nhau để thấy ánh sáng hắt
    addSolid(Vec3(0.4f, 4, 9), {232, 60, 48}, Vec3(5.2f, 2, 16.5f));
    addSolid(Vec3(9, 4, 0.4f), {60, 190, 90}, Vec3(0.5f, 2, 20.8f));

    // dốc và bậc thang cho người đi
    addSolid(Vec3(3, 0.4f, 7), {214, 226, 200}, Vec3(14, 1.1f, 8), Quat::around(Vec3(1, 0, 0), 0.42f));
    for (int i = 0; i < 8; i++)
      addSolid(Vec3(3, 0.3f * (i + 1), 0.6f), {232, 214, 200}, Vec3(17.5f, 0.15f * (i + 1), 11 - i * 0.6f));

    player = std::make_unique<Character>(*physics, Vec3(0, 0.1f, 14));
    rig.yaw = 0;
    rig.pitch = -0.12f;
    rig.cut();
    facing = 0;
    walk = Vec3();
    sceneThings = things.size();
  }

  // Chém: tới lúc lưỡi kiếm quét qua thì hất văng những gì ở trước mặt
  void updateSword(const Input &input) {
    if (input.wasPressed(Key::F) && !knight->isPlayingOver()) {
      const Vec3 aim = camera.getForward();
      facing = std::atan2(-aim.x, -aim.z);
      knight->playOver("1H_Melee_Attack_Slice_Diagonal", "spine", 1.4f);
      swordLanded = false;
    }
    if (swordLanded || knight->getOverTime() < 0.45f)
      return;
    swordLanded = true;
    const Vec3 forward(-std::sin(facing), 0, -std::cos(facing));
    const Vec3 chest = player->getPosition() + Vec3(0, 0.9f, 0);
    for (Thing &thing : things) {
      if (!thing.loose || thing.body == NO_BODY)
        continue;
      const Vec3 way = physics->getPosition(thing.body) - chest;
      const float distance = std::sqrt(Vec3::multi(way, way));
      if (distance < 2.0f && Vec3::multi(way, forward) > distance * 0.4f)
        physics->setVelocity(thing.body, forward * 7 + Vec3(0, 2.5f, 0));
    }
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
    if (things.size() > sceneThings + 60) { // bắn nhiều quá thì dọn viên cũ nhất đã nằm xa
      Thing &old = things[sceneThings];
      scene->removeModel(&old.model);
      physics->remove(old.body);
      old.body = NO_BODY;
      old.model.mesh = nullptr;
      sceneThings++;
    }
  }

public:
  void start(Engine &engine) override {
    scene = &engine.render.getScene();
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
    night = engine.option("--night").has_value();
    torchOn = night;
    camera.aspect = engine.getAspect();
    scene->set_camera(&camera);
    bulbMesh = std::make_shared<Mesh>(Mesh::createSphere(1, 20));
    knight = std::make_unique<AnimatedModel>(loadModelFile(assetPath("knight.glb")));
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
    const Vec3 velocity = player->getVelocity();
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    airTime = player->isOnGround() ? 0 : airTime + seconds;
    if (airTime > 0.12f) // hụt chân một chút khi xuống bậc thì chưa tính là nhảy
      knight->play("Jump_Idle", 0.12f);
    else if (speed > 2.5f)
      knight->play("Running_A", 0.15f, true, std::clamp(speed / 3.4f, 0.9f, 2.0f));
    else if (speed > 0.4f)
      knight->play("Walking_A", 0.2f, true, std::clamp(speed / 1.1f, 0.6f, 2.0f));
    else
      knight->play("Idle", 0.2f);
    knight->position = player->getPosition();
    knight->orientation = Quat::around(Vec3(0, 1, 0), facing + 3.1415927f); // file quay mặt về +z
    knight->setVisible(rig.getShownDistance() > 0.9f); // gần quá thì chỉ thấy lưng
    knight->update(seconds);
  }

  void updateLights(Engine &engine) {
    if (engine.input.wasPressed(Key::N)) {
      night = !night;
      setNight(engine);
    }
    if (engine.input.wasPressed(Key::L)) {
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
    if (input.wasPressed(Key::V))
      behind = !behind;
    if (input.getWheel() != 0 && behind)
      viewDistance = std::clamp(viewDistance - input.getWheel() * 0.7f, 1.5f, 12.0f);
    rig.distance = behind ? viewDistance : 0;
    rig.shoulder = Vec3(0.55f, 0.25f, 0);
    rig.zoom = input.isDown(Key::C) ? 3.0f : 1.0f;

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
    if (input.wasPressed(Key::R))
      build();
    const auto axis = [&](Key positive, Key negative) {
      return static_cast<float>(input.isDown(positive) - input.isDown(negative));
    };
    rig.turn(-axis(Key::Right, Key::Left) * 0.03f - input.getMouseX() * 0.003f,
             axis(Key::Up, Key::Down) * 0.03f - input.getMouseY() * 0.003f);

    const Vec3 forward(-std::sin(rig.yaw), 0, -std::cos(rig.yaw));
    const Vec3 right(std::cos(rig.yaw), 0, -std::sin(rig.yaw));
    const Vec3 wanted = (forward * axis(Key::W, Key::S) + right * axis(Key::D, Key::A)).normalize() *
                        (input.isDown(Key::Ctrl) ? 7.5f : 4.5f);
    walk = walk + (wanted - walk) * (player->isOnGround() ? 0.25f : 0.05f);
    player->move(walk, input.isDown(Key::Space) ? 5.0f : 0, engine.step);
    if (player->getPosition().y < -20)
      player->teleport(Vec3(0, 0.1f, 14));

    if (input.wasPressed(Key::MouseLeft) || input.wasPressed(Key::Q))
      shoot(true);
    if (input.wasPressed(Key::MouseRight) || input.wasPressed(Key::E))
      shoot(false);
    updateSword(input);
    physics->step(engine.step);
    moveAvatar(engine.step);
    moveCamera(input, engine.step);
    updateLights(engine);
  }
};

int main(int argc, char **argv) {
  PhysicsDemo game;
  GameConfig config;
  config.title = L"Vật lý";
  return runGame(argc, argv, config, game);
}

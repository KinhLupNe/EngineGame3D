// Bài thử cho chỗ giáp giữa engine và game: vật lý theo màn, hành vi của vật, đổi màn, lưu ván, phím,
// tiếng, động tác đè. Phần lớn là những lỗi tìm ra lúc đối chiếu engine với sách.
#include "engine/anim/AnimatedModel.h"
#include "engine/app/Game.h"
#include "engine/editor/ToolWindow.h"
#include "engine/physics/StageBodies.h"
#include "engine/platform/FixedStep.h"
#include "engine/platform/Log.h"
#include "engine/platform/Parallel.h"
#include "engine/render/DayCycle.h"
#include <atomic>
#include <cstdio>
#include <deque>
#include <fstream>
#include <thread>

#undef near // windows.h chiếm mất tên này

static int failures = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "[ok]  " : "[HỎNG]", name);
  if (!ok)
    failures++;
}

struct TempFolder {
  std::filesystem::path path = std::filesystem::temp_directory_path() / "enginegame3d_world";

  TempFolder() {
    clean();
    std::filesystem::create_directories(path);
  }

  ~TempFolder() { clean(); }

  void clean() const {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

static bool near(float a, float b, float allowed) { return std::abs(a - b) <= allowed; }
static float lengthOf(const Vec3 &v) { return std::sqrt(Vec3::multi(v, v)); }

static const float STEP = 1 / 60.0f;

static BodySettings moving(Motion motion) {
  BodySettings settings;
  settings.motion = motion;
  return settings;
}

static BodyId addFloor(PhysicsWorld &world) { return world.add(Shape::box(Vec3(60, 1, 60)), Vec3(0, -0.5f, 0), {}, moving(Motion::FIXED)); }

static void run(PhysicsWorld &world, int steps) {
  for (int i = 0; i < steps; i++)
    world.step(STEP);
}

static void testPhysicsEdges() {
  {
    PhysicsWorld world;
    addFloor(world);
    const BodyId low = world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 0.5f, 0)), high = world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 1.5f, 0));
    run(world, 200);
    const bool asleep = world.getAwakeCount() == 0;
    world.remove(low);
    run(world, 90);
    check("vật lý: gỡ thùng dưới thì thùng trên rơi xuống", asleep && near(world.getPosition(high).y, 0.5f, 0.05f));
  }
  {
    PhysicsWorld world;
    const BodyId lift = world.add(Shape::box(Vec3(3, 0.2f, 3)), Vec3(), {}, moving(Motion::GUIDED));
    const BodyId crate = world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 0.6f, 0));
    world.moveTo(lift, Vec3(0, 5, 0), {}, 2);
    run(world, 120);
    const float there = world.getPosition(lift).y;
    run(world, 120);
    check("vật lý: thang máy tới nơi thì dừng", near(there, 5, 0.02f) && near(world.getPosition(lift).y, 5, 0.02f));
    check("vật lý: thang máy chở được thùng", near(world.getPosition(crate).y, 5.6f, 0.05f));
  }
  {
    PhysicsWorld world;
    addFloor(world);
    std::vector<BodyId> tower;
    for (int i = 0; i < 10; i++)
      tower.push_back(world.add(Shape::box(Vec3(1, 1, 1)), Vec3(0, 0.5f + i, 0)));
    for (int i = 0; i < 300; i++)
      world.step(STEP * 2);
    check("vật lý: tua nhanh gấp đôi mà tháp không đổ", near(world.getPosition(tower.back()).y, 9.5f, 0.1f));
  }
  {
    PhysicsWorld world;
    addFloor(world);
    Mesh cube = Mesh::createBox(Vec3(1, 1, 1));
    const BodyId rock = world.add(Shape::hull(cube), Vec3(0, 3, 0));
    const BodyId table = world.add(Shape::compound({{Shape::box(Vec3(2, 0.2f, 2)), Vec3(0, 1, 0)}, {Shape::box(Vec3(0.2f, 1, 0.2f)), Vec3(0, 0.5f, 0)}}), Vec3(5, 1, 0));
    run(world, 200);
    check("vật lý: hình bọc kín và hình ghép đều rơi, nằm trên sàn",
          near(world.getPosition(rock).y, 0.5f, 0.05f) && world.getPosition(table).y < 0.6f && world.getPosition(table).y > -0.1f);
  }
}

static void testCharacter() {
  {
    PhysicsWorld world;
    addFloor(world);
    world.add(Shape::box(Vec3(1, 6, 20)), Vec3(3, 3, 0), {}, moving(Motion::FIXED));
    Character man(world, Vec3());
    for (int i = 0; i < 120; i++) {
      man.move(Vec3(4.5f, 0, 0), 0, STEP);
      world.step(STEP);
    }
    check("nhân vật: đẩy vào tường thì vận tốc là 0", std::abs(man.getVelocity().x) < 0.05f && man.isOnGround());
  }
  {
    PhysicsWorld world;
    addFloor(world);
    world.add(Shape::box(Vec3(9, 1, 9)), Vec3(0, 2.5f, 0), {}, moving(Motion::FIXED)); // trần cao 2 m, người cao 1,8
    Character man(world, Vec3());
    for (int i = 0; i < 20; i++) {
      man.move(Vec3(), 0, STEP);
      world.step(STEP);
    }
    int airborne = 0;
    for (int i = 0; i < 90; i++) {
      man.move(Vec3(), i == 0 ? 5.0f : 0, STEP);
      world.step(STEP);
      airborne += !man.isOnGround();
    }
    check("nhân vật: nhảy đụng trần thì rơi xuống ngay", airborne > 3 && airborne < 20);
  }
  {
    PhysicsWorld world;
    const BodyId raft = world.add(Shape::box(Vec3(6, 0.2f, 6)), Vec3(), {}, moving(Motion::GUIDED));
    Model shown;
    world.attach(raft, shown);
    Character man(world, Vec3(0, 0.1f, 0));
    float apart = 0;
    for (int i = 0; i < 200; i++) {
      shown.position.x += 5 * STEP; // game dời hình, thân đi theo và chở người
      man.move(Vec3(), i == 60 ? 5.0f : 0, STEP);
      world.step(STEP);
      if (i > 30)
        apart = (std::max)(apart, std::abs(man.getPosition().x - shown.position.x - (i > 30 ? 0 : 0)));
    }
    check("nhân vật: nhảy trên bệ đang chạy thì vẫn rơi xuống bệ", man.isOnGround() && apart < 0.6f);
    check("nhân vật: biết bệ dưới chân chạy nhanh cỡ nào", near(man.getGroundVelocity().x, 5, 0.1f) &&
                                                                near(man.getVelocity().x - man.getGroundVelocity().x, 0, 0.1f));
  }
}

struct World {
  TempFolder folder;
  Engine engine{{"--mute"}};
  Assets assets{folder.path};
  MaterialLibrary materials{assets};
  Stage stage{engine.render, assets, materials};
  PhysicsWorld physics;
  StageBodies bodies;

  World() { stage.start(); }

  StageObject &put(StageKind kind, const char *name, const Vec3 &position, StageBody body, const Vec3 &scale = Vec3(1, 1, 1)) {
    StageObject &object = stage.add(kind, name);
    object.model.position = position;
    object.model.scale = scale;
    object.body = body;
    return object;
  }

  // một bước đầy đủ như engine vẫn làm
  void step(auto work) {
    engine.step = STEP;
    stage.beginStep();
    stage.runBehaviors(engine);
    work();
    bodies.update(physics, stage);
    physics.step(STEP);
    bodies.tellZones(physics, stage);
    stage.endStep(engine);
    stage.update(STEP);
  }

  void step() {
    step([] {});
  }
};

static void testStageMotion() {
  World w;
  w.put(StageKind::BOX, "sàn", Vec3(0, -0.5f, 0), StageBody::FIXED, Vec3(60, 1, 60));
  StageObject &lift = w.put(StageKind::BOX, "thang máy", Vec3(0, 0.1f, 0), StageBody::GUIDED, Vec3(3, 0.2f, 3));
  StageObject &crate = w.put(StageKind::BOX, "thùng", Vec3(0, 0.7f, 0), StageBody::FREE);
  StageObject &rail = w.put(StageKind::BOX, "lan can", Vec3(1.4f, 0.6f, 0), StageBody::FIXED, Vec3(0.2f, 1, 3));
  rail.model.attachTo(lift.model);
  rail.model.position = Vec3(0.45f, 3, 0);
  rail.model.scale = Vec3(0.05f, 5, 1);
  for (int i = 0; i < 120; i++)
    w.step([&] { lift.model.position.y += 3 * STEP; });
  check("màn: vật do code lái chở được thùng lên", near(crate.model.position.y, 6.7f, 0.1f));
  const auto hit = w.physics.castRay(Vec3(1.35f, 6.7f, 5), Vec3(0, 0, -1), 10);
  check("màn: vật gắn vào thang máy thì va chạm đi theo", hit && w.bodies.get(rail) == hit->body && w.bodies.get(rail) == w.bodies.get(lift));

  // vùng phát hiện gắn vào lính canh do code dời
  StageObject &guard = w.put(StageKind::GROUP, "lính canh", Vec3(20, 1, 0), StageBody::NONE);
  StageObject &eye = w.put(StageKind::ZONE, "mắt", Vec3(), StageBody::NONE, Vec3(2, 2, 2));
  eye.model.attachTo(guard.model);
  StageObject &apple = w.put(StageKind::BALL, "táo", Vec3(10, 0.5f, 0), StageBody::FREE);
  int entered = 0;
  for (int i = 0; i < 180; i++)
    w.step([&] {
      guard.model.position.x -= 5 * STEP;
      for (const auto &event : w.physics.getZoneEvents())
        entered += event.entered && w.bodies.find(w.stage, event.zone) == &eye && w.bodies.find(w.stage, event.body) == &apple;
    });
  check("màn: vùng cảm ứng gắn vào vật di chuyển thì đi theo", entered == 1);

  // vật treo trên thùng rơi tự do dính liền với thùng
  StageObject &box = w.put(StageKind::BOX, "hòm", Vec3(-10, 6, 0), StageBody::FREE);
  StageObject &lid = w.put(StageKind::BOX, "nắp", Vec3(0, 0.6f, 0), StageBody::FIXED, Vec3(1, 0.2f, 1));
  lid.model.attachTo(box.model);
  for (int i = 0; i < 200; i++)
    w.step();
  const auto top = w.physics.castRay(Vec3(-10, 5, 0), Vec3(0, -1, 0), 10);
  check("màn: nắp gắn vào hòm thì rơi cùng hòm", near(box.model.position.y, 0.5f, 0.05f) && top && near(top->point.y, 1.2f, 0.06f));

  StageObject &ice = w.put(StageKind::BOX, "cục đá", Vec3(-20, 0.5f, 0), StageBody::FREE);
  StageObject &wood = w.put(StageKind::BOX, "khúc gỗ", Vec3(-20, 0.5f, 5), StageBody::FREE);
  ice.friction = 0;
  w.step();
  for (const StageObject *object : {&ice, &wood})
    w.physics.setVelocity(w.bodies.get(*object), Vec3(0, 0, -4));
  for (int i = 0; i < 60; i++)
    w.step();
  check("màn: vật trơn thì trượt xa hơn", lengthOf(ice.model.position - Vec3(-20, 0.5f, 0)) > lengthOf(wood.model.position - Vec3(-20, 0.5f, 5)) + 1);
}

static std::vector<std::string> diary;

class Coin : public Behavior {
  int age = 0;

  void start(Engine &) override { diary.push_back("start " + std::to_string(self->note("giá").whole())); }

  void update(Engine &) override { age++; }

  void visited(Engine &, const Visit &visit) override {
    if (visit.entered && visit.name == "người chơi")
      diary.push_back("nhặt"), taken = true;
  }

  void heard(Engine &, const std::string &name, const Data &data) override { diary.push_back(name + " " + data.text()); }

  Data save() const override {
    Data data;
    data["age"] = age;
    return data;
  }

  void load(const Data &data) override {
    age = data["age"].whole();
    diary.push_back("nhớ " + std::to_string(age));
  }

public:
  bool taken = false;
};

static void testBehaviors() {
  World w;
  w.stage.behave<Coin>("xu", {{"giá", 1}});
  for (int i = 0; i < 3; i++) {
    StageObject &coin = w.put(StageKind::ZONE, "xu", Vec3(i * 3.0f, 0.5f, 0), StageBody::NONE);
    coin.type = "xu";
  }
  w.stage.find("xu 2")->notes["giá"] = 5;
  StageObject &ball = w.put(StageKind::BALL, "người chơi", Vec3(0, 0.5f, 0), StageBody::GUIDED, Vec3(0.5f, 0.5f, 0.5f));
  diary.clear();
  w.step();
  w.step();
  check("hành vi: mỗi vật một hành vi riêng, đọc được ghi chú riêng và mặc định",
        std::count(diary.begin(), diary.end(), "start 1") == 2 && std::count(diary.begin(), diary.end(), "start 5") == 1);
  check("hành vi: vùng của nó có ai vào thì được báo tên", std::count(diary.begin(), diary.end(), "nhặt") == 1);

  const int notes = static_cast<int>(w.stage.find("xu 3")->notes.size());
  (void)w.stage.find("xu 3")->note("không có");
  check("ghi chú: đọc thì không tự sinh thêm", static_cast<int>(w.stage.find("xu 3")->notes.size()) == notes);

  diary.clear();
  w.step([&] {
    w.stage.sendAll("trời tối");
    w.stage.send(w.stage.find("xu 3")->id, "riêng", "thư");
  });
  check("hành vi: gửi tin cho tất cả, cho một vật, và game cũng nghe được",
        std::count(diary.begin(), diary.end(), "trời tối ") == 3 && std::count(diary.begin(), diary.end(), "riêng thư") == 1 &&
            w.stage.getEvents().size() == 1 && w.stage.getEvents()[0].name == "trời tối");

  // xóa ngay trong vòng lặp
  const StageRef ref = w.stage.refOf(*w.stage.find("xu"));
  w.step([&] {
    for (size_t i = 0; i < w.stage.getObjects().size(); i++)
      if (w.stage.getObjects()[i]->type == "xu")
        w.stage.remove(w.stage.getObjects()[i]->id);
  });
  check("màn: xóa trong vòng lặp không bỏ sót", w.stage.getObjects().size() == 1 && w.stage.find(ref) == nullptr && w.stage.find("người chơi") == &ball);

  bool refused = false;
  w.stage.beginStep();
  try {
    w.stage.clear();
  } catch (const std::logic_error &) {
    refused = true;
  }
  w.stage.abandonStep();
  check("màn: đang giữa bước mà đòi dọn màn thì báo lỗi rõ ràng", refused);
}

static void testProgress() {
  World w;
  w.stage.behave<Coin>("xu");
  for (int i = 0; i < 3; i++)
    w.put(StageKind::BOX, "xu", Vec3(i * 3.0f, 0.5f, 0), StageBody::NONE).type = "xu";
  w.put(StageKind::BOX, "cửa", Vec3(0, 1, 9), StageBody::NONE);
  w.stage.save("man.json");
  w.stage.load("man.json");
  const StageRef old = w.stage.refOf(*w.stage.find("cửa"));
  for (int i = 0; i < 10; i++)
    w.step();
  w.step([&] {
    w.stage.remove(w.stage.find("xu 2")->id);
    w.stage.find("cửa")->model.position.y = 4;
    w.stage.find("cửa")->notes["mở"] = true;
    w.stage.add(StageKind::BALL, "bóng rơi ra").model.position = Vec3(1, 2, 3);
  });
  const Data save = Data::fromText(w.stage.progress().toText());
  check("ván lưu: chỉ ghi chỗ khác so với màn", save["gone"].size() == 1 && save["changed"].size() == 1 && save["added"].size() == 1 &&
                                                    save.toText().size() < w.stage.toData().toText().size());

  // người làm game sửa màn sau khi người chơi đã lưu
  w.stage.load("man.json");
  w.stage.find("xu 3")->model.position.y = 7;
  w.put(StageKind::BOX, "tường mới", Vec3(), StageBody::NONE);
  w.stage.save("man.json");

  diary.clear();
  const bool opened = w.stage.resume(save);
  w.step();
  const StageObject *door = w.stage.find("cửa"), *ball = w.stage.find("bóng rơi ra");
  check("ván lưu: mở lại đúng như lúc lưu", opened && !w.stage.find("xu 2") && w.stage.find("xu") && door && door->model.position.y == 4 &&
                                                door->note("mở").flag() && ball && ball->model.position == Vec3(1, 2, 3));
  check("ván lưu: chỗ mới sửa trong màn vẫn có mặt", w.stage.find("tường mới") && w.stage.find("xu 3")->model.position.y == 7);
  check("ván lưu: hành vi nhớ lại được", std::count(diary.begin(), diary.end(), "nhớ 11") == 2);
  check("màn: giữ vật của màn cũ thì sang màn mới tìm không ra nhầm", w.stage.find(old) == nullptr);
  check("ván lưu: bản lúc dựng không bị lẫn", w.stage.getDesign()["objects"].size() == 5);
}

static void testInput() {
  Input input;
  for (int i = 0; i < 12; i++)
    input.turnWheel(30);
  check("phím: bàn di cuộn từng mẩu nhỏ vẫn cộng đủ nấc", input.getWheel() == 3);
  input.endStep();
  input.setKey(Key::Space, true);
  input.setKey(Key::Space, false);
  check("phím: chạm nhanh giữa hai bước vẫn tính là đã bấm", input.isDown(Key::Space));
  input.endStep();
  check("phím: rồi thôi", !input.isDown(Key::Space));

  int ran = 0;
  bool caught = false;
  try {
    parallelFor(1000, [&](int first, int) {
      if (first > 100)
        throw std::runtime_error("lỗi trong việc chia nhân");
    });
  } catch (const std::runtime_error &) {
    caught = true;
  }
  std::atomic<int> total = 0;
  for (int i = 0; i < 200; i++)
    parallelFor(1000, [&](int first, int last) { total += last - first; });
  check("chia nhân: lỗi bên trong thì ném ra ngoài, lần sau vẫn chạy đủ", caught && total == 200'000 && ran == 0);
}

static void testVoices() {
  Audio audio(Audio::Output::NONE);
  audio.setListener(Vec3(), Vec3(0, 0, -1));
  auto tone = std::make_shared<Sound>();
  for (int i = 0; i < 48000 * 3; i++)
    tone->samples.push_back(0.5f * std::sin(i * 6.2831853f * 440 / 48000));
  const auto peak = [&](int frames) {
    float most = 0;
    for (const float sample : audio.mix(frames))
      most = (std::max)(most, std::abs(sample));
    return most;
  };
  const VoiceId speech = audio.play(tone);
  for (int i = 0; i < 80; i++)
    audio.playAt(tone, Vec3(200, 0, 0));
  check("tiếng: nhiều tiếng ở xa không cắt được lời thoại", audio.isPlaying(speech) && audio.getVoiceCount() == 64);
  audio.stopAll();
  audio.update(0.1f);

  for (int i = 0; i < 6; i++)
    audio.play(tone);
  const float loud = peak(4800);
  check("tiếng: cộng lại quá to thì ép xuống chứ không vỡ", loud <= 1 && loud > 0.8f);
  audio.stopAll();
  audio.update(0.1f);
  peak(24000); // nhả hết

  const VoiceId world = audio.playAt(tone, Vec3(0, 0, -1));
  peak(4800);
  audio.setPaused(true);
  peak(4800);
  const float silent = peak(4800);
  audio.play(tone);
  peak(960);
  const float click = peak(4800);
  audio.stopAll();
  audio.setPaused(false);
  check("tiếng: tạm dừng thì thế giới im, nút bấm trong menu vẫn kêu", silent < 0.001f && click > 0.3f && !audio.isPlaying(world));

  audio.update(0.1f);
  PlaySettings talk;
  talk.group = "lời thoại";
  audio.setGroupVolume("lời thoại", 0.2f);
  audio.play(tone, talk);
  peak(4800);
  const float quiet = peak(4800);
  const auto groups = audio.getGroups();
  check("tiếng: chỉnh âm lượng riêng từng nhóm", near(quiet, 0.1f, 0.02f) && std::count(groups.begin(), groups.end(), "lời thoại") == 1);
}

static void testOverlay() {
  AnimatedModel knight(loadModelFile(KNIGHT_FILE));
  knight.play("Idle");
  knight.update(0.5f);
  const auto hand = [&] { return knight.getBonePosition("handslot.r"); };
  const auto biggest = [&](int steps) {
    float most = 0;
    for (int i = 0; i < steps; i++) {
      const Vec3 before = hand();
      knight.update(STEP);
      most = (std::max)(most, lengthOf(hand() - before));
    }
    return most;
  };
  knight.playOver("1H_Melee_Attack_Chop", "spine");
  const float normal = biggest(25);
  knight.playOver("1H_Melee_Attack_Chop", "spine");
  const float again = biggest(12);
  check("động tác đè: chém liên tiếp thì tay không giật", normal > 0.02f && again < 0.2f);
  biggest(120);
  check("động tác đè: xong thì tự nhả", !knight.isPlayingOver());

  knight.playOver("Blocking", "spine", 1, true);
  biggest(400);
  const bool held = knight.isPlayingOver();
  knight.stopOver();
  const float release = biggest(40);
  check("động tác đè: giơ khiên giữ được mãi, nhả thì êm", held && !knight.isPlayingOver() && release < 0.12f);

  knight.play("Hit_A", 0, false);
  biggest(120);
  const bool done = knight.isFinished();
  knight.replay("Hit_A");
  check("động tác: trúng đòn lần hai thì làm lại được", done && !knight.isFinished());

  // mảnh vừa cho hiện phải nằm đúng tay ngay
  knight.showPart("1H_Sword", false);
  knight.update(STEP);
  knight.showPart("1H_Sword", true);
  const Vec3 shown = knight.getPart("1H_Sword").mesh->vertices[0].positon;
  knight.update(0);
  check("mô hình: cho hiện một mảnh thì nó ở đúng chỗ ngay", lengthOf(shown - knight.getPart("1H_Sword").mesh->vertices[0].positon) < 0.02f);
}

static void testMirror() {
  const TempFolder folder;
  const Mesh cube = Mesh::createCube(1, 1, 1);
  std::vector<float> places;
  for (const Vertex &v : cube.vertices)
    places.insert(places.end(), {v.positon.x, v.positon.y, v.positon.z});
  std::ofstream(folder.path / "m.bin", std::ios::binary)
      .write(reinterpret_cast<const char *>(places.data()), places.size() * 4)
      .write(reinterpret_cast<const char *>(cube.indices.data()), cube.indices.size() * 4);
  const auto outward = [&](const char *node) {
    std::ofstream(folder.path / "m.gltf")
        << R"({"asset":{"version":"2.0"},"nodes":[{"mesh":0,)" << node << R"(}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":)" << cube.vertices.size() << R"(,"type":"VEC3","min":[-1,-1,-1],"max":[1,1,1]},
        {"bufferView":1,"componentType":5125,"count":)" << cube.indices.size() << R"(,"type":"SCALAR"}],"bufferViews":[{"buffer":0,"byteLength":)"
        << places.size() * 4 << R"(},{"buffer":0,"byteOffset":)" << places.size() * 4 << R"(,"byteLength":)" << cube.indices.size() * 4
        << R"(}],"buffers":[{"uri":"m.bin","byteLength":)" << places.size() * 4 + cube.indices.size() * 4 << "}]}";
    AnimatedModel model(loadModelFile(folder.path / "m.gltf"));
    const Mesh &mesh = *model.getParts()[0].mesh;
    Vec3 middle;
    for (const Vertex &v : mesh.vertices)
      middle = middle + v.positon * (1.0f / mesh.vertices.size());
    int count = 0;
    for (size_t k = 0; k < mesh.indices.size(); k += 3) {
      const Vec3 &a = mesh.vertices[mesh.indices[k]].positon, &b = mesh.vertices[mesh.indices[k + 1]].positon, &c = mesh.vertices[mesh.indices[k + 2]].positon;
      count += Vec3::multi((b - a) * (c - b), a + b + c - middle * 3) > 0;
    }
    return count == static_cast<int>(mesh.indices.size() / 3);
  };
  check("mô hình: lật gương thì mặt ngoài vẫn quay ra ngoài",
        outward(R"("scale":[1,1,1])") && outward(R"("scale":[-1,1,1])") && outward(R"("scale":[-1,2,-1])") &&
            outward(R"("matrix":[-1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1])"));
}

static void testSmokeBehindGlass() {
  Render render(64, 36);
  render.setBackground({0, 0, 0});
  Camera eye(Vec3(0, 0, 5), 0, 0, 0.1f, 100, 16 / 9.0f);
  render.getScene().set_camera(&eye);
  Model pane(Vec3(0, 0, 2), std::make_shared<Mesh>(Mesh::createQuad(8, 8)));
  pane.mesh->textures = std::make_shared<std::vector<Texture>>(1, Texture(1, {Texel{{40, 80, 255}, 230}}));
  pane.glow = 1;
  Particles::Settings puff = Particles::smoke();
  puff.colorStart = puff.colorEnd = {255, 0, 0};
  puff.glow = 1;
  puff.alphaStart = puff.alphaEnd = 1;
  puff.fadeIn = 0;
  puff.sizeStart = puff.sizeEnd = 1.5f;
  Particles smoke(puff);
  render.getScene().addModel(&pane);
  render.getScene().addParticles(&smoke);
  const auto middle = [&](float z) {
    smoke = Particles(puff);
    smoke.position = Vec3(0, 0, z);
    smoke.burst(20);
    render.drawFrame();
    return render.getFrameBuffer().at(32, 18);
  };
  const Pixel behind = middle(-3), front = middle(3.5f);
  check("vẽ: khói sau tấm kính thì nằm sau, khói trước kính thì nằm trước", behind.b > 200 && behind.r < 160 && front.r > 200 && front.b < 160);
}

static void testTuning() {
  Tuning tuning;
  const float first = tuning.get("lực nhảy", 5, 0, 15);
  tuning.get("tốc độ", 3, 0, 9);
  tuning.set("lực nhảy", 8);
  const Data saved = tuning.toData();
  Tuning later;
  later.fromData(Data::fromText(saved.toText()));
  check("chỉnh số: chỉ lưu số đã kéo, mở lại vẫn còn", first == 5 && saved.size() == 1 && later.get("lực nhảy", 5, 0, 15) == 8 &&
                                                           later.get("tốc độ", 4, 0, 9) == 4);
}

// Lúc chơi và lúc dò tia phải ra cùng một cảnh, không thì đèn chỉnh đẹp bên này sang bên kia lại xấu
static void testSameLight() {
  const auto box = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  const auto ball = std::make_shared<Mesh>(Mesh::createSphere(0.5f, 24));
  const auto compare = [&](const char *name, float hour, float allowed, auto build) {
    Render render(64, 36);
    Camera eye(Vec3(0, 2, 8), 0, -0.15f, 0.1f, 200, 16 / 9.0f);
    std::deque<Model> models;
    std::deque<PointLight> lamps;
    const auto put = [&](const std::shared_ptr<Mesh> &mesh, const Vec3 &position, const Vec3 &scale, const Color &color) -> Model & {
      Model &model = models.emplace_back(position, mesh);
      model.scale = scale;
      model.color = color;
      render.getScene().addModel(&model);
      return model;
    };
    render.getScene().set_camera(&eye);
    if (hour >= 0) {
      setTimeOfDay(render, hour);
    } else { // tối đen, chỉ có đèn
      render.getShader().getDistantLight().setIntensity(0);
      render.getShader().setAmbientLight(AmbientLight(Vec3(), Vec3()));
    }
    render.setBounce(1);
    build(put, lamps, eye, render);
    for (PointLight &lamp : lamps) {
      lamp.setShadows(true);
      render.getScene().addLight(&lamp);
    }
    const auto brightness = [&] {
      double sum = 0;
      for (const Pixel &p : render.getFrameBuffer().getPixels())
        sum += (p.r + p.g + p.b) / 3.0;
      return static_cast<float>(sum / render.getFrameBuffer().getPixels().size());
    };
    for (int i = 0; i < 40; i++)
      render.drawFrame();
    const float normal = brightness();
    render.startPhoto(false);
    for (int i = 0; i < 16; i++)
      render.drawFrame();
    const float traced = brightness();
    const bool same = near(normal, traced, allowed);
    if (!same)
      std::printf("        thường %.1f, dò tia %.1f\n", normal, traced);
    check(name, same);
  };
  const Color GREY{150, 150, 150}, WHITE{255, 255, 255};
  compare("cùng ánh sáng: thùng ngoài nắng", 9, 6, [&](auto put, auto &, Camera &, Render &) {
    put(box, Vec3(0, -0.5f, 0), Vec3(80, 1, 80), GREY);
    for (int i = 0; i < 5; i++)
      put(box, Vec3(i * 1.8f - 4, 0.5f, -i % 3 * 1.5f), Vec3(1, 1, 1), {static_cast<uint8_t>(200 - i * 25), 110, 90});
  });
  compare("cùng ánh sáng: hai đèn chồng lên nhau", -1, 5, [&](auto put, auto &lamps, Camera &, Render &) {
    put(box, Vec3(0, -0.5f, 0), Vec3(80, 1, 80), WHITE);
    lamps.emplace_back(Vec3(-1, 3, 0), 10.0f, Vec3(1, 0.7f, 0.4f), 1.0f);
    lamps.emplace_back(Vec3(1, 3, 0), 10.0f, Vec3(1, 0.7f, 0.4f), 1.0f);
  });
  compare("cùng ánh sáng: quả cầu bóng dưới đèn", -1, 5, [&](auto put, auto &lamps, Camera &, Render &) {
    put(ball, Vec3(0, 1.2f, 0), Vec3(4, 4, 4), {180, 40, 40}).gloss = 0.6f;
    lamps.emplace_back(Vec3(3, 5, 5), 16.0f, Vec3(1, 1, 1), 1.2f);
  });
  compare("cùng ánh sáng: sương mù", 12, 4, [&](auto put, auto &, Camera &, Render &render) {
    put(box, Vec3(0, -0.5f, 0), Vec3(80, 1, 80), {40, 30, 20});
    render.setFog(2, 14);
  });
  compare("cùng ánh sáng: phòng kín giữa trưa thì tối", 12, 3, [&](auto put, auto &, Camera &eye, Render &) {
    eye.pos = Vec3(0, 1.5f, 3);
    put(box, Vec3(0, -0.5f, 0), Vec3(80, 1, 80), GREY);
    put(box, Vec3(0, 3.5f, 0), Vec3(12, 1, 12), GREY);
    for (const float side : {-5.0f, 5.0f}) {
      put(box, Vec3(side, 1.5f, 0), Vec3(1, 3, 11), GREY);
      put(box, Vec3(0, 1.5f, side), Vec3(11, 3, 1), GREY);
    }
  });
}

// Hồ nước sâu 4 mét: gỗ nổi, thép chìm, người bơi, nước chảy thì cuốn đồ theo
static void testWater() {
  PhysicsWorld world;
  addFloor(world);
  world.addWater(Vec3(0, 2, 0), Vec3(30, 4, 30));
  world.addWater(Vec3(40, 2, 0), Vec3(20, 4, 30), Vec3(1.5f, 0, 0));
  const auto drop = [&](float mass, const Vec3 &at, float floats = 1) {
    BodySettings settings = moving(Motion::FREE);
    settings.mass = mass;
    settings.floats = floats;
    return world.add(Shape::box(Vec3(1, 1, 1)), at, {}, settings);
  };
  const BodyId wood = drop(400, Vec3(-3, 6, 0)), steel = drop(4000, Vec3(3, 6, 0)), forced = drop(400, Vec3(6, 6, 0), 0), drifting = drop(400, Vec3(36, 5, 0));
  Character swimmer(world, Vec3(0, 1, 6));
  for (int i = 0; i < 60 * 8; i++) {
    swimmer.move(Vec3(), 0, STEP);
    world.step(STEP);
  }
  check("nước: gỗ nổi, chìm chừng bốn phần mười", near(world.getPosition(wood).y, 4.1f, 0.12f));
  check("nước: thép chìm xuống đáy", world.getPosition(steel).y < 0.6f);
  check("nước: floats = 0 thì nhẹ mấy cũng chìm", world.getPosition(forced).y < 0.6f);
  check("nước: chảy thì cuốn đồ theo", world.getPosition(drifting).x > 40);
  check("nước: người tự nổi, đầu trên mặt nước", swimmer.isSwimming() && near(swimmer.getPosition().y, 4 - 1.8f * 0.74f, 0.15f));
  check("nước: hỏi độ sâu", near(world.getWaterDepth(Vec3(0, 1, 0)), 3, 1e-3f) && world.getWaterDepth(Vec3(0, 5, 0)) == 0 && world.getWaterDepth(Vec3(20, 1, 0)) == 0);
  world.setAwake(drifting, false); // cho ngủ thì nước cũng để yên, gọi dậy thì lại trôi
  const float place = world.getPosition(drifting).x;
  for (int i = 0; i < 30; i++)
    world.step(STEP);
  const bool still = !world.isAwake(drifting) && world.getPosition(drifting).x == place;
  world.setAwake(drifting, true);
  for (int i = 0; i < 30; i++)
    world.step(STEP);
  check("cho vật ngủ thì đứng yên, gọi dậy thì chạy tiếp", still && world.getPosition(drifting).x > place + 0.05f);
  const float before = swimmer.getPosition().x;
  for (int i = 0; i < 60; i++) {
    swimmer.move(Vec3(4, 0, 0), 0, STEP);
    world.step(STEP);
  }
  check("nước: bơi chậm hơn chạy", near(swimmer.getPosition().x - before, 2.4f, 0.3f));
  world.add(Shape::box(Vec3(4, 4.3f, 4)), Vec3(0, 2.15f, 12), {}, moving(Motion::FIXED)); // bờ cao hơn mặt nước ba tấc
  world.add(Shape::box(Vec3(4, 6, 4)), Vec3(-10, 3, 12), {}, moving(Motion::FIXED));      // bờ cao hai mét
  Character climber(world, Vec3(0, 2.7f, 7)), blocked(world, Vec3(-10, 2.7f, 7));
  for (int i = 0; i < 60 * 3; i++) {
    climber.move(Vec3(0, 0, i < 120 ? 4.0f : 0.0f), 0, STEP);
    blocked.move(Vec3(0, 0, i < 120 ? 4.0f : 0.0f), 0, STEP);
    world.step(STEP);
  }
  check("nước: bơi vào bờ thấp thì tự trèo lên", climber.isOnGround() && !climber.isSwimming() && near(climber.getPosition().y, 4.3f, 0.06f));
  check("nước: bờ cao thì không trèo được", blocked.isSwimming() && blocked.getPosition().y < 3.5f);
}

// Vật chồng khít một chỗ rồi văng đi xa thì hộp của cây không được phình theo, không thì tia nào cũng vướng
static void testTreeStaysTight() {
  Scene scene;
  FragmentShader shader;
  const auto cube = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  std::deque<Model> things;
  for (int i = 0; i < 40; i++) // chồng khít nhau
    scene.addModel(&things.emplace_back(Vec3(), cube));
  for (int i = 0; i < 40; i++) // rải rác
    scene.addModel(&things.emplace_back(Vec3(i * 3.0f, 0, 5), cube));
  GpuWorld world;
  const auto worst = [&] { // lá to nhất và rộng nhất
    world.update(scene, shader, Sky(), 0, 0);
    std::pair<uint32_t, float> most{0u, 0.0f};
    for (const TreeNode &node : world.nodes.items)
      if (node.count > 0 && node.low.x < 1e29f) {
        const Vec3 size(node.high.x - node.low.x, node.high.y - node.low.y, node.high.z - node.low.z);
        most = {(std::max)(most.first, node.count), (std::max)({most.second, size.x, size.y, size.z})};
      }
    return most;
  };
  const auto before = worst();
  float widest = 0;
  for (int turn = 0; turn < 40; turn++) {
    things[turn].position = Vec3(100, 50, turn * 4.0f); // mỗi khung một vật nhảy đi
    widest = (std::max)(widest, worst().second);
  }
  check("cây dò tia: vật chồng khít cũng không dồn vào một lá", before.first <= 4);
  check("cây dò tia: vật nhảy đi xa thì hộp không phình", widest < 4);
}

// Vẽ thường, không dò tia: gương và thủy tinh vẫn phải soi được vật đang nằm trong khung hình
static void testReflections() {
  Render render(160, 90);
  render.getShader().setAmbientLight(AmbientLight(Vec3(1, 1, 1), Vec3(1, 1, 1)));
  render.disableShadows();
  Sky sky;
  sky.horizon = sky.zenith = {120, 160, 220};
  render.setSky(sky);
  Camera eye(Vec3(0, 1.5f, 6), 0, -0.1f, 0.1f, 80, 16 / 9.0f);
  Scene &scene = render.getScene();
  scene.set_camera(&eye);
  const auto cube = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  Model floor(Vec3(0, -0.5f, 0), cube), wall(Vec3(0, 1.5f, -6), cube);
  floor.scale = Vec3(12, 1, 12);
  floor.gloss = 1;
  wall.scale = Vec3(5, 3, 1);
  wall.color = {255, 30, 30};
  scene.addModel(&floor);
  scene.addModel(&wall);
  const auto redAt = [&](int x, int y) {
    const Color c = render.getFrameBuffer().at(x, y).color();
    return c.r > 90 && c.r > c.b * 1.5f;
  };
  render.drawFrame();
  int mirrored = 0;
  for (int y = 0; y < 45; y++)
    mirrored += redAt(80, y);
  scene.removeModel(&wall);
  render.drawFrame();
  int alone = 0;
  for (int y = 0; y < 45; y++)
    alone += redAt(80, y);
  check("phản chiếu: sàn gương soi bức tường đỏ", mirrored > 5 && alone == 0);

  // Gương thật thì thấy cả thứ ở sau lưng camera. Gương lồi thấy nó nhỏ hơn gương phẳng.
  scene.removeModel(&floor);
  Model behind(Vec3(0, 1.5f, 12), cube), glass(Vec3(0, 1.5f, 0), std::make_shared<Mesh>(Mesh::createQuad(4, 3)));
  behind.scale = Vec3(3, 3, 1);
  behind.color = {255, 30, 30};
  glass.gloss = 1;
  glass.mirror = true;
  scene.addModel(&behind);
  scene.addModel(&glass);
  const auto countRed = [&] {
    render.drawFrame();
    int count = 0;
    for (int y = 0; y < 90; y++)
      for (int x = 0; x < 160; x++)
        count += redAt(x, y);
    return count;
  };
  const int flat = countRed();
  glass.mirror = false;
  const int fake = countRed();
  glass.mirror = true;
  glass.mesh = std::make_shared<Mesh>(Mesh::createSphere(1.5f, 32));
  countRed(); // gương chậm một khung
  const int bulging = countRed();
  check("gương: soi được vật ở sau lưng camera", flat > 100 && fake == 0);
  check("gương lồi: hình nhỏ hơn gương phẳng", bulging > 10 && bulging < flat / 2);
  scene.removeModel(&behind);
  scene.removeModel(&glass);

  // tấm đỏ chỉ ở nửa trên, nhìn qua quả cầu thủy tinh thì nó nằm nửa dưới
  Model banner(Vec3(0, 7.5f, -10), cube), ball(Vec3(0, 1.0f, 0), std::make_shared<Mesh>(Mesh::createSphere(1, 24)));
  banner.scale = Vec3(30, 12, 1);
  banner.color = {255, 30, 30};
  ball.scale = Vec3(1.2f, 1.2f, 1.2f);
  ball.refraction = 1.5f;
  scene.addModel(&banner);
  scene.addModel(&ball);
  render.drawFrame();
  int high = 0, low = 0;
  for (int y = 0; y < 90; y++)
    for (int x = 72; x < 88; x++)
      if (std::hypot(x - 80.0f, y - 45.0f) < 11)
        (y > 45 ? high : low) += redAt(x, y);
  check("thủy tinh: cảnh sau lưng hiện ra lộn ngược", low > high * 2 && low > 20);
}

// Bóng của đèn đứng yên được giữ lại qua các khung. Vật quanh nó nhúc nhích thì phải tính lại, ra đúng như
// một bộ vẽ mới tinh.
static void testLampShadowReuse() {
  const auto cube = std::make_shared<Mesh>(Mesh::createBox(Vec3(1, 1, 1)));
  const auto shoot = [&](std::initializer_list<float> places, bool lampOn = true) {
    Render render(160, 90);
    render.setBounce(1);
    render.getShader().getDistantLight().setIntensity(0);
    Camera eye(Vec3(0, 6, 7), 0, -0.7f, 0.1f, 60, 16 / 9.0f);
    render.getScene().set_camera(&eye);
    Model floor(Vec3(0, -0.5f, 0), cube), block(Vec3(), cube);
    floor.scale = Vec3(20, 1, 20);
    PointLight lamp(Vec3(0, 3, 0), 12, Vec3(1, 1, 1), lampOn ? 1.5f : 0.0f);
    lamp.setShadows(true);
    render.getScene().addModel(&floor);
    render.getScene().addModel(&block);
    render.getScene().addLight(&lamp);
    for (const float x : places) {
      block.position = Vec3(x, 1.2f, 0);
      render.drawFrame();
    }
    std::vector<Pixel> out;
    for (int y = 0; y < 90; y++)
      for (int x = 0; x < 160; x++)
        out.push_back(render.getFrameBuffer().at(x, y));
    return out;
  };
  const auto differ = [](const std::vector<Pixel> &a, const std::vector<Pixel> &b) {
    int count = 0;
    for (size_t i = 0; i < a.size(); i++)
      count += std::abs(a[i].r - b[i].r) > 12;
    return count;
  };
  // vẽ nhiều khung ở chỗ mới cho ánh sáng hắt ổn định, rồi mới so
  const auto still = shoot({1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f}), moved = shoot({-1.5f, -1.5f, 1.5f, 1.5f, 1.5f, 1.5f});
  const auto other = shoot({-1.5f, -1.5f, -1.5f, -1.5f, -1.5f, -1.5f});
  check("bóng đèn: vật dời chỗ thì bóng theo ngay", differ(still, moved) < 30 && differ(still, other) > 300);
  check("bóng đèn: đèn độ sáng 0 thì coi như tắt", differ(still, shoot({1.5f, 1.5f}, false)) > 300);
}

// Mở hai cửa sổ công cụ trên một desktop ẩn, chuột nằm trên cửa sổ này trong lúc cửa sổ kia đang vẽ.
// Windows gửi tin cho cửa sổ dưới chuột ngay giữa chừng, nên mỗi cửa sổ phải giữ đúng giao diện của mình.
static void testToolWindows() {
  bool ready = false, kept = false;
  std::thread([&] {
    const HDESK desktop = CreateDesktopW(L"EngineGame3DTest", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop))
      return;
    try {
      ToolWindow first(L"Một", "thu-mot", 0, 0.3f, 0.3f), second(L"Hai", "thu-hai", 0, 0.3f, 0.3f);
      const HWND other = FindWindowW(L"EngineGame3D-thu-hai", nullptr);
      // desktop ẩn không có chuột thật, nên tự chọn một điểm và hỏi y như Dear ImGui vẫn hỏi
      const POINT mouse{200, 200};
      SetWindowPos(other, HWND_TOP, 100, 100, 300, 300, SWP_NOACTIVATE);
      ready = kept = other && WindowFromPoint(mouse) == other;
      for (int i = 0; i < 5; i++) {
        for (ToolWindow *window : {&first, &second})
          window->poll();
        ready = second.begin() && ready;
        second.end();
        ready = first.begin() && ready;
        ImGuiContext *const mine = ImGui::GetCurrentContext();
        WindowFromPoint(mouse);
        kept = kept && ImGui::GetCurrentContext() == mine;
        ImGui::SetCurrentContext(mine);
        first.end();
      }
    } catch (const std::exception &error) {
      std::printf("        %s\n", error.what());
      ready = false;
    }
    CloseDesktop(desktop);
  }).join();
  check("cửa sổ công cụ: mở được hai cái cùng lúc", ready);
  check("cửa sổ công cụ: chuột trên cửa sổ này không làm cửa sổ kia vẽ nhầm chỗ", ready && kept);
}

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const std::pair<const char *, void (*)()> TESTS[] = {
      {"vật lý", testPhysicsEdges}, {"nhân vật", testCharacter}, {"màn chuyển động", testStageMotion}, {"hành vi", testBehaviors},
      {"ván lưu", testProgress}, {"phím", testInput}, {"tiếng", testVoices}, {"động tác đè", testOverlay},
      {"lật gương", testMirror}, {"chỉnh số", testTuning}, {"cùng ánh sáng", testSameLight}, {"khói và kính", testSmokeBehindGlass},
      {"nước", testWater}, {"phản chiếu", testReflections}, {"cây dò tia", testTreeStaysTight}, {"bóng đèn", testLampShadowReuse}, {"cửa sổ công cụ", testToolWindows}};
  for (const auto &[name, test] : TESTS)
    try {
      test();
    } catch (const std::exception &error) {
      std::printf("[HỎNG] %s dừng giữa chừng: %s\n", name, error.what());
      failures++;
    }
  std::printf(failures ? "\n%d bài hỏng\n" : "\nTất cả đều đạt\n", failures);
  return failures != 0;
}

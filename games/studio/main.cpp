/**
 * Phòng dựng: game trống để dựng màn chơi bằng cửa sổ biên tập, cũng là khung mẫu cho game mới.
 * Chạy studio.exe là cửa sổ biên tập mở sẵn. Bấm Chạy để vào đi thử trong màn vừa dựng.
 *
 * Vật có kiểu vật lý thì chắn đường hoặc rơi được. Đặt một vật tên "người chơi" ở đâu thì vào
 * game đứng ở đó. --stage=ten.json để mở màn khác.
 *
 * Có sẵn ba hành vi để dùng thử, chọn ở mục Hành vi cuối bảng Thuộc tính. Xem engine/stage/Behavior.h.
 */
#include "engine/app/Game.h"
#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include "engine/scene/CameraRig.h"

// quay tròn tại chỗ, như đồng xu
class Spinner : public Behavior {
  void update(Engine &engine) override {
    self->model.orientation = Quat::around(Vec3(0, 1, 0), self->note("vòng mỗi giây").number() * 6.2831853f * engine.step) *
                              self->model.orientation;
  }
};

// Lên xuống đều đều. Vật phải chọn kiểu vật lý "code lái" thì mới chở được người.
class Lift : public Behavior {
  Vec3 home;
  float time = 0;

  void start(Engine &) override { home = self->model.position; }

  void update(Engine &engine) override {
    time += engine.step;
    const float half = (std::max)(0.1f, self->note("giây mỗi lượt").number());
    const float t = std::abs(std::remainder(time / half, 2.0f)); // 0 lên 1 rồi về 0
    self->model.position = home + Vec3(0, self->note("cao").number() * t * t * (3 - 2 * t), 0);
  }

  // chỗ xuất phát lấy theo ván lưu, vì lúc lưu có thể nó đang lơ lửng giữa chừng
  Data save() const override {
    Data data;
    data["home"] = home;
    data["time"] = time;
    return data;
  }

  void load(const Data &data) override {
    home = data["home"].vec3(home);
    time = data["time"].number();
  }
};

// vùng cảm ứng: bước vào thì sang màn khác
class Door : public Behavior {
  void visited(Engine &engine, const Visit &visit) override {
    const std::string stage = self->note("sang màn").text();
    if (visit.entered && visit.name == "người chơi" && !stage.empty())
      engine.open(stage);
  }
};

class Studio : public Game {
private:
  Camera camera;
  CameraRig eyes;
  std::unique_ptr<PhysicsWorld> physics;
  std::unique_ptr<Character> player;
  StageBodies bodies;
  Vec3 walk;

  Vec3 startPlace(const Engine &engine) const {
    const StageObject *spot = engine.stage.find("người chơi");
    return spot ? spot->model.getWorldPosition() : Vec3(0, 0.5f, 8);
  }

  void restart(const Engine &engine) {
    player.reset();
    bodies = StageBodies();
    physics = std::make_unique<PhysicsWorld>();
    player = std::make_unique<Character>(*physics, startPlace(engine));
    bodies.setName(player->getBody(), "người chơi");
    walk = Vec3();
    eyes.yaw = 0;
    eyes.pitch = -0.1f;
    eyes.cut();
  }

  int seen = -1; // màn đã dựng lần gần nhất

public:
  void start(Engine &engine) override {
    engine.actions.add("tới trước", {Key::W});
    engine.actions.add("lùi lại", {Key::S});
    engine.actions.add("sang trái", {Key::A});
    engine.actions.add("sang phải", {Key::D});
    engine.actions.add("chạy", {Key::Ctrl});
    engine.actions.add("nhảy", {Key::Space});
    engine.stage.behave<Spinner>("xoay", {{"vòng mỗi giây", 0.5f}});
    engine.stage.behave<Lift>("thang máy", {{"cao", 4}, {"giây mỗi lượt", 3}});
    engine.stage.behave<Door>("cửa sang màn", {{"sang màn", ""}});
    engine.stage.load(engine.option("--stage").value_or("man1.json"));
    camera = Camera(startPlace(engine) + Vec3(0, 1.62f, 0), 0, -0.1f, 0.1f, 200, engine.getAspect(), 3.14159f / 3);
    engine.render.getScene().set_camera(&camera);
  }

  void update(Engine &engine) override {
    if (seen != engine.stage.getRun()) { // vừa bấm Chạy, hoặc vừa mở màn khác
      seen = engine.stage.getRun();
      restart(engine);
    }
    bodies.update(*physics, engine.stage);

    const Input &input = engine.input;
    const Actions &actions = engine.actions;
    const auto axis = [&](Key positive, Key negative) {
      return static_cast<float>(input.isDown(positive) - input.isDown(negative));
    };
    eyes.turn(-axis(Key::Right, Key::Left) * 0.03f - input.getMouseX() * 0.003f,
              axis(Key::Up, Key::Down) * 0.03f - input.getMouseY() * 0.003f);
    const Vec3 forward(-std::sin(eyes.yaw), 0, -std::cos(eyes.yaw));
    const Vec3 right(std::cos(eyes.yaw), 0, -std::sin(eyes.yaw));
    // kéo được bằng thanh trượt trong cửa sổ Log, thẻ Chỉnh số
    const float walkSpeed = engine.tune("tốc độ đi", 4.5f, 1, 20), runSpeed = engine.tune("tốc độ chạy", 7.5f, 1, 20);
    const float jump = engine.tune("lực nhảy", 5, 0, 15);
    const Vec3 wanted = (forward * actions.axis("tới trước", "lùi lại") +
                         right * actions.axis("sang phải", "sang trái")).normalize() * (actions.isDown("chạy") ? runSpeed : walkSpeed);
    walk = walk + (wanted - walk) * 0.25f;
    player->move(walk, actions.isDown("nhảy") ? jump : 0, engine.step);
    if (player->getPosition().y < -30) {
      Log::info("Người chơi rơi ra ngoài màn, đưa về chỗ bắt đầu");
      player->teleport(startPlace(engine));
    }
    physics->step(engine.step);
    bodies.tellZones(*physics, engine.stage);
    // vùng cảm ứng của màn: ghi lại để người dựng màn thấy nó có chạy không
    for (const PhysicsWorld::ZoneEvent &event : physics->getZoneEvents())
      if (const StageObject *zone = bodies.find(engine.stage, event.zone)) {
        const StageObject *visitor = bodies.find(engine.stage, event.body);
        const std::string who = event.body == player->getBody() ? "người chơi" : visitor ? visitor->model.name : "vật lạ";
        Log::info(who + (event.entered ? " đi vào \"" : " đi ra khỏi \"") + zone->model.name + "\"");
      }
    eyes.distance = 0;
    eyes.update(camera, player->getPosition() + Vec3(0, 1.62f, 0), engine.step,
                [](const Vec3 &, const Vec3 &, float distance) { return distance; });
    engine.stats.set("đứng ở", player->getPosition());
    engine.stats.set("chạm đất", player->isOnGround());
    engine.stats.set("vật đang chuyển động", physics->getAwakeCount());
    if (engine.debug)
      engine.render.setDebugLines(physics->debugLines(camera.pos, 25));
  }
};

int main(int argc, char **argv) {
  GameConfig config;
  config.title = L"Phòng dựng";
  config.saveName = "studio";
  config.openEditor = true;
  config.playerTools = true;
  return runGame(argc, argv, config, std::make_unique<Studio>());
}

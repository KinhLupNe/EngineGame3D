/**
 * Phòng dựng: game trống để dựng màn chơi bằng cửa sổ biên tập, cũng là khung mẫu cho game mới.
 * Chạy studio.exe là cửa sổ biên tập mở sẵn. Bấm Chạy để vào đi thử trong màn vừa dựng.
 *
 * Vật có kiểu vật lý thì chắn đường hoặc rơi được. Đặt một vật tên "người chơi" ở đâu thì vào
 * game đứng ở đó. --stage=ten.json để mở màn khác.
 */
#include "engine/app/Game.h"
#include "engine/physics/StageBodies.h"
#include "engine/platform/Log.h"
#include "engine/scene/CameraRig.h"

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
    walk = Vec3();
    eyes.yaw = 0;
    eyes.pitch = -0.1f;
    eyes.cut();
  }

  int seen = -1; // màn đã dựng lần gần nhất

public:
  void start(Engine &engine) override {
    engine.shortcuts = {{"W A S D", "đi"}, {"Ctrl", "giữ để chạy"}, {"Dấu cách", "nhảy"}};
    engine.stage.load(engine.option("--stage").value_or("man1.json"));
    camera = Camera(startPlace(engine) + Vec3(0, 1.62f, 0), 0, -0.1f, 0.1f, 200, engine.getAspect(), 3.14159f / 3);
    engine.render.getScene().set_camera(&camera);
  }

  void update(Engine &engine) override {
    if (seen != engine.stage.getVersion()) { // vừa bấm Chạy, hoặc vừa mở màn khác
      seen = engine.stage.getVersion();
      restart(engine);
    }
    bodies.update(*physics, engine.stage);

    const Input &input = engine.input;
    const auto axis = [&](Key positive, Key negative) {
      return static_cast<float>(input.isDown(positive) - input.isDown(negative));
    };
    eyes.turn(-axis(Key::Right, Key::Left) * 0.03f - input.getMouseX() * 0.003f,
              axis(Key::Up, Key::Down) * 0.03f - input.getMouseY() * 0.003f);
    const Vec3 forward(-std::sin(eyes.yaw), 0, -std::cos(eyes.yaw));
    const Vec3 right(std::cos(eyes.yaw), 0, -std::sin(eyes.yaw));
    const Vec3 wanted = (forward * axis(Key::W, Key::S) + right * axis(Key::D, Key::A)).normalize() *
                        (input.isDown(Key::Ctrl) ? 7.5f : 4.5f);
    walk = walk + (wanted - walk) * 0.25f;
    player->move(walk, input.isDown(Key::Space) ? 5.0f : 0, engine.step);
    if (player->getPosition().y < -30) {
      Log::info("Người chơi rơi ra ngoài màn, đưa về chỗ bắt đầu");
      player->teleport(startPlace(engine));
    }
    physics->step(engine.step);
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
  Studio game;
  GameConfig config;
  config.title = L"Phòng dựng";
  config.openEditor = true;
  return runGame(argc, argv, config, game);
}

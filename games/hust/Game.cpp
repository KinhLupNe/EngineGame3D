#include "games/hust/Game.h"
#include "engine/platform/AssetPath.h"
#include "engine/voxel/WorldMesh.h"
#include "games/hust/Cube.h"
// khung hình 16:9, điểm ảnh vuông
#define WIDTH 320
#define HEIGHT 180

Game::Game() { init(); }

Game::~Game() = default;

/**
 * @brief Khởi tạo ban đầu cho Game
 */
void Game::init() {
  // khởi tạo game renderer
  gameRender = GameRender(WIDTH, HEIGHT);

  Render &renderer = gameRender.getRenderer();
  renderer.setBackground({124, 178, 232}); // trời
  // nắng từ trên cao chếch bên phải, cộng ánh sáng nền để mặt khuất không đen kịt
  renderer.getShader().getDistantLight().setDir(Vec3(0.45f, 0.75f, 0.6f).normalize());
  renderer.getShader().getDistantLight().setIntensity(0.7f);
  renderer.getShader().setAmbientLight(
      AmbientLight(1.0f, Vec3(1, 1, 1), Vec3(0.35f, 0.35f, 0.35f)));

  // khởi tạo camera, load vào game renderer, player
  cam = Camera(Vec3(8.5f, 6.5f, 19), 0, -0.2f, 0.5f, 100.0f,
               static_cast<float>(WIDTH) / static_cast<float>(HEIGHT), 3.14f / 3);
  gameRender.getRenderer().getScene().set_camera(&cam);
  player.init(&cam);

  // khổi tạo world , load vào game render
  world = World(17, 7, 9);
  // world.init();
  world.loadWorldFromFile(assetPath("worldMap.txt"));
  auto worldMesh = std::make_shared<Mesh>(buildWorldMesh(world));

  // sinh model từ mesh của world
  models.emplace_back(Vec3(0, 0, 0), worldMesh);

  // model đối tượng thứ 2
  auto cubeMesh = std::make_shared<Mesh>(Mesh::createCube(1.0f, 1.0f, 1.0f));
  Cube cube(Vec3(10, 8, 3), Vec3(1.5, 1.5, 1.5),
            Vec3(3.14 / 8, 3.14 / 10, 3.14 / 12), cubeMesh);
  cube.color = {245, 176, 40};
  models.emplace_back(cube);

  for (auto &model : models) {
    gameRender.loadModelToGame(model);
  }
}

// TODO cần module input riêng biệt, bấm được nhiều phím cùng lúc
void Game::handleKey(char ch) {
  if (ch == 's') {
    player.rotatePlayerView(LOOK_DOWN);
  }
  if (ch == 'w') {
    player.rotatePlayerView(LOOK_UP);
  }
  if (ch == 'd') {
    player.rotatePlayerView(LOOK_RIGHT);
  }
  if (ch == 'a') {
    player.rotatePlayerView(LOOK_LEFT);
  }
  if (ch == 'h') {
    player.move(RIGHT);
  }
  if (ch == 'f') {
    player.move(LEFT);
  }
  if (ch == 't') {
    player.move(AHEAD);
  }
  if (ch == 'g') {
    player.move(BACKWARD);
  }
  if (ch == ' ') {
    player.move(UP);
  }
  if (ch == 'e') {
    player.move(DOWN);
  }
}

void Game::updateLogic() {
  static float a = 0;
  a += 0.02f;
  if (a >= 6.28f) {
    a = 0;
  }
  this->models[1].rotation =
      this->models[1].rotation + Vec3(0.03f, 0.03f, 0.03f);

  this->models[1].position.x = 8 + cos(a) * 12;
  this->models[1].position.y = 3 + sin(a) * 8;
}

void Game::updateRender() { gameRender.getRenderer().drawFrame(); }

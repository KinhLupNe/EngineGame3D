#include "games/hust/Game.h"
#include "engine/platform/AssetPath.h"
#include "engine/voxel/BlockTextures.h"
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
  // nắng xiên từ bên phải, hơi vàng. Ánh sáng nền hơi xanh vì tới từ bầu trời.
  renderer.getShader().getDistantLight().setDir(Vec3(0.6f, 0.62f, 0.5f).normalize());
  renderer.getShader().getDistantLight().setColor(Vec3(1.0f, 0.94f, 0.82f));
  renderer.getShader().getDistantLight().setIntensity(0.85f);
  renderer.getShader().setAmbientLight(
      AmbientLight(1.0f, Vec3(1, 1, 1), Vec3(0.34f, 0.38f, 0.46f)));

  // khởi tạo camera, load vào game renderer, player
  cam = Camera(Vec3(8.5f, 10, 22), 0, -0.4f, 0.5f, 100.0f,
               static_cast<float>(WIDTH) / static_cast<float>(HEIGHT), 3.14f / 3);
  gameRender.getRenderer().getScene().set_camera(&cam);
  player.init(&cam);

  // khổi tạo world , load vào game render
  world = World(17, 10, 13);
  // world.init();
  world.loadWorldFromFile(assetPath("worldMap.txt"));
  // muốn thay ảnh khối thì bỏ file vào assets/textures, xem tên trong BlockTextures.h
  const auto blockImages = makeBlockTextures(assetPath("textures"));
  auto worldMesh = std::make_shared<Mesh>(buildWorldMesh(world, blockImages));

  // sinh model từ mesh của world
  models.emplace_back(Vec3(0, 0, 0), worldMesh);

  // model đối tượng thứ 2
  auto cubeMesh = std::make_shared<Mesh>(Mesh::createCube(1.0f, 1.0f, 1.0f));
  Cube cube(Vec3(10, 8, 7), Vec3(1.5, 1.5, 1.5),
            Vec3(3.14 / 8, 3.14 / 10, 3.14 / 12), cubeMesh);
  cube.color = {245, 176, 40};
  models.emplace_back(cube);

  // hai cột trụ đội quả cầu ở hai góc trước
  auto pillarMesh = std::make_shared<Mesh>(Mesh::createCylinder(0.5f, 2.0f));
  pillarMesh->textures = blockImages; // ảnh số 0 là đá
  pillarMesh->repeatTexture(3, 2);
  auto ballMesh = std::make_shared<Mesh>(Mesh::createSphere(0.9f));
  for (float x : {1.5f, 15.5f}) {
    models.emplace_back(Vec3(x, 2.0f, 11.5f), pillarMesh).color = {255, 246, 228};
    models.emplace_back(Vec3(x, 3.8f, 11.5f), ballMesh).color = {64, 132, 214};
  }

  for (auto &model : models) {
    gameRender.loadModelToGame(model);
  }
}

void Game::updateLogic(const Input &input) {
  player.update(input);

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

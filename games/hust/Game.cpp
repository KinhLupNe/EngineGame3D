#include "games/hust/Game.h"
#include "engine/platform/AssetPath.h"
#include "engine/render/DayCycle.h"
#include "games/hust/Blocks.h"
#include "games/hust/Cube.h"
#include "modules/voxel/Raycast.h"
#include "modules/voxel/WorldMesh.h"
// khung hình 16:9, điểm ảnh vuông
#define WIDTH 320
#define HEIGHT 180

Game::Game(float hour) : hour(hour) { init(); }

Game::~Game() = default;

/**
 * @brief Khởi tạo ban đầu cho Game
 */
void Game::init() {
  // khởi tạo game renderer
  gameRender = GameRender(WIDTH, HEIGHT);

  Render &renderer = gameRender.getRenderer();
  setTimeOfDay(renderer, hour);
  renderer.setFog(30, 80);
  // ánh đuốc không xuyên qua khối
  renderer.setLightBlocker([this](const Vec3 &from, const Vec3 &to) {
    return isBlocked(world, from, to);
  });

  // khởi tạo camera, load vào game renderer, player
  cam = Camera(Vec3(), 0, 0.02f, 0.1f, 100.0f,
               static_cast<float>(WIDTH) / static_cast<float>(HEIGHT), 3.14f / 3);
  gameRender.getRenderer().getScene().set_camera(&cam);
  player.init(&cam, Vec3(8.5f, 1, 19.5f));

  // khổi tạo world , load vào game render
  // muốn thay ảnh khối thì bỏ file vào assets/textures, xem tên trong Blocks.h
  const auto blocks = makeBlocks(assetPath("textures"));
  world = World(17, 12, 21, blocks);
  world.loadWorldFromFile(assetPath("worldMap.txt"));

  // sinh model từ mesh của world
  models.emplace_back(Vec3(0, 0, 0));
  rebuildWorld();

  // model đối tượng thứ 2
  auto cubeMesh = std::make_shared<Mesh>(Mesh::createCube(1.0f, 1.0f, 1.0f));
  Cube cube(Vec3(10, 8, 7), Vec3(1.5, 1.5, 1.5),
            Vec3(3.14 / 8, 3.14 / 10, 3.14 / 12), cubeMesh);
  cube.color = {245, 176, 40};
  models.emplace_back(cube);

  // hai cột trụ đội quả cầu ở hai góc trước
  auto pillarMesh = std::make_shared<Mesh>(Mesh::createCylinder(0.5f, 2.0f));
  pillarMesh->textures = blocks->textures; // ảnh số 0 là đá
  pillarMesh->repeatTexture(3, 2);
  auto ballMesh = std::make_shared<Mesh>(Mesh::createSphere(0.9f));
  for (float x : {1.5f, 15.5f}) {
    models.emplace_back(Vec3(x, 2.0f, 11.5f), pillarMesh).color = {255, 246, 228};
    models.emplace_back(Vec3(x, 3.8f, 11.5f), ballMesh).color = {64, 132, 214};
    models.back().gloss = 0.7f; // quả cầu bóng loáng
    obstacles.push_back({Vec3(x - 0.5f, 1, 11.0f), Vec3(x + 0.5f, 4.7f, 12.0f)});
  }

  auto stick = std::make_shared<Mesh>(Mesh::createCylinder(0.07f, 0.8f, 8));
  auto flame = std::make_shared<Mesh>(Mesh::createSphere(0.15f, 10));
  for (const Vec3 &ground : {Vec3(4, 1, 8.5f), Vec3(9.5f, 1, 8.5f), Vec3(14, 1, 5.5f),
                             Vec3(5, 1, 3.5f)})
    addTorch(ground, stick, flame);

  for (auto &model : models) {
    gameRender.loadModelToGame(model);
  }
}

void Game::rebuildWorld() {
  models[0].mesh = std::make_shared<Mesh>(buildWorldMesh(world));
}

void Game::updateAim(const Input &input) {
  Render &renderer = gameRender.getRenderer();
  const auto hit = castRay(cam.pos, cam.getForward(), 6, [&](int x, int y, int z) {
    return world.getBlock(x, y, z) != AIR;
  });
  if (!hit) {
    renderer.setLines({});
    return;
  }
  const auto corner = [](int x, int y, int z) {
    return Vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
  };
  const Vec3 block = corner(hit->x, hit->y, hit->z);
  renderer.setLines(boxLines(block, block + Vec3(1, 1, 1), {255, 255, 255}));

  if (input.wasPressed(Key::MouseLeft)) {
    world.setBlock(hit->x, hit->y, hit->z, AIR);
    rebuildWorld();
  } else if (input.wasPressed(Key::MouseRight)) {
    const int x = hit->x + hit->nx, y = hit->y + hit->ny, z = hit->z + hit->nz;
    const Vec3 place = corner(x, y, z);
    if (Box{place, place + Vec3(1, 1, 1)}.overlaps(player.getBody().box()))
      return; // không xây gạch vào người mình
    world.setBlock(x, y, z, BRICK);
    rebuildWorld();
  }
}

void Game::addTorch(const Vec3 &ground, std::shared_ptr<Mesh> stick,
                    std::shared_ptr<Mesh> flame) {
  models.emplace_back(ground + Vec3(0, 0.4f, 0), std::move(stick)).color = {110, 82, 48};
  Model &fire = models.emplace_back(ground + Vec3(0, 0.9f, 0), std::move(flame));
  fire.color = {255, 206, 96};
  fire.glow = 1;
  fire.scale = Vec3(1, 1.3f, 1);
  torches.emplace_back(fire.position, 7.5f, Vec3(1.0f, 0.62f, 0.28f), 1.3f);
  gameRender.getRenderer().getScene().addLight(&torches.back());
}

void Game::updateLogic(const Input &input) {
  player.update(input, [&](const Box &area, std::vector<Box> &out) {
    world.collectBoxes(area, out);
    for (const Box &box : obstacles)
      if (box.overlaps(area))
        out.push_back(box);
  });
  updateAim(input);

  // một ngày trong game dài hai phút, giữ T cho trôi nhanh
  hour += (input.isDown(Key::T) ? 10 : 1) * 24.0f / (120 * 60);
  if (hour >= 24)
    hour -= 24;
  setTimeOfDay(gameRender.getRenderer(), hour);

  // lửa bập bùng, mỗi ngọn một nhịp
  time += 1.0f / 60;
  for (size_t i = 0; i < torches.size(); i++)
    torches[i].setIntensity(1.3f + 0.10f * std::sin(time * 9 + i * 2.1f) +
                            0.06f * std::sin(time * 23 + i * 5.3f));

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

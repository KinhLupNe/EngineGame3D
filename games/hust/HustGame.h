/**
 * @file HustGame.h
 * @brief Chữ HUST bằng khối: đi lại, đập và đặt khối
 */
#ifndef HUST_GAME_H
#define HUST_GAME_H
#include "engine/app/Game.h"
#include "games/hust/Player.h"
#include "modules/voxel/WorldModels.h"
#include <deque>

class HustGame : public Game {
private:
  Camera cam;
  World world;
  std::unique_ptr<WorldModels> worldModels;
  Player player;
  // deque: thêm model mới không làm đổi địa chỉ các model cũ mà scene đang giữ
  std::deque<Model> models;
  std::deque<PointLight> torches;
  std::vector<Box> obstacles; // cột trụ, thứ duy nhất phải tránh mà không phải khối
  float hour = 9; // giờ trong game, từ 0 tới 24
  float time = 0; // giây, dùng cho lửa bập bùng

  // ngắm khối: hiện viền, chuột trái đập, chuột phải đặt gạch
  void updateAim(Engine &engine);

  void addTorch(Scene &scene, const Vec3 &ground, std::shared_ptr<Mesh> stick, std::shared_ptr<Mesh> flame);

public:
  // --hour=21 để bắt đầu lúc 21 giờ trong game
  void start(Engine &engine) override;

  void update(Engine &engine) override;
};
#endif

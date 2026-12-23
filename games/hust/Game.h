/**
 * @file Game.h
 * @brief main game / Khởi tạo, chứa mọi thông sô, logic, render của game
 */
#ifndef GAME_H
#define GAME_H
#include "games/hust/Player.h"
#include "games/hust/GameRender.h"
#include <deque>

class Game {
private:
  GameRender gameRender;
  Camera cam;
  World world;
  Player player;
  // deque: thêm model mới không làm đổi địa chỉ các model cũ mà scene đang giữ
  std::deque<Model> models;
  std::deque<PointLight> torches;
  std::vector<Box> obstacles; // cột trụ, thứ duy nhất phải tránh mà không phải khối
  std::shared_ptr<const std::vector<Texture>> blockImages;
  float hour;     // giờ trong game, từ 0 tới 24
  float time = 0; // giây, dùng cho lửa bập bùng

  void rebuildWorld();

  // ngắm khối: hiện viền, chuột trái đập, chuột phải đặt gạch
  void updateAim(const Input &input);

  void addTorch(const Vec3 &ground, std::shared_ptr<Mesh> stick, std::shared_ptr<Mesh> flame);

  // khởi tạo thông số ban đầu của game và enigne
  void init();

public:
  // hour: bắt đầu lúc mấy giờ
  explicit Game(float hour = 9);

  ~Game();

  // scene giữ địa chỉ của cam và models, chép Game sang chỗ khác là hỏng
  Game(const Game &) = delete;
  Game &operator=(const Game &) = delete;

  void updateLogic(const Input &input);

  void updateRender();

  // -------------------setter getter--------------------------------
  GameRender &getGameRender() { return gameRender; }

  void setGameRender(const GameRender &gameRender) {
    this->gameRender = gameRender;
  }

  Camera &getCam() { return cam; }

  void setCam(const Camera &cam) { this->cam = cam; }

  World &getWorld() { return world; }

  void setWorld(const World &world) { this->world = world; }

  Player &getPlayer() { return player; }

  void setPlayer(const Player &player) { this->player = player; }
};
#endif

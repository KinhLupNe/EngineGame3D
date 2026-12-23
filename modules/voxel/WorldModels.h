/**
 * @file WorldModels.h
 * @brief Thế giới khối chia thành các mảnh 16 x 16 x 16, mỗi mảnh một model
 * @detail Nhờ vậy mảnh sau lưng thì khỏi vẽ, và đập một khối chỉ phải dựng lại mảnh chứa nó.
 */
#ifndef WORLD_MODELS_H
#define WORLD_MODELS_H
#include "engine/scene/Scene.h"
#include "modules/voxel/World.h"
#include <vector>

class WorldModels {
private:
  static const int SIZE = 16;

  const World &world;
  int columns, layers, rows;
  std::vector<Model> models; // cảnh giữ địa chỉ, nên dựng xong là không thêm bớt nữa

  void rebuild(int column, int layer, int row);

public:
  // world phải còn sống lâu hơn WorldModels
  explicit WorldModels(const World &world);

  WorldModels(const WorldModels &) = delete;
  WorldModels &operator=(const WorldModels &) = delete;

  void addTo(Scene &scene);

  // gọi sau khi đổi khối (x, y, z). Khối ở mép thì dựng lại cả mảnh bên cạnh.
  void rebuildAround(int x, int y, int z);
};
#endif

/**
 * @file World.h
 * @brief Thế giới ghép từ các khối vuông cạnh 1, khối (x, y, z) chiếm từ (x, y, z) tới (x+1, y+1, z+1)
 */
#ifndef WORLD_H
#define WORLD_H
#include "engine/physics/Box.h"
#include "modules/voxel/BlockSet.h"
#include <filesystem>
#include <memory>
#include <vector>

class World {
private:
  std::vector<BlockId> data;
  int width = 0, height = 0, depth = 0;
  std::shared_ptr<const BlockSet> blocks;

public:
  World() = default;

  World(int width, int height, int depth, std::shared_ptr<const BlockSet> blocks);

  // đặt khối, ngoài thế giới thì bỏ qua
  void setBlock(int x, int y, int z, BlockId block);

  // loại khối tại (x, y, z), ngoài thế giới là AIR
  BlockId getBlock(int x, int y, int z) const;

  // khối ở đây có che hết thứ nằm sau nó không
  bool isOpaque(int x, int y, int z) const {
    const BlockId block = getBlock(x, y, z);
    return block != AIR && blocks->kinds[block].opaque;
  }

  // thay toàn bộ thế giới bằng nội dung file, mỗi dòng là "x y z loại_khối"
  void loadWorldFromFile(const std::filesystem::path &fileName);

  // hộp của mọi khối chạm vào vùng area, dùng làm vật cản cho moveBody
  void collectBoxes(const Box &area, std::vector<Box> &out) const;

  // ------------getter-----------------------
  const BlockSet &getBlockSet() const { return *blocks; }

  int getWidth() const { return width; }

  int getHeight() const { return height; }

  int getDepth() const { return depth; }
};
#endif

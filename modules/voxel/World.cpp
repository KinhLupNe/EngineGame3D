#include "modules/voxel/World.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

World::World(int width, int height, int depth, std::shared_ptr<const BlockSet> blocks)
  : data(static_cast<size_t>(width) * height * depth, AIR), width(width), height(height),
    depth(depth), blocks(std::move(blocks)) {
}

void World::setBlock(int x, int y, int z, BlockId block) {
  if (block >= blocks->kinds.size())
    throw std::invalid_argument("Unknown block id: " + std::to_string(block));
  if (x < 0 || x >= width || y < 0 || y >= height || z < 0 || z >= depth)
    return;
  data[x + y * width + z * width * height] = block;
}

BlockId World::getBlock(int x, int y, int z) const {
  if (x < 0 || x >= width || y < 0 || y >= height || z < 0 || z >= depth)
    return AIR;
  return data[x + y * width + z * width * height];
}

void World::loadWorldFromFile(const std::filesystem::path &fileName) {
  std::ifstream file(fileName);
  if (!file.is_open())
    throw std::runtime_error("Could not open file: " + fileName.string());
  std::fill(data.begin(), data.end(), AIR);
  int x, y, z, block;
  while (file >> x >> y >> z >> block) {
    if (block < 0 || block > 255)
      throw std::invalid_argument("Unknown block id: " + std::to_string(block));
    setBlock(x, y, z, static_cast<BlockId>(block));
  }
}

void World::collectBoxes(const Box &area, std::vector<Box> &out) const {
  const auto cell = [](float v, int limit) {
    return std::clamp(static_cast<int>(std::floor(v)), 0, limit - 1);
  };
  for (int z = cell(area.min.z, depth); z <= cell(area.max.z, depth); z++)
    for (int y = cell(area.min.y, height); y <= cell(area.max.y, height); y++)
      for (int x = cell(area.min.x, width); x <= cell(area.max.x, width); x++)
        if (getBlock(x, y, z) != AIR) {
          const Vec3 corner(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
          out.push_back({corner, corner + Vec3(1, 1, 1)});
        }
}
